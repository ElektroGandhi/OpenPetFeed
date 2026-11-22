// Ring log of fixed 32-byte records in flash. Each 4 KB sector holds 128 records; when the
// writer enters a sector it erases it first, so the oldest sector is dropped as a whole.
// A record is valid when its magic and checksum match; at boot the highest seq marks the
// newest record and the write position continues after it.
#include "catlog.h"
#include "catstats.h"

#include <string.h>
#include "esp_log.h"
#include "esp_partition.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "catlog";

#define MAGIC        0xCA7F
#define REC_SIZE     32
#define SECTOR       4096
#define PER_SECTOR   (SECTOR / REC_SIZE)
#define EAT_MIN_G10  10           // 1.0 g: below that a visit counts as "only sniffed"

typedef struct __attribute__((packed)) {
    uint16_t magic;
    uint32_t seq;
    uint32_t unix_t;
    uint8_t action;
    uint8_t flags;
    uint16_t secs;
    int16_t l_from, l_to, r_from, r_to;   // grams * 10
    uint8_t reserved[9];
    uint8_t sum;                          // xor of bytes 0..30
} rec_t;
_Static_assert(sizeof(rec_t) == REC_SIZE, "record size");

static const esp_partition_t *s_part;
static SemaphoreHandle_t s_lock;
static uint32_t s_slots;        // total record slots
static uint32_t s_next;         // slot index to write next
static uint32_t s_next_seq;
static uint32_t s_count;
static catstats_t s_stats;   // statistics over the log (same formulas as the web app)
static rec_t s_last_meal;    // newest meal (magic 0 = none)
static rec_t s_secbuf[PER_SECTOR];   // one sector, used at init and under s_lock

static uint8_t checksum(const rec_t *r)
{
    const uint8_t *b = (const uint8_t *)r;
    uint8_t x = 0x5A;
    for (int i = 0; i < REC_SIZE - 1; i++) x ^= b[i];
    return x;
}

static bool valid(const rec_t *r) { return r->magic == MAGIC && r->sum == checksum(r); }

static int16_t g10(float g)
{
    float v = g * 10.0f;
    if (v > 32767) v = 32767;
    if (v < -32768) v = -32768;
    return (int16_t)(v < 0 ? v - 0.5f : v + 0.5f);
}

static void account(const rec_t *r)
{
    catstats_add(&s_stats, r->action, r->secs, r->l_from, r->l_to, r->r_from, r->r_to);
    if (catstats_is_meal(r->action, catstats_eaten10(r->l_from, r->l_to, r->r_from, r->r_to)) &&
        (!s_last_meal.magic || r->seq > s_last_meal.seq))
        s_last_meal = *r;
}

// Statistics over everything in the log (at start, and after the oldest sector was dropped)
static void scan_stats(void)
{
    rec_t *buf = s_secbuf;
    catstats_reset(&s_stats);
    memset(&s_last_meal, 0, sizeof s_last_meal);
    for (uint32_t sec = 0; sec < s_part->size / SECTOR; sec++) {
        if (esp_partition_read(s_part, sec * SECTOR, buf, SECTOR) != ESP_OK) continue;
        for (int i = 0; i < PER_SECTOR; i++)
            if (valid(&buf[i])) account(&buf[i]);
    }
}

bool catlog_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    s_part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x40, "catlog");
    if (!s_part) {
        ESP_LOGE(TAG, "partition 'catlog' missing (flash the new partition table)");
        return false;
    }
    s_slots = s_part->size / REC_SIZE;

    // scan all records sector by sector: find newest seq, count valid ones, compute totals
    rec_t *buf = s_secbuf;
    uint32_t best_seq = 0, best_slot = 0;
    bool any = false;
    for (uint32_t sec = 0; sec < s_part->size / SECTOR; sec++) {
        if (esp_partition_read(s_part, sec * SECTOR, buf, SECTOR) != ESP_OK) continue;
        for (int i = 0; i < PER_SECTOR; i++) {
            if (!valid(&buf[i])) continue;
            s_count++;
            account(&buf[i]);
            if (!any || buf[i].seq > best_seq) {
                best_seq = buf[i].seq;
                best_slot = sec * PER_SECTOR + i;
                any = true;
            }
        }
    }
    s_next = any ? (best_slot + 1) % s_slots : 0;
    s_next_seq = any ? best_seq + 1 : 1;
    ESP_LOGI(TAG, "%lu entries, next slot %lu, %.0f g in %lu meals",
             (unsigned long)s_count, (unsigned long)s_next, (s_stats.sum_l10 + s_stats.sum_r10) / 10.0, (unsigned long)s_stats.meals);
    return true;
}

