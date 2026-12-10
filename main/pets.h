// Animals and food (since 1.5.0 an animal is no longer tied to a feeder):
//  - animal 0..PETS_MAX-1 (same index as name/photo in catinfo.h; it exists when it has a name): species, weight,
//    activity factor, daily goal. NVS "pets"/"t<N>".
//  - food per feeder and bowl with the time it was put in, oldest first, so a meal is counted with the food that was
//    in that bowl then, also after the food was changed. nvs2 "fd<N>" (since 1.7.0), copy in NVS "pets"/"f<N>".
//  - a meal belongs to the animal of its microchip (catinfo_chip_pet), at whatever feeder it ate. A meal without a
//    chip (records before 2026-11-23, chip not read) belongs to the only animal when there is exactly one, else to
//    nobody; a chip of no animal is a strange animal once at least one chip belongs to an animal
//    (before that it counts like a meal without a chip, so a new animal gets its meals before its chip is assigned).
//    The web app counts the same way (web/index.html, KCAL-BEGIN).
// Firmware 1.4.x kept both in "pets"/"p<N>" (animal N = feeder N); pets_init() moves that over once.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "catlog.h"
#include "kcal.h"

#define PETS_MAX 4                 // animals
#define PETS_FEEDERS CATLOG_DEVS   // feeders
#define PETS_FOOD_HIST 10          // food changes kept per bowl (older meals use the oldest known food)
#define PETS_FOOD_NAME 40          // UTF-8 incl. NUL

typedef enum { PET_CAT = 0, PET_DOG = 1 } pet_species_t;

typedef struct {
    uint8_t species;               // pet_species_t
    uint8_t factor_pct;            // activity factor for the goal, 100 = 1.0 (default 100)
    uint16_t weight_g;             // body weight (0 = unknown)
    uint16_t goal_kcal;            // daily goal set by hand (0 = from weight and factor)
} pet_t;

// Analytical constituents from the pack (since 1.7.0), % x 10, PETS_NUTR_UNKNOWN = not known. Index order:
// protein, fat, fibre, ash, moisture (JSON keys p, f, fi, a, m).
#define PETS_NUTR 5
#define PETS_NUTR_UNKNOWN 0xFFFF
enum { PETS_P, PETS_F, PETS_FI, PETS_A, PETS_M };
#define PETS_PARTS 4               // sorts in a mix

typedef struct {
    uint8_t id;                    // sort id (pets_sort_t.id), 0 = slot unused
    uint8_t pct;                   // share of the weight 1..100
} pets_part_t;

typedef struct {
    uint32_t since;                // unix time the food was put in (0 = slot unused)
    uint16_t kcal10;               // kcal per 100 g * 10 (0 = unknown)
    uint16_t nutr[PETS_NUTR];      // constituents at fill time (a mix: weighted by the app), % x 10
    pets_part_t parts[PETS_PARTS]; // a mix: its sorts (used ones first); none = one sort without reference
    char name[PETS_FOOD_NAME];
} pet_food_t;                      // 64 bytes (1.6.0: 48)

typedef struct {
    pet_food_t food[2][PETS_FOOD_HIST];   // per bowl (big bowl: [0]), oldest first
} feeder_food_t;

// Own food sorts ("Meine Sorten", since 1.6.0): entered once, picked again with one tap, also as part of a mix.
// The bowl history keeps its own copy of name, energy and constituents, so changing or deleting a sort changes no past
// meal. Since 1.7.0 a sort has a stable id and the pack data (constituents, up to 4 additives), stored in nvs2
// "sorts2" and read from flash on every call (no copy in RAM). Every save also writes the 1.6.0 list (name and energy)
// to NVS "pets"/"sorts", so a rollback to 1.6.0 sees the current list. The first start of 1.7.0 takes that list over
// (ids 1..n), and again when 1.6.0 changed it after a rollback (sorts of the same name keep id and pack data); the first
// start of 1.6.0 filled it from the names in the bowl histories. A call needs 3.1 KB of heap for the time it runs.
#define PETS_SORTS 16
#define PETS_ADDS 4                // additives per sort
#define PETS_ADD_NAME 16           // UTF-8 incl. NUL
#define PETS_ADD_MAX100 1000000000u   // largest amount x 100

