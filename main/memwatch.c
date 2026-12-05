#include "memwatch.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"

#include "net.h"

#define CHECK_US (100 * 1000)

static const char *const NAMES[MW_N] = {"web", "mqtt", "statistik", "update", "sd"};

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static uint8_t s_active[MW_N];   // nesting depth per activity
static uint8_t s_seen;           // bit per activity: ran since the last check
static int64_t s_web_since;   // start of the web request running now (since 1.10.0)
static char s_uri[32];           // URI of the latest web request
static memwatch_t s_w;

void memwatch_begin(mw_act_t a, const char *detail)
{
    if (a >= MW_N) return;
    portENTER_CRITICAL(&s_mux);
    if (a == MW_WEB && !s_active[a]) s_web_since = esp_timer_get_time();
    if (s_active[a] < 255) s_active[a]++;
    s_seen |= 1u << a;
    if (a == MW_WEB && detail) {
        size_t n = strcspn(detail, "?");   // without the query
        if (n >= sizeof s_uri) n = sizeof s_uri - 1;
        memcpy(s_uri, detail, n);
        s_uri[n] = 0;
    }
    portEXIT_CRITICAL(&s_mux);
}

void memwatch_end(mw_act_t a)
{
    if (a >= MW_N) return;
    portENTER_CRITICAL(&s_mux);
    if (s_active[a]) s_active[a]--;
    portEXIT_CRITICAL(&s_mux);
}

bool memwatch_web_busy(char *uri, unsigned n, int64_t *since_us)
{
    portENTER_CRITICAL(&s_mux);
    const bool busy = s_active[MW_WEB] != 0;
    if (busy) {
        *since_us = s_web_since;
        if (n) { strncpy(uri, s_uri, n - 1); uri[n - 1] = 0; }
    }
    portEXIT_CRITICAL(&s_mux);
    return busy;
}

static void check(void *arg)
{
    (void)arg;
    const uint32_t min = esp_get_minimum_free_heap_size();
    const uint32_t freeb = esp_get_free_heap_size();
    const uint32_t block = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
    uint8_t seen;
    char uri[sizeof s_uri];
    portENTER_CRITICAL(&s_mux);
    seen = s_seen;
    s_seen = 0;
    for (int i = 0; i < MW_N; i++)
        if (s_active[i]) s_seen |= 1u << i;   // still running: counts for the next interval too
    memcpy(uri, s_uri, sizeof uri);
    portEXIT_CRITICAL(&s_mux);

    if (freeb < 16 * 1024) s_w.below16k++;
    if (!s_w.block_min || block < s_w.block_min) s_w.block_min = block;
    if (s_w.min && min >= s_w.min) return;
    s_w.min = min;
    s_w.block = block;
    s_w.up_s = (uint32_t)(esp_timer_get_time() / 1000000);
    s_w.at = net_time_synced() ? (uint32_t)time(NULL) : 0;
    size_t o = 0;
    s_w.what[0] = 0;
    for (int i = 0; i < MW_N; i++) {
        if (!(seen & (1u << i))) continue;
        int k = snprintf(s_w.what + o, sizeof s_w.what - o, "%s%s%s%s", o ? ", " : "", NAMES[i],
                         i == MW_WEB && uri[0] ? " " : "", i == MW_WEB ? uri : "");
        if (k < 0 || (size_t)k >= sizeof s_w.what - o) break;
        o += (size_t)k;
    }
    if (!o) snprintf(s_w.what, sizeof s_w.what, "%s", s_w.up_s < 60 ? "start" : "-");
}

void memwatch_start(void)
{
    static esp_timer_handle_t t;
    if (t) return;
    const esp_timer_create_args_t a = {.callback = check, .name = "memwatch"};
    if (esp_timer_create(&a, &t) == ESP_OK) esp_timer_start_periodic(t, CHECK_US);
}

void memwatch_get(memwatch_t *out) { *out = s_w; }   // a torn read is harmless (diagnosis only)