bool catlog_append(const catlog_entry_t *e)
{
    if (!s_part) return false;
    rec_t r = {0};
    r.magic = MAGIC;
    r.unix_t = (uint32_t)e->unix_t;
    r.action = e->action;
    r.secs = e->secs;
    r.l_from = g10(e->l_from);
    r.l_to = g10(e->l_to);
    r.r_from = g10(e->r_from);
    r.r_to = g10(e->r_to);

    xSemaphoreTake(s_lock, portMAX_DELAY);
    r.seq = s_next_seq;
    r.sum = checksum(&r);
    uint32_t off = s_next * REC_SIZE;
    bool ok = true;
    if (off % SECTOR == 0) {
        // entering a sector: drop its old records from the count before erasing
        rec_t *old = s_secbuf;
        if (esp_partition_read(s_part, off, old, SECTOR) == ESP_OK)
            for (int i = 0; i < PER_SECTOR; i++)
                if (valid(&old[i]) && s_count) s_count--;
        ok = esp_partition_erase_range(s_part, off, SECTOR) == ESP_OK;
        if (ok && s_count) scan_stats();   // the dropped records leave the statistics too (~once per 128 events)
    }
    if (ok) ok = esp_partition_write(s_part, off, &r, sizeof r) == ESP_OK;
    if (ok) {
        s_next = (s_next + 1) % s_slots;
        s_next_seq++;
        s_count++;
        account(&r);
    }
    xSemaphoreGive(s_lock);
    if (!ok) ESP_LOGE(TAG, "write failed at 0x%lx", (unsigned long)off);
    return ok;
}

uint32_t catlog_count(void) { return s_count; }

int catlog_read(catlog_entry_t *out, int max, uint32_t skip)
{
    if (!s_part || !s_count) return 0;
    int n = 0;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    uint32_t avail = s_count > skip ? s_count - skip : 0;
    for (uint32_t k = 0; k < avail && n < max; k++) {
        uint32_t slot = (s_next + s_slots - 1 - skip - k) % s_slots;
        rec_t r;
        if (esp_partition_read(s_part, slot * REC_SIZE, &r, sizeof r) != ESP_OK || !valid(&r)) break;
        out[n].seq = r.seq;
        out[n].unix_t = r.unix_t;
        out[n].action = r.action;
        out[n].secs = r.secs;
        out[n].l_from = r.l_from / 10.0f;
        out[n].l_to = r.l_to / 10.0f;
        out[n].r_from = r.r_from / 10.0f;
        out[n].r_to = r.r_to / 10.0f;
        n++;
    }
    xSemaphoreGive(s_lock);
    return n;
}

void catlog_totals(float *eaten_g, uint32_t *meals, uint32_t *lid_cycles)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (eaten_g) *eaten_g = (float)(s_stats.sum_l10 + s_stats.sum_r10) / 10.0f;
    if (meals) *meals = s_stats.meals;
    if (lid_cycles) *lid_cycles = s_stats.lid_cycles;
    xSemaphoreGive(s_lock);
}

bool catlog_last_meal(catlog_entry_t *out)
{
    if (!s_lock) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool have = s_last_meal.magic != 0;
    if (have) {
        out->seq = s_last_meal.seq;
        out->unix_t = s_last_meal.unix_t;
        out->action = s_last_meal.action;
        out->secs = s_last_meal.secs;
        out->l_from = s_last_meal.l_from / 10.0f;
        out->l_to = s_last_meal.l_to / 10.0f;
        out->r_from = s_last_meal.r_from / 10.0f;
        out->r_to = s_last_meal.r_to / 10.0f;
    }
    xSemaphoreGive(s_lock);
    return have;
}

void catlog_stats(catstats_t *out)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_stats;
    xSemaphoreGive(s_lock);
}
