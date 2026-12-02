// Host test of main/memwatch.c: a new heap low is attributed to what ran since the previous check, long
// activities count until they end, a higher watermark changes nothing, the counters for "below 16 KB" and
// the smallest block work, the URI loses its query. Build and run: tools/test_memwatch.sh
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
uint32_t g_free = 60000, g_min = 50000;
size_t g_block = 30000;
int64_t g_now_us = 5 * 1000000LL;
static bool g_sync;
bool net_time_synced(void) { return g_sync; }
#include "../main/memwatch.c"

static int fails;
#define EXPECT(c, ...) do { if (!(c)) { fails++; printf("FEHLER %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void)
{
    memwatch_t w;
    check(NULL);   // first check during start: nothing marked
    memwatch_get(&w);
    EXPECT(w.min == 50000 && !strcmp(w.what, "start") && w.at == 0 && w.up_s == 5, "Start: %u %s", w.min, w.what);

    // web request with query and a summary in the same interval -> new low, both named
    g_now_us = 120 * 1000000LL;
    g_sync = true;
    memwatch_begin(MW_WEB, "/api/events?n=48&before=7");
    memwatch_end(MW_WEB);
    memwatch_begin(MW_STATS, NULL);
    memwatch_end(MW_STATS);
    g_min = 20000; g_free = 15000; g_block = 9000;
    check(NULL);
    memwatch_get(&w);
    EXPECT(w.min == 20000 && !strcmp(w.what, "web /api/events, statistik"), "Web+Statistik: %u '%s'", w.min, w.what);
    EXPECT(w.at >= 1700000000u && w.up_s == 120 && w.block == 9000, "Zeit/Block: %u %u %u", w.at, w.up_s, w.block);
    EXPECT(w.below16k == 1 && w.block_min == 9000, "Zaehler: %u %u", w.below16k, w.block_min);

    // long MQTT run spans two checks: still attributed in the second interval
    g_free = 40000; g_block = 20000;
    memwatch_begin(MW_MQTT, NULL);
    check(NULL);                       // watermark unchanged: no new low, "what" stays
    memwatch_get(&w);
    EXPECT(!strcmp(w.what, "web /api/events, statistik"), "unveraendert: '%s'", w.what);
    g_min = 18000;
    check(NULL);
    memwatch_end(MW_MQTT);
    memwatch_get(&w);
    EXPECT(w.min == 18000 && !strcmp(w.what, "mqtt"), "MQTT laeuft noch: '%s'", w.what);

    // after it ended: one more interval carries it, then a low without marks is "-"
    check(NULL);
    g_min = 17000;
    check(NULL);
    memwatch_get(&w);
    EXPECT(w.min == 17000 && !strcmp(w.what, "-"), "ohne Markierung: '%s'", w.what);
    EXPECT(w.below16k == 1 && w.block_min == 9000, "Zaehler danach: %u %u", w.below16k, w.block_min);

    // nesting and unknown activities do not break anything; a long URI is cut
    memwatch_begin(MW_N, NULL);
    memwatch_end(MW_N);
    memwatch_end(MW_SD);   // end without begin
    memwatch_begin(MW_WEB, "/api/a-very-long-path-that-does-not-fit-in-the-buffer");
    memwatch_end(MW_WEB);
    g_min = 16000;
    check(NULL);
    memwatch_get(&w);
    EXPECT(!strncmp(w.what, "web /api/a-very-long-path-that-d", 32) && strlen(w.what) == 4 + 31, "lange URI: '%s'", w.what);

    if (fails) { printf("%d Fehler\n", fails); return 1; }
    printf("Speicherwaechter: 9 Pruefungen ok\n");
    return 0;
}
