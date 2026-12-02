// Animal profile per feeder (one animal per feeder, index = feeder index): species, weight, daily energy goal and the
// food in each bowl with the time it was put in - so a meal is counted with the food that was in the bowl then,
// also after the food was changed. Stored in NVS "pets"/"p<N>". Name and photo: catinfo.h.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define PETS_MAX 4
#define PETS_FOOD_HIST 6           // food changes kept per bowl (older meals use the oldest known food)
#define PETS_FOOD_NAME 40          // UTF-8 incl. NUL

typedef enum { PET_CAT = 0, PET_DOG = 1 } pet_species_t;

typedef struct {
    uint32_t since;                // unix time the food was put in (0 = slot unused)
    uint16_t kcal10;               // kcal per 100 g * 10 (0 = unknown)
    char name[PETS_FOOD_NAME];
} pet_food_t;

typedef struct {
    uint8_t species;               // pet_species_t
    uint8_t factor_pct;            // activity factor for the goal, 100 = 1.0 (default 100)
    uint16_t weight_g;             // body weight (0 = unknown)
    uint16_t goal_kcal;            // daily goal set by hand (0 = from weight and factor)
    pet_food_t food[2][PETS_FOOD_HIST];   // per bowl (big bowl: [0]), oldest first
} pet_t;

void pets_init(void);
void pets_get(int pet, pet_t *out);
bool pets_set_profile(int pet, uint8_t species, uint16_t weight_g, uint8_t factor_pct, uint16_t goal_kcal);
// New food in a bowl from `since` on (0 = now). A change within 10 minutes of the last one replaces it.
bool pets_set_food(int pet, int bowl, uint32_t since, uint16_t kcal10, const char *name);
void pets_clear(int pet);                     // feeder forgotten: profile and food back to defaults
uint32_t pets_version(void);                  // changes on every change
uint16_t pets_kcal10_at(const pet_t *p, int bowl, uint32_t t);   // food energy at time t (0 = unknown)
uint32_t pets_goal(int pet);                  // kcal per day (set by hand or computed; 0 = unknown)
// kcal*10 eaten today (local day) by the animal of a feeder, from the history; cached, cheap to call often.
// *known = false when a meal of today was in a bowl without known food.
int32_t pets_kcal_today10(int pet, bool *known);
