// User settings (set from the web app, the main place for settings; stored in NVS "ui"/"set")
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t brightness;              // backlight 5..100 %
    bool night_on;                   // backlight off during the night window
    uint16_t night_from, night_to;   // minutes of the day (window may wrap midnight)
    bool wet[2];                     // wet-food bowl: once empty, its eye copies the other eye
    bool sd_archive;                 // copy the history to the SD card (nothing old gets overwritten)
    bool ota_allowed;                // accept firmware updates uploaded over Wi-Fi
    bool kcal_on;                    // calorie tracking (since 1.5.0, default off): food choice, kcal everywhere
} settings_t;

void settings_init(void);
void settings_get(settings_t *out);
void settings_set(const settings_t *in);   // validates, stores, applies at the next UI refresh

bool settings_night_now(void);             // inside the night window right now
