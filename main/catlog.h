// Persistent feeding history: ring log in the "catlog" flash partition (survives restarts).
// With the SD archive switched on (main/storage.c) every record is also copied to the card,
// so nothing is lost when the ring wraps; the flash ring then is only the buffer.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "catstats.h"

#define CATLOG_DEVS 4             // feeders (= HUB_MAX_DEVS); statistics, tara and last meal are kept per feeder

typedef struct {
    uint32_t seq;            // running number, newest = highest
    int64_t unix_t;          // wall clock of the event
    uint8_t action;          // feeder action (1 animal closed, 2 intruder, 5 manual closed, ...)
    uint16_t secs;           // lid open time
    bool big_bowl;           // one big bowl on both load cells (weights: left + right)
    uint8_t chip[7];         // microchip from the feeder's feed message (all 0 = none / older record)
    uint8_t dev;             // feeder index 0..CATLOG_DEVS-1 (records before 1.4.0: 0)
    float l_from, l_to, r_from, r_to;   // raw bowl readings in grams
    uint8_t refill;          // since 1.10.4: 1 left / 2 right refilled during the cat's visit, 4 left / 8 right: the
                             // eaten amount is estimated from the fill target (else unknown, 0 g); see catstats_refill
} catlog_entry_t;

// On-flash / on-card record, 32 bytes
#define CATLOG_REC_SIZE 32
#define CATLOG_MAGIC    0xCA7F
#define CATLOG_F_BIG    0x01     // flags: big-bowl mode
#define CATLOG_F_REFILL_SHIFT 1  // flags bits 1..4: catlog_entry_t.refill (since 1.10.4; 0 in older records)
typedef struct __attribute__((packed)) {
    uint16_t magic;
    uint32_t seq;
    uint32_t unix_t;
    uint8_t action;
    uint8_t flags;
    uint16_t secs;
    int16_t l_from, l_to, r_from, r_to;   // grams * 10
    uint8_t chip[7];                      // microchip as sent by the feeder (0 in records before 2026-11-23)
    uint8_t dev;                          // feeder index + 1 (0 = record before 1.4.0 = feeder 0)
    uint8_t reserved;
    uint8_t sum;                          // xor of bytes 0..30
} catlog_rec_t;

bool catlog_init(void);                         // scans the partition, finds the write position
bool catlog_append(const catlog_entry_t *e);    // seq is assigned here
uint32_t catlog_count(void);                    // entries stored in flash
uint32_t catlog_newest_seq(void);               // 0 = empty

// Read up to max entries, newest first, starting `skip` entries back from the newest.
int catlog_read(catlog_entry_t *out, int max, uint32_t skip);
// Raw records with seq >= from, oldest first (for the SD archive). Returns the count.
int catlog_read_raw_from(uint32_t from, catlog_rec_t *out, int max);

bool catlog_rec_valid(const catlog_rec_t *r);
void catlog_rec_decode(const catlog_rec_t *r, catlog_entry_t *out);

int catlog_rec_dev(const catlog_rec_t *r);      // feeder index of a record (0..CATLOG_DEVS-1)

// Tara point (raw grams) of a feeder, used for its statistics; changing it rebuilds them (see storage.c)
void catlog_set_zero(int dev, float zl, float zr);
// add one record with the current tara to the statistics of its feeder (st: CATLOG_DEVS entries)
void catlog_stats_account(catstats_t st[CATLOG_DEVS], const catlog_rec_t *r);
void catlog_stats_reset_all(catstats_t st[CATLOG_DEVS]);
// Statistics over the flash ring, oldest first. *upto = newest seq included.
void catlog_scan_stats(catstats_t out[CATLOG_DEVS], uint32_t *upto);
// Replace the running statistics (e.g. computed over the SD archive up to seq `upto`);
// records in flash newer than that are added on top.
void catlog_adopt_stats(const catstats_t st[CATLOG_DEVS], uint32_t upto);
bool catlog_take_rebuild_request(void);         // tara changed since the last rebuild
bool catlog_take_drop_notice(void);              // old records left the flash ring since the last call
// Microchips that have a name (catinfo): once there is one, a visit with another chip is a strange cat
// and does not count for the statistics and the last meal. Changing the list rebuilds the statistics.
void catlog_set_named_chips(const uint8_t (*chips)[7], int n);
bool catlog_chip_own(const uint8_t chip[7]);  // visit of the own cat (no chip, no names yet, or a named chip)

// Totals of the running statistics of a feeder (flash log, or the SD archive while it is active)
void catlog_totals(int dev, float *eaten_g, uint32_t *meals, uint32_t *lid_cycles);

// Newest meal of a feeder (lid closed by the animal, >= 1 g eaten); false if there is none
bool catlog_last_meal(int dev, catlog_entry_t *out);

// Full statistics of a feeder, same source as catlog_totals (favourite bowl, smallest/largest meal, ...)
void catlog_stats(int dev, catstats_t *out);

// Grams*10 eaten per bowl in one record (with the feeder's current tara; big bowl: all on the left)
void catlog_eaten10(const catlog_entry_t *e, int32_t *l10, int32_t *r10);
