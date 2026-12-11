// Fill targets from the daily goal (since 1.10.0): the wet bowl gets one can, the dry bowl the rest of the day's
// calories in grams. The feeder's LEDs then show how full each bowl is, measured against these targets.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define FILL_CAN_MIN 20
#define FILL_CAN_MAX 500

typedef struct {
    bool on;          // send the targets to the feeder (off: targets only by hand)
    uint16_t can_g;   // weight of one can of wet food (grams)
} fill_cfg_t;

typedef struct {
    int8_t pet;          // the animal of this feeder (-1 = none or several)
    int8_t wet_bowl;     // 0 left, 1 right (-1 = no single wet bowl)
    uint16_t goal;       // kcal per day of that animal
    uint16_t wet_g, wet_kcal, dry_g, dry_kcal;   // the day's plan: one can wet, the rest dry
    uint16_t wet_now, dry_now;                   // since 1.10.5: what should be in the bowls now (sent to the feeder)
    int32_t eaten_kcal10;                        // kcal*10 the animal ate today
    const char *why;     // NULL = plan usable, else why not (German, for the app)
} fill_plan_t;

// the arithmetic: kcal_fill_split() in kcal.h (same in the web app)
void fill_cfg_get(int dev, fill_cfg_t *out);       // default: off, 70 g
bool fill_cfg_set(int dev, const fill_cfg_t *in);  // nvs2 "fl<dev>"
bool fill_plan(int dev, fill_plan_t *out);         // false: see out->why
// since 1.10.6: what display and app show as the target while the fill target is on - the day's plan (one can wet,
// the rest dry), steady over the day. The feeder (LEDs) gets the rest of today instead. false: off or no plan.
bool fill_shown(int dev, float *target_l, float *target_r);
void fill_tick(void);                               // once a minute: send changed targets (now) of feeders that are "on"
