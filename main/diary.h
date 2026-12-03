// Diary (since 1.7.0): observations ("Auffälligkeiten") and doses of medication, per animal, optional photo.
// Only with an SD card: "opencatfeed/tagebuch.jsonl" (one JSON object per line, deletions as {"del": id}) and
// "opencatfeed/fotos/<id>.jpg". Without a card every call fails (diary_ready() false).
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { DIARY_OBS = 0, DIARY_MED = 1 };
typedef struct {
    uint32_t id;                   // assigned by diary_add (increasing)
    uint32_t t;                    // unix time of the observation / dose
    int8_t pet;
    uint8_t kind;                  // DIARY_*
    bool photo;
    char cat[24];                  // observation: category (e.g. "Erbrechen"), dose: plan name (health_med_t.name)
    char text[240];                // free text (UTF-8)
    char dose[16];                 // dose given (DIARY_MED)
} diary_entry_t;

bool diary_ready(void);                                      // SD card mounted
int diary_list(int pet, uint32_t before_id, diary_entry_t *out, int max);   // newest first, pet -1 = all
bool diary_add(diary_entry_t *e);                            // sets e->id; DIARY_MED also calls health_med_given
bool diary_delete(uint32_t id);                              // also removes its photo
bool diary_photo_path(uint32_t id, char *path, size_t n);    // full path of the JPEG (exists or not)
// An animal was deleted: its entries up to now are hidden from then on (a new animal can get the same number).
// Kept in nvs2 ("dfl"), works without a card too.
void diary_forget_pet(int pet);

// ---- additions (details in diary.c). The diary has one user, the web server (httpd: one request at a time).
// diary_list: "newest" = highest id; before_id 0 = from the newest; returns -1 without a card (or on a card error).
// The scan position is kept: the next page (before_id = id of the last entry returned) continues where this one
// stopped instead of reading the file from its end again.
#define DIARY_PHOTO_MAX (300 * 1024)                         // bytes of one photo
enum { DIARY_E_NONE, DIARY_E_CARD, DIARY_E_NOENT, DIARY_E_ARG, DIARY_E_IO };
int diary_error(void);   // why the last call failed: CARD no card or busy (HTTP 409), NOENT no such entry, ARG invalid, IO
int diary_list_peek(int pet, uint32_t before_id, diary_entry_t *out, int max);   // diary_list, keeps the scan position
// One entry as JSON, the same in the API and in the file: {"id","t","pet","kind":"obs"|"med","cat","text","dose",
// "photo"} with UTF-8 as it is (only " \ and control characters escaped). Returns the length, 0 = does not fit in n.
size_t diary_entry_json(const diary_entry_t *e, char *buf, size_t n);
// Photo upload in pieces: begin (the entry must exist), write (the first bytes must be FF D8), end puts the photo in
// place and flags the entry; abort after any failure. The card is locked only inside each call.
bool diary_photo_begin(uint32_t id, uint32_t size);          // size 2..DIARY_PHOTO_MAX
bool diary_photo_write(const void *data, size_t n);
bool diary_photo_end(void);
void diary_photo_abort(void);
// Photo download in pieces: open (false = no card / no photo), read (bytes, 0 = end, -1 = error), close (always).
bool diary_photo_open(uint32_t id, uint32_t *size);
int diary_photo_read(void *buf, size_t n);
void diary_photo_close(void);
