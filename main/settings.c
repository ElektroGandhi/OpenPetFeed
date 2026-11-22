#include "settings.h"

#include <string.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "nvs.h"

#define VERSION 2   // 2: wet-food flag replaced the meal time window

typedef struct {
    uint8_t version;
    settings_t s;
} stored_t;

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static settings_t s_set = {
    .brightness = 80,
    .night_on = false, .night_from = 22 * 60, .night_to = 6 * 60 + 30,
    .wet = {false, false},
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
    stored_t st;
    size_t n = sizeof st;
    if (nvs_get_blob(h, "set", &st, &n) == ESP_OK && n == sizeof st && st.version == VERSION) {
        clamp(&st.s);
        s_set = st.s;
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
        nvs_set_blob(h, "set", &st, sizeof st);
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
