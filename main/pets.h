// Animals and food (since 1.5.0 an animal is no longer tied to a feeder):
//  - animal 0..PETS_MAX-1 (same index as name/photo in catinfo.h; it exists when it has a name): species, weight,
//    activity factor, daily goal. NVS "pets"/"t<N>".
//  - food per feeder and bowl with the time it was put in, oldest first, so a meal is counted with the food that was
//    in that bowl then, also after the food was changed. NVS "pets"/"f<N>".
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

typedef struct {
    uint32_t since;                // unix time the food was put in (0 = slot unused)
    uint16_t kcal10;               // kcal per 100 g * 10 (0 = unknown)
    char name[PETS_FOOD_NAME];
} pet_food_t;

typedef struct {
    pet_food_t food[2][PETS_FOOD_HIST];   // per bowl (big bowl: [0]), oldest first
} feeder_food_t;

// Own food sorts ("Meine Sorten", since 1.6.0): entered once, picked again with one tap, also as part of a mix.
// The bowl history keeps its own copy of name and energy, so changing or deleting a sort changes no past meal.
// NVS "pets"/"sorts". The first start of 1.6.0 fills it from the names already in the bowl histories.
#define PETS_SORTS 16
typedef struct {
    uint16_t kcal10;               // kcal per 100 g * 10 (1..9000)
    char name[PETS_FOOD_NAME];
} pets_sort_t;
int pets_sorts_get(pets_sort_t out[PETS_SORTS]);          // number of sorts, in the order they were saved
bool pets_sort_save(const char *name, uint16_t kcal10);   // same name: new energy; else appended (full: false)
bool pets_sort_delete(const char *name);

void pets_init(void);               // after catinfo_init()
void pets_get(int pet, pet_t *out);
bool pets_set_profile(int pet, uint8_t species, uint16_t weight_g, uint8_t factor_pct, uint16_t goal_kcal);
void pets_clear(int pet);           // animal deleted: profile back to defaults

void pets_food_get(int dev, feeder_food_t *out);
// New food in a bowl from `since` on (0 = now), sorted into the history. An entry within 10 minutes of `since`
// is replaced (correction). Full: the oldest entry goes.
bool pets_set_food(int dev, int bowl, uint32_t since, uint16_t kcal10, const char *name);
bool pets_food_delete(int dev, int bowl, uint32_t since);   // removes the entry that starts at `since`
void pets_food_clear(int dev);      // feeder forgotten
uint32_t pets_version(void);        // changes on every change of profiles or food
uint16_t pets_kcal10_at(const feeder_food_t *f, int bowl, uint32_t t);   // food energy at time t (0 = unknown)
uint16_t pets_food_kcal10(int dev, int bowl, uint32_t t);                 // same, from the stored list (no copy)
uint32_t pets_goal(int pet);        // kcal per day (set by hand or computed; 0 = unknown)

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
        uint8_t pets;              // bit mask: animals that ate here in the last 14 days
    } dev[PETS_FEEDERS];
    uint8_t pets;                  // bit mask: animals that exist
} pets_summary_t;

// Today per animal and per feeder, from the history; cached (new record, changed food/chips/day, or 60 s)
void pets_summary(pets_summary_t *out);
