// SurePet hub logic: pairing (MiWi association), beacon handling, data exchange.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "radio.h"

#define HUB_MAX_DEVS 4

typedef struct {
    bool used;
    uint8_t ext[8];               // on-air order
    uint16_t short_addr;
    bool online;
    int64_t last_seen_us;
    float battery_v;              // 0 = unknown
    float left_g, right_g;        // last known bowl weights
    uint8_t bowls;                // 1 = one big bowl on both load cells, 2 = two bowls (0 = unknown)
    bool lid_open;
    bool lid_animal;              // lid is open because an animal opened it (not by hand)
    bool decoded;                 // at least one DATA frame could be decrypted (status fields valid)
    int8_t rssi;                  // last RSSI seen at the board
    uint32_t beacons, data_rx, data_undecoded;
    int64_t last_activity_us;     // last DATA frame (the feeder only sends data on events)
    bool need_restart;            // data arrives but no known key fits (feeder should be restarted)
    uint16_t hw, fw;              // from DeviceInfo (0 = unknown)
    bool right_approx;            // right bowl weight decoded with a not fully known key byte
    float zero_l, zero_r;
    uint16_t close_delay_ms;      // last value set or reported (0xffff = unknown)
                                  // zero_l/r: software tara, raw readings taken as 0 g after a confirmed tara
    float fill_l, fill_r;         // raw reading after the last refill (0 = unknown); big bowl: fill_l = left + right
    float target_l, target_r;     // target weights (0 = unknown)
    int64_t last_event_us;
} hub_dev_info_t;

// One completed meal / lid cycle (closing event)
typedef struct {
    int64_t t_us;
    uint8_t dev;                  // feeder index
    int64_t unix_t;               // wall clock (0 if the time was not known yet)
    uint8_t action;               // 1 animal closed, 2 intruder, 5 manual closed
    uint16_t secs;
    float eaten_l, eaten_r;       // grams that disappeared (from - to)
    float l_from, l_to, r_from, r_to;   // raw bowl readings (before software tara)
} hub_feed_t;

// Called from the hub task with a short human-readable event line
typedef void (*hub_event_cb_t)(const char *line);

void hub_init(hub_event_cb_t cb);
// "Chip anlernen" (since 1.7.0, display hub page): for `seconds` the next microchip any feeder reports goes to
// the learn callback (main.c: pets_learn_chip -> animal 1). The feeder itself learns which chips may open the lid
// with its own button; this only tells the hub whose chip it is.
typedef void (*hub_learn_cb_t)(const uint8_t chip[7]);
void hub_set_learn_cb(hub_learn_cb_t cb);
void hub_learn_start(int seconds);          // 0 = stop
int hub_learn_remaining(void);              // seconds left, 0 = not learning
bool hub_learn_last(uint8_t chip[7]);       // chip learned last (since boot), false = none
void hub_handle_frame(const radio_frame_t *f, const mac_hdr_t *h);   // call for every received frame
void hub_tick(void);                                                  // call periodically (~50 ms)

void hub_pairing_open(uint32_t seconds);
uint32_t hub_pairing_remaining(void);

// Commands, queued and delivered at the device's next beacon. dev = index, -1 = first paired device
bool hub_cmd_zero(int dev, uint8_t which);              // 1 left, 2 right, 3 both
bool hub_cmd_target(int dev, uint8_t bowl, float grams);// bowl 0 left/single, 1 right
bool hub_cmd_get(int dev, uint8_t msg_type);
bool hub_cmd_get_sub(int dev, uint8_t msg_type, int sub);
int hub_log_get(int i, char *out, size_t len);   // recent hub events, i = 0 oldest; returns count
bool hub_cmd_close_delay(int dev, uint16_t ms);         // 0 fast, 4000 normal, 20000 slow
bool hub_cmd_bowls(int dev, uint8_t bowls);             // 1 = one big bowl on both load cells, 2 = two bowls
uint32_t hub_tare_acks(void);                           // increments when the feeder confirms a tara

bool hub_get_dev(int idx, hub_dev_info_t *out);
int hub_get_feeds(hub_feed_t *out, int max);            // newest first, all feeders (see hub_feed_t.dev)
void hub_totals(int dev, float *eaten_g, int *meals);   // lifetime of a feeder (persistent log)
int hub_dev_count(void);                                // paired feeders
int hub_dev_next(int idx, int step);                    // next/previous paired feeder index (wraps), -1 = none
void hub_forget(int idx);                               // unpair one feeder (its history stays)
void hub_forget_all(void);
