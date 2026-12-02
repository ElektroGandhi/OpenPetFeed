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
    char cat[20];                  // observation: category (e.g. "Erbrechen"), dose: plan name
    char text[240];                // free text (UTF-8)
    char dose[16];                 // dose given (DIARY_MED)
} diary_entry_t;

bool diary_ready(void);                                      // SD card mounted
int diary_list(int pet, uint32_t before_id, diary_entry_t *out, int max);   // newest first, pet -1 = all
bool diary_add(diary_entry_t *e);                            // sets e->id; DIARY_MED also calls health_med_given
bool diary_delete(uint32_t id);                              // also removes its photo
bool diary_photo_path(uint32_t id, char *path, size_t n);    // full path of the JPEG (exists or not)