typedef enum { PETS_U_MG_KG, PETS_U_IE_KG, PETS_U_UG_KG, PETS_U_G_KG, PETS_U_PCT, PETS_UNITS } pets_unit_t;
const char *pets_unit_name(int u);        // "mg/kg", "IE/kg", "µg/kg", "g/kg", "%"; NULL = no unit
int pets_unit_parse(const char *s);       // -1 = unknown (the Greek mu is taken as well)

typedef struct {
    char n[PETS_ADD_NAME];         // name, "" = slot unused (then v100 and u are 0)
    uint32_t v100;                 // amount x 100 in unit u
    uint8_t u;                     // pets_unit_t
} pets_add_t;

typedef struct {
    uint8_t id;                    // 1..255, unique, stays on rename; a new sort gets the smallest unused id
    uint16_t kcal10;               // kcal per 100 g * 10 (1..9000)
    uint16_t nutr[PETS_NUTR];      // % x 10, PETS_NUTR_UNKNOWN = not on the pack
    char name[PETS_FOOD_NAME];
    pets_add_t add[PETS_ADDS];     // used ones first
} pets_sort_t;                     // 152 bytes

int pets_sorts_get(pets_sort_t out[PETS_SORTS]);          // number of sorts, in the order they were saved; -1 = no memory
bool pets_sort_find(int id, const char *name, pets_sort_t *out);   // by id (id > 0) or else by name
// Saves a sort. id > 0: changes that sort (also its name); id 0: the sort of the same name is changed, else a new one
// is appended. false: invalid (pets_sort_ok), unknown id, name of another sort, list full, or not stored.
// *id_out (may be NULL) gets the id.
bool pets_sort_put(const pets_sort_t *s, uint8_t *id_out);
bool pets_sort_ok(const pets_sort_t *s);   // name, energy, constituents (each 0..100 %, all five known: sum <= 100.5 %),
                                           // additives (name 1..15 bytes, unit, amount)
bool pets_sort_save(const char *name, uint16_t kcal10);   // 1.6.0 call: same name: new energy (pack data stays); else new
bool pets_sort_delete(const char *name);
bool pets_sort_delete_id(int id);
bool pets_nutr_ok(const uint16_t nutr[PETS_NUTR]);       // each <= 1000 or unknown; all five known: sum <= 1005

void pets_init(void);               // after catinfo_init()
void pets_get(int pet, pet_t *out);
bool pets_set_profile(int pet, uint8_t species, uint16_t weight_g, uint8_t factor_pct, uint16_t goal_kcal);
void pets_clear(int pet);           // animal deleted: profile back to defaults

void pets_food_get(int dev, feeder_food_t *out);
// New food in a bowl from `since` on (0 = now), sorted into the history. An entry within 10 minutes of `since`
// is replaced (correction). Full: the oldest entry goes. Constituents unknown, no mix parts.
// The history of a feeder is in nvs2 "fd<N>" (since 1.7.0) and, for a rollback to 1.6.0, also in NVS "pets"/"f<N>"
// (time, energy, name); the first start of 1.7.0 takes "f<N>" over.
bool pets_set_food(int dev, int bowl, uint32_t since, uint16_t kcal10, const char *name);
// The same with the constituents at fill time (NULL = unknown) and the parts of a mix (NULL = none; else each used
// part: id 1..255, pct 1..100, together 100)
bool pets_set_food_ex(int dev, int bowl, uint32_t since, uint16_t kcal10, const char *name,
                      const uint16_t nutr[PETS_NUTR], const pets_part_t parts[PETS_PARTS]);
