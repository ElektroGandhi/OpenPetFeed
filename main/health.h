// Health of the animals (since 1.7.0, docs/KONZEPT_TIER_GESUNDHEIT.md): extras given every day, medication plans,
// litter-box days. Stored in nvs2 (store2.h); single litter visits also go to the SD card ("klo.jsonl").
#pragma once
#include <stdbool.h>
#include <stdint.h>

void health_init(void);   // after store2_init() and catinfo_init()

// ---- extras given on top of the food (e.g. joint powder every day), per animal
#define HEALTH_EXTRAS 6
enum { HU_G, HU_MG, HU_UG, HU_ML, HU_PIECE, HU_DROP, HU_IE, HU_N };   // unit of an extra / an additive
typedef struct {
    char name[24];                 // UTF-8, "" = unused
    uint16_t amount10;             // amount per day * 10 (in `unit`)
    uint8_t unit;                  // HU_*
    uint8_t pad;
    char note[32];                 // e.g. "500 mg Glucosamin je g"
} health_extra_t;
int health_extras_get(int pet, health_extra_t out[HEALTH_EXTRAS]);          // number in use
bool health_extras_set(int pet, const health_extra_t *in, int n);           // replaces the list (n <= HEALTH_EXTRAS)

// ---- medication plans, per animal. Doses given are diary entries (diary.h, kind DIARY_MED) and need the SD card.
#define HEALTH_MEDS 6
typedef struct {
    char name[24];                 // "" = unused
    char dose[16];                 // free text, e.g. "1/2 Tablette"
    uint16_t times[4];             // minutes of the day of each dose, 0xFFFF = unused (times per day = used ones)
    uint8_t every_days;            // 1 = daily, 2 = every other day ...
    uint8_t active;
    uint16_t pad;
    uint32_t start, end;           // unix time, end 0 = open-ended
} health_med_t;
int health_meds_get(int pet, health_med_t out[HEALTH_MEDS]);
bool health_meds_set(int pet, const health_med_t *in, int n);
// Next planned dose of any active plan (unix time, 0 = none); *due = a planned time has passed without a dose
// noted after it (health_med_given)
uint32_t health_med_next(int pet, bool *due);
void health_med_given(int pet, uint32_t t);    // a dose was noted in the diary at time t
uint32_t health_med_version(void);             // changes with plans or doses (MQTT republish)

// ---- litter box (values from Home Assistant over MQTT) and weight, one record per animal and local day
#define HEALTH_DAYS 180
typedef struct {
    uint16_t day;                  // days since 2020-01-01 (local)
    uint16_t weight_g;             // lowest body weight of the day (litter box or entered), 0 = none
    uint8_t visits, urine, feces;  // litter visits; urine/feces when the box tells (else 0)
    uint8_t src;                   // bit 0: weight from the litter box, bit 1: weight entered by hand
    uint16_t secs;                 // time in the box, sum of the day
} health_day_t;
// one visit: weight 0 = unknown; kind 0 unknown, 1 urine, 2 feces, 3 both. Also appended to the SD card if present.
bool health_litter_visit(int pet, uint32_t t, uint16_t weight_g, uint16_t secs, uint8_t kind);
bool health_weight_manual(int pet, uint32_t t, uint16_t weight_g);
int health_days(int pet, health_day_t *out, int max);    // newest first
uint32_t health_litter_version(void);
