// Persistent feeding history: ring log in the "catlog" flash partition (survives restarts).
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "catstats.h"

typedef struct {
    uint32_t seq;            // running number, newest = highest
    int64_t unix_t;          // wall clock of the event
    uint8_t action;          // feeder action (1 animal closed, 2 intruder, 5 manual closed, ...)
    uint16_t secs;           // lid open time
    float l_from, l_to, r_from, r_to;   // raw bowl readings in grams
} catlog_entry_t;

bool catlog_init(void);                         // scans the partition, finds the write position
bool catlog_append(const catlog_entry_t *e);    // seq is assigned here
uint32_t catlog_count(void);                    // entries stored

// Read up to max entries, newest first, starting `skip` entries back from the newest.
int catlog_read(catlog_entry_t *out, int max, uint32_t skip);

// Lifetime totals over the whole log (computed at init, updated on append)
void catlog_totals(float *eaten_g, uint32_t *meals, uint32_t *lid_cycles);

// Newest meal in the log (lid closed by the cat, >= 1 g eaten); false if there is none
bool catlog_last_meal(catlog_entry_t *out);

// Full lifetime statistics (favourite bowl, smallest/largest meal, ... - see catstats.h)
void catlog_stats(catstats_t *out);