bool pets_food_delete(int dev, int bowl, uint32_t since);   // removes the entry that starts at `since`
void pets_food_clear(int dev);      // feeder forgotten
uint32_t pets_version(void);        // changes on every change of profiles or food
uint16_t pets_kcal10_at(const feeder_food_t *f, int bowl, uint32_t t);   // food energy at time t (0 = unknown)
uint16_t pets_food_kcal10(int dev, int bowl, uint32_t t);                 // same, from the stored list (no copy)
uint32_t pets_goal(int pet);        // kcal per day (set by hand or computed; 0 = unknown)

// Profile details (since 1.8.0, nvs2 "px<N>"; the 1.7.0 profile "t<N>" stays as it is): sex, neutered, birth, activity,
// outdoor, body condition score and the feline BMI measurement. With details stored the goal comes from the ideal
// weight (kcal.h kcal_goal_auto); a goal set by hand still wins. ext = false: animal without details (old factor).
typedef struct {
    uint8_t ext;                   // 1 = details stored
    uint8_t sex;                   // 0 unknown, 1 male, 2 female
    uint8_t neutered;              // 0 no, 1 yes, 2 unknown
    uint8_t activity;              // 0 lazy, 1 normal, 2 active
    uint8_t outdoor;               // goes outside too
    uint8_t bcs;                   // 1..9, 0 = not judged
    uint16_t birth_ym;             // year * 12 + month - 1, 0 = unknown
    uint16_t rib_mm, leg_mm;       // feline BMI, 0 = not measured
    char cond[96];                 // known conditions, free text UTF-8 (e.g. "Arthrose, Nierenschwaeche"), "" = none
    uint8_t flags;                 // since 1.9.0: PET_X_WEIGHT_MANUAL; profiles stored by 1.8.x end before this field (0)
} pet_ext_t;
#define PET_X_WEIGHT_MANUAL 0x01   // weight only by hand; default (0): the litter box scale updates the weight
// Litter box weight (since 1.9.0): unless the animal is set to "by hand", a plausible scale weight (0.5..65 kg, within
// +-20 % of the stored weight, any if none is stored) becomes the profile weight. true = taken over.
bool pets_weight_from_scale(int pet, uint16_t weight_g);
void pets_ext_get(int pet, pet_ext_t *out);
bool pets_ext_set(int pet, const pet_ext_t *in);
void pets_profile_of(int pet, kcal_profile_t *out);   // for kcal_* (age from the clock)

// Animal of a record (see the rules at the top); -1 = strange animal or unknown
int pets_meal_pet(const catlog_entry_t *e);

// "Chip anlernen" on the display: the chip belongs to animal 1 from now on; without animal 1 it is created as the
// cat "Milow" (default name)
void pets_learn_chip(const uint8_t chip[7]);

typedef struct {
    int32_t kcal10;                // kcal*10 eaten today (local day)
    int32_t g10;                   // grams*10 eaten today
    uint16_t meals;                // meals today
    bool known;                    // false: a meal of today was in a bowl without known food
    uint32_t last_t;               // newest meal (any day in the scanned window, 0 = none)
    int8_t last_dev;               // its feeder
} pets_day_t;

typedef struct {
    pets_day_t pet[PETS_MAX];
    struct {
        int32_t kcal10;            // kcal*10 eaten today at this feeder by the own animals (all of them)
        int32_t g10;               // grams*10, same
        uint16_t meals;            // meals, same
        bool known;
        int32_t bowl10[2];         // since 1.10.5: grams*10 eaten today from each bowl (big bowl: all in [0])
        uint8_t pets;              // bit mask: animals that ate here in the last 14 days
    } dev[PETS_FEEDERS];
    uint8_t pets;                  // bit mask: animals that exist
} pets_summary_t;

// Today per animal and per feeder, from the history; cached (new record, changed food/chips/day, or 60 s)
void pets_summary(pets_summary_t *out);
