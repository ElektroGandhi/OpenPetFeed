// Energy calculations (plain C, unit tested on the PC: tools/test_kcal.c). Same formulas as the web app.
#pragma once
#include <stdbool.h>
#include <stdint.h>

// kcal*10 of a meal: grams*10 eaten per bowl, food energy in kcal per 100 g * 10 per bowl (0 = unknown)
int32_t kcal_meal10(int32_t l10, int32_t r10, uint16_t kl10, uint16_t kr10);
// Daily energy need in kcal: resting energy 70 * kg^0.75 (NRC 2006) times factor_pct / 100; 0 if the weight is unknown
uint32_t kcal_goal(uint16_t weight_g, uint8_t factor_pct);

// ---- since 1.8.0: ideal weight and the daily goal from the animal's profile (same formulas in the web app, KCAL block)
typedef struct {
    uint8_t species;       // 0 cat, 1 dog
    uint8_t neutered;      // 0 no, 1 yes, 2 unknown (counts as neutered)
    uint8_t activity;      // 0 lazy, 1 normal, 2 active
    uint8_t outdoor;       // 1 = goes outside too (cats: +0.1)
    uint8_t bcs;           // body condition score 1..9 (5 = ideal), 0 = not judged
    int16_t age_m;         // age in months, -1 = unknown
    uint16_t rib_mm;       // feline BMI: ribcage circumference behind the 9th rib (mm), 0 = not measured
    uint16_t leg_mm;       // feline BMI: lower hind leg, knee to heel (mm), 0 = not measured
} kcal_profile_t;
// Body fat in % * 10 from the feline BMI (Hawthorne & Butterwick 2000): ((rib/0.7062) - leg) / 0.9156 - leg, cm;
// -1 = not measured or implausible (outside 3..70 %)
int kcal_fat10(uint16_t rib_mm, uint16_t leg_mm);
// Ideal weight in g: cats with a measurement -> lean mass at 20 % body fat; else BCS (each point above 5 = 10 %
// overweight); else the weight itself
uint16_t kcal_ideal_g(uint16_t weight_g, const kcal_profile_t *p);
// Factor * 100 for the resting energy at the ideal weight (WSAVA / NRC rules of thumb, see docs/KONZEPT_TIER_GESUNDHEIT.md)
uint8_t kcal_factor_pct(const kcal_profile_t *p, uint16_t weight_g, uint16_t ideal_g);
// Daily goal = 70 * ideal_kg^0.75 * factor; 0 if the weight is unknown
uint32_t kcal_goal_auto(uint16_t weight_g, const kcal_profile_t *p);

// ---- since 1.10.0: fill targets (fill.c). kcal10 = kcal per 100 g x 10. The wet bowl gets one can of can_g grams; the
// dry bowl the rest of the goal in grams, (goal - can kcal) / dry kcal per gram, rounded, 0...500. false: a kcal value
// is unknown (0). Same in the web app (KCAL block, kcalFillSplit).
bool kcal_fill_split(uint32_t goal, uint16_t can_g, uint16_t kcal10_wet, uint16_t kcal10_dry,
                     uint16_t *wet_g, uint16_t *wet_kcal, uint16_t *dry_g, uint16_t *dry_kcal);

// ---- since 1.10.5: fill targets for NOW (what should be in the bowls at this moment), sent to the feeder so its LEDs
// only ask for a refill while something of today's allowance is still missing. Wet: the rest of today's can
// (can - wet eaten today, at least 0). Dry: (goal - kcal eaten today - kcal of that wet rest) in grams, 0...500.
// eaten_kcal10 = kcal*10 eaten today by the animal, wet_eaten10 = grams*10 eaten today from the wet bowl.
bool kcal_fill_now(uint32_t goal, int32_t eaten_kcal10, uint16_t can_g, int32_t wet_eaten10, uint16_t kcal10_wet,
                   uint16_t kcal10_dry, uint16_t *wet_g, uint16_t *dry_g);
