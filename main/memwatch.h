// Memory watch: remembers WHEN the free heap reached its lowest point and WHAT was running then.
// Activities mark themselves with memwatch_begin()/memwatch_end(); a 100 ms timer compares the
// heap watermark (esp_get_minimum_free_heap_size, exact) and attributes a new low to the
// activities seen since the previous check. Unattributed lows are Wi-Fi, radio or display.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { MW_WEB, MW_MQTT, MW_STATS, MW_OTA, MW_SD, MW_N } mw_act_t;

typedef struct {
    uint32_t min;          // lowest free heap since boot (bytes)
    uint32_t block;        // largest free block at that moment (bytes, measured at the next check)
    uint32_t up_s;         // seconds since boot when it happened
    uint32_t at;           // unix time when it happened (0 = clock not synced yet)
    char what[48];         // e.g. "web /api/events, mqtt" or "-" (nothing marked: Wi-Fi/radio/display)
    uint32_t below16k;     // how many checks found less than 16 KB free
    uint32_t block_min;    // smallest "largest free block" seen at any check
} memwatch_t;

void memwatch_start(void);
void memwatch_begin(mw_act_t a, const char *detail);   // detail may be NULL (web: the URI)
void memwatch_end(mw_act_t a);
void memwatch_get(memwatch_t *out);
// since 1.10.0 (web guard): the web request running right now, false = none. since_us: esp_timer time of its start.
bool memwatch_web_busy(char *uri, unsigned n, int64_t *since_us);
