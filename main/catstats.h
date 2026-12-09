// Lifetime statistics over the feeding log - the same formulas as the web app's "Einblicke"
// (web/index.html): a visit (lid closed by the cat or an intruder, actions 1/2) is a meal when at
// least 1 g was eaten; eaten = drop of the left bowl + drop of the right bowl (only decreases count).
// Favourite bowl = the bowl that is eaten empty fastest after a refill (see catstats_add).
// Weights are net (after tara) and never below 0; in big-bowl mode (one bowl on both load cells)
// left + right is the one bowl. Records must be added oldest first.
// Plain C (no ESP-IDF) so it is unit tested on the PC (tools/test_catstats.c).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define CATSTATS_EAT_MIN_G10  10   // 1.0 g in tenths of a gram
#define CATSTATS_FILL_MIN_G10 20   // rise of more than 2 g = the bowl was refilled
#define CATSTATS_EMPTY_G10    20   // at most 2 g (or 10 % of the refill) left = eaten empty

typedef struct {
    uint32_t visits;        // actions 1 and 2
    uint32_t meals;         // visits with >= 1 g eaten
    uint32_t lid_cycles;    // actions 1, 2 and 5 (lid closed by cat, intruder, by hand)
    int64_t sum_l10;        // grams*10 eaten from the left bowl (meals only)
    int64_t sum_r10;        // ... right bowl
    int32_t min_meal10;     // smallest / largest meal, grams*10 (valid when meals > 0)
    int32_t max_meal10;
    uint64_t secs_sum;      // lid open time of meals
    uint32_t secs_max;      // longest meal ("Längstes Festmahl")
    // favourite bowl: time from a refill until the bowl is eaten empty, per bowl
    uint32_t fill_t[2];     // unix time of the pending refill (0 = none)
    int32_t fill_g10[2];    // weight right after that refill
    uint32_t empty_n[2];    // completed refill -> empty cycles
    uint64_t empty_secs[2]; // their total duration
} catstats_t;

void catstats_reset(catstats_t *s);
// grams*10 eaten in one lid cycle (only decreases count; big bowl: both load cells are one bowl)
int32_t catstats_eaten10(bool big_bowl, int32_t l_from, int32_t l_to, int32_t r_from, int32_t r_to);
// a lid cycle closed by the cat or an intruder (actions 1/2) with at least 1 g eaten
int catstats_is_meal(uint8_t action, int32_t eaten10);
// weights in tenths of a gram, net (after tara); unix_t 0 = time unknown (no emptying speed)
// own: the visit counts for the own cat(s) - false for a chip without a name while other chips have names
// (lid cycles and the refill/empty tracking of the bowls count every visit)
void catstats_add(catstats_t *s, uint32_t unix_t, uint8_t action, uint16_t secs, bool big_bowl, bool own,
                  int32_t l_from, int32_t l_to, int32_t r_from, int32_t r_to);

// Favourite bowl: 0 left, 1 right, -1 unknown. *avg_secs = its average time from refill to empty
// (0 when decided by the eaten amount because no bowl was eaten empty yet).
int catstats_favourite(const catstats_t *s, uint32_t *avg_secs);

// ---- since 1.10.4: continuity of the bowl readings (hub.c, before an event is logged). A cat or intruder visit
// (action 1/2) cannot start with more food than was left after the previous closing event: the feeder reads the
// "from" weight while the cat already leans on the bowl. Only a refill by hand (action 5) adds food; a tare
// (action 6) starts anew. *l_from / *r_from are lowered if needed; the "to" readings become the new reference.
typedef struct {
    bool have;
    float l, r;
} catstats_cont_t;
void catstats_continuity(catstats_cont_t *c, uint8_t action, float *l_from, float l_to, float *r_from, float r_to);

// ---- since 1.10.4: food added by hand while the cat holds the lid open. The feeder only weighs at opening and
// closing, so such a visit ends with more than it began (at least CATSTATS_REFILL_G more). What the cat ate is then
// unknown; it is estimated as "refilled up to the fill target": *from becomes the target (if the target is above
// the end weight), else the end weight (eaten 0). Returns 0 = no refill, 1 = refilled, amount unknown,
// 2 = refilled, eaten estimated from the target. Call after catstats_continuity.
#define CATSTATS_REFILL_G 5.0f
uint8_t catstats_refill(float *from, float to, float target);
