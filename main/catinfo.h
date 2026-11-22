// Name and photo of the cat, stored on the board so every phone sees the same cat.
//   name  : NVS "cat"/"name" (UTF-8, up to CATINFO_NAME_MAX-1 bytes)
//   photo : partition "photo" (256 KB) with two slots each for the 96x96 thumbnail of the display
//           (RGB565 in LVGL byte order, read straight from flash via mmap - no RAM) and the JPEG for
//           the web app. A new photo goes into the free slot; only a completed upload switches over
//           (header with sequence number, written alternately into two sectors). A broken upload or a
//           power cut keeps the previous photo.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CATINFO_NAME_MAX 49           // 48 bytes UTF-8 (24 characters with umlauts) + NUL
#define CATINFO_THUMB_W 96
#define CATINFO_THUMB_H 96
#define CATINFO_THUMB_BYTES (CATINFO_THUMB_W * CATINFO_THUMB_H * 2)
#define CATINFO_JPG_MAX (104 * 1024)
#define CATINFO_PART_SIZE 0x40000     // size the partition needs (partitions.csv)

typedef enum { CATINFO_JPG = 0, CATINFO_THUMB = 1 } catinfo_kind_t;

void catinfo_init(void);

void catinfo_get_name(char *out, size_t n);   // "" if not set
bool catinfo_set_name(const char *name);

uint32_t catinfo_version(void);               // changes whenever name or photo change (kept across restarts)
size_t catinfo_photo_len(catinfo_kind_t kind); // 0 = none

// Streaming upload: begin (prepares the free slot), write chunks in order, end (validates, switches over).
// A failed or aborted upload keeps the previous photo.
bool catinfo_photo_begin(catinfo_kind_t kind, size_t len);
bool catinfo_photo_write(const void *data, size_t len);
bool catinfo_photo_end(void);
void catinfo_photo_abort(void);
bool catinfo_photo_clear(void);               // removes JPEG and thumbnail

bool catinfo_photo_read(catinfo_kind_t kind, size_t off, void *buf, size_t len);

// Memory-mapped thumbnail (CATINFO_THUMB_BYTES, LVGL RGB565) or NULL if there is none.
// The pointer stays valid until the next-but-one thumbnail upload.
const uint8_t *catinfo_thumb(void);
