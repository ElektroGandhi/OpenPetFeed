#include "store2.h"
#include "settings.h"

#include <string.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "esp_err.h"
#include "nvs.h"

#define VERSION 4   // 2: wet-food flag replaced the meal time window, 3: SD archive, updates, 4: calorie switch

typedef struct {     // version 2 layout, migrated on load
    uint8_t brightness;
    bool night_on;
    uint16_t night_from, night_to;
    bool wet[2];
} settings_v2_t;

typedef struct {     // version 3 layout, migrated on load
    uint8_t brightness;
    bool night_on;
    uint16_t night_from, night_to;
    bool wet[2];
    bool sd_archive;
    bool ota_allowed;
} settings_v3_t;

typedef struct {
    uint8_t version;
    settings_t s;
} stored_t;

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static settings_t s_set = {
    .brightness = 80,
    .night_on = false, .night_from = 22 * 60, .night_to = 6 * 60 + 30,
    .wet = {false, false},
    .sd_archive = false,
    .ota_allowed = true,
    .kcal_on = false,
};

static void clamp(settings_t *s)
{
    if (s->brightness < 5) s->brightness = 5;
    if (s->brightness > 100) s->brightness = 100;
    s->night_from %= 1440;
    s->night_to %= 1440;
}

void settings_init(void)
{
    nvs_handle_t h;
    if (nvs_open("ui", NVS_READONLY, &h) != ESP_OK) return;
    union { stored_t v4; struct { uint8_t version; settings_v3_t s; } v3; struct { uint8_t version; settings_v2_t s; } v2; } st;
    // version 4 has its own key "set4": "set" (version 3) stays as it was, so 1.4.x keeps its settings after a
    // rollback of the update
    size_t n = sizeof st;
    esp_err_t r = nvs_get_blob(h, "set4", &st, &n);
    if (r != ESP_OK) { n = sizeof st; r = nvs_get_blob(h, "set", &st, &n); }
    if (r == ESP_OK) {
        if (n == sizeof st.v4 && st.v4.version == VERSION) {
            clamp(&st.v4.s);
            s_set = st.v4.s;
        } else if (n == sizeof st.v3 && st.v3.version == 3) {   // calorie tracking stays off
            s_set.brightness = st.v3.s.brightness;
            s_set.night_on = st.v3.s.night_on;
            s_set.night_from = st.v3.s.night_from;
            s_set.night_to = st.v3.s.night_to;
            s_set.wet[0] = st.v3.s.wet[0];
            s_set.wet[1] = st.v3.s.wet[1];
            s_set.sd_archive = st.v3.s.sd_archive;
            s_set.ota_allowed = st.v3.s.ota_allowed;
            clamp(&s_set);
        } else if (n == sizeof st.v2 && st.v2.version == 2) {   // keep the display settings
            s_set.brightness = st.v2.s.brightness;
            s_set.night_on = st.v2.s.night_on;
            s_set.night_from = st.v2.s.night_from;
            s_set.night_to = st.v2.s.night_to;
            s_set.wet[0] = st.v2.s.wet[0];
            s_set.wet[1] = st.v2.s.wet[1];
            clamp(&s_set);
        }
    }
    nvs_close(h);
}

void settings_get(settings_t *out)
{
    taskENTER_CRITICAL(&s_mux);
    *out = s_set;
    taskEXIT_CRITICAL(&s_mux);
}

void settings_set(const settings_t *in)
{
    settings_t s = *in;
    clamp(&s);
    taskENTER_CRITICAL(&s_mux);
    s_set = s;
    taskEXIT_CRITICAL(&s_mux);
    stored_t st = {.version = VERSION, .s = s};
    nvs_handle_t h;
    if (nvs_open("ui", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_blob(h, "set4", &st, sizeof st);
        nvs_commit(h);
        nvs_close(h);
    }
}

static int minute_now(void)
{
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    return t.tm_hour * 60 + t.tm_min;
}

static bool in_window(int m, int from, int to)
{
    if (from == to) return false;
    return from < to ? (m >= from && m < to) : (m >= from || m < to);
}

bool settings_night_now(void)
{
    settings_t s;
    settings_get(&s);
    return s.night_on && in_window(minute_now(), s.night_from, s.night_to);
}

static int8_t s_med = -1;
bool settings_med_on(void)
{
    if (s_med < 0) { uint8_t v = 0; store2_get_u8("med_on", &v); s_med = v ? 1 : 0; }
    return s_med == 1;
}
void settings_set_med_on(bool on)
{
    s_med = on ? 1 : 0;
    store2_set_u8("med_on", on ? 1 : 0);
}
