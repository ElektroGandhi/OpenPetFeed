// Lifetime statistics over the feeding log - the same formulas as the web app's "Einblicke"
// (web/index.html): a visit (lid closed by the cat or an intruder, actions 1/2) is a meal when at
// least 1 g was eaten; eaten = drop of the left bowl + drop of the right bowl (only decreases count).
// Plain C (no ESP-IDF) so it is unit tested on the PC (tools/test_catstats.c).
#pragma once

#include <stdint.h>

#define CATSTATS_EAT_MIN_G10 10   // 1.0 g in tenths of a gram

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
} catstats_t;

void catstats_reset(catstats_t *s);
// grams*10 eaten in one lid cycle (only decreases count) and whether that makes it a meal
int32_t catstats_eaten10(int16_t l_from, int16_t l_to, int16_t r_from, int16_t r_to);
int catstats_is_meal(uint8_t action, int32_t eaten10);
// weights in tenths of a gram as stored in the log
void catstats_add(catstats_t *s, uint8_t action, uint16_t secs, int16_t l_from, int16_t l_to, int16_t r_from, int16_t r_to);
