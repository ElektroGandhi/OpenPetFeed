// Name and photo of each animal (index = animal 0..3, since 1.5.0 independent of the feeders), stored on the board so every phone sees
// the same animals. Animal 1 keeps the storage of the single-cat firmware (name key "name", partition "photo").
//   name  : NVS "cat"/"name" (UTF-8, up to CATINFO_NAME_MAX-1 bytes)
//   photo : partition "photo" (128 KB or more) with two slots each for the 96x96 thumbnail of the display
//           (RGB565 in LVGL byte order, read straight from flash via mmap - no RAM) and the JPEG for
//           the web app. A new photo goes into the free slot; only a completed upload switches over
//           (header with sequence number, written alternately into two sectors). A broken upload or a
//           power cut keeps the previous photo.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CATINFO_PETS 4                // animals (since 1.5.0 not tied to a feeder)
#define CATINFO_NAME_MAX 49           // 48 bytes UTF-8 (24 characters with umlauts) + NUL
#define CATINFO_THUMB_W 96
#define CATINFO_THUMB_H 96
#define CATINFO_THUMB_BYTES (CATINFO_THUMB_W * CATINFO_THUMB_H * 2)
#define CATINFO_PART_MIN 0x20000      // smallest usable partition (partitions.csv: 128 KB)
#define CATINFO_JPG_MIN (40 * 1024)   // JPEG slot of the smallest partition

typedef enum { CATINFO_JPG = 0, CATINFO_THUMB = 1 } catinfo_kind_t;

void catinfo_init(void);

void catinfo_get_name(int pet, char *out, size_t n);   // "" if not set
bool catinfo_set_name(int pet, const char *name);   // "" removes the name

uint32_t catinfo_version(void);               // changes whenever name or photo change (kept across restarts)
size_t catinfo_photo_len(int pet, catinfo_kind_t kind); // 0 = none
uint32_t catinfo_photo_tag(int pet);   // 0 = no photo; changes with every photo saved, survives a restart
size_t catinfo_jpg_max(int pet);                 // largest JPEG this partition takes (0 = no photo partition)

// Streaming upload: begin (prepares the free slot), write chunks in order, end (validates, switches over).
// A failed or aborted upload keeps the previous photo.
bool catinfo_photo_begin(int pet, catinfo_kind_t kind, size_t len);
bool catinfo_photo_write(const void *data, size_t len);
bool catinfo_photo_end(void);
void catinfo_photo_abort(void);
bool catinfo_photo_clear(int pet);               // removes JPEG and thumbnail

bool catinfo_photo_read(int pet, catinfo_kind_t kind, size_t off, void *buf, size_t len);

// Memory-mapped thumbnail (CATINFO_THUMB_BYTES, LVGL RGB565) or NULL if there is none.
// The pointer stays valid until the next-but-one thumbnail upload.
const uint8_t *catinfo_thumb(int pet);

// Microchips (NVS "cat"/"chips" + "chippet", since 1.5.0): the feeder reports the chip of every animal at the
// lid. Each known chip belongs to one animal (pet 0..CATINFO_PETS-1); a meal counts for the animal of its chip at
// whatever feeder it was. A chip that belongs to nobody is a strange animal once at least one chip is known.
// The name of a chip is the name of its animal (kept in step when the animal is renamed).
#define CATINFO_CHIPS 8
#define CATINFO_CHIP_NAME_MAX 25      // 12 characters incl. umlauts + NUL
typedef struct {
    uint8_t chip[7];                  // all 0 = free slot
    char name[CATINFO_CHIP_NAME_MAX];
    int8_t pet;                       // animal of the chip (-1: none - only in old data before the migration)
} catinfo_chip_t;

int catinfo_chips(catinfo_chip_t out[CATINFO_CHIPS]);          // returns the number of known chips (packed)
bool catinfo_chip_set(const uint8_t chip[7], const char *name); // old API (chip name only): "" removes the chip
// Chip -> animal; pet < 0 removes the chip. Its name becomes the animal's name.
bool catinfo_chip_assign(const uint8_t chip[7], int pet);
int catinfo_chip_pet(const uint8_t chip[7]);    // animal of a chip, -1 = unknown chip (RAM cache, cheap)
void catinfo_chips_of_pet_renamed(int pet);     // animal renamed: names of its chips follow
void catinfo_chips_drop_pet(int pet);           // animal deleted: its chips are forgotten
bool catinfo_pet_exists(int pet);               // an animal exists when it has a name
uint32_t catinfo_chips_version(void);           // changes whenever chips change
int catinfo_chips_assigned(void);               // chips that belong to an animal
