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

#define MAGIC        CATLOG_MAGIC
#define REC_SIZE     CATLOG_REC_SIZE
#define SECTOR       4096
#define PER_SECTOR   (SECTOR / REC_SIZE)

typedef catlog_rec_t rec_t;
_Static_assert(sizeof(rec_t) == REC_SIZE, "record size");

static const esp_partition_t *s_part;
static SemaphoreHandle_t s_lock;
static uint32_t s_slots;        // total record slots
static uint32_t s_next;         // slot index to write next
static uint32_t s_next_seq;
static uint32_t s_count;
static catstats_t s_stats[CATLOG_DEVS];   // statistics per feeder (same formulas as the web app): flash log or SD archive
static int32_t s_zero10[CATLOG_DEVS][2];   // tara point per feeder, grams*10
static volatile bool s_rebuild;
static volatile bool s_dropped; // a sector with old records was recycled (statistics over flash shrink)
static rec_t s_last_meal[CATLOG_DEVS];   // newest meal of the own animal per feeder (magic 0 = none)
#define NAMED_MAX 8
static uint8_t s_named[NAMED_MAX][7];   // chips with a name (see catlog_set_named_chips)
static volatile int s_named_n;
static rec_t s_secbuf[PER_SECTOR];   // one sector (4 KB, RAM is tight): used at init and under s_lock

static uint8_t checksum(const rec_t *r)
{
    const uint8_t *b = (const uint8_t *)r;
    uint8_t x = 0x5A;
    for (int i = 0; i < REC_SIZE - 1; i++) x ^= b[i];
    return x;
}

static bool valid(const rec_t *r) { return r->magic == MAGIC && r->sum == checksum(r); }
bool catlog_rec_valid(const catlog_rec_t *r) { return valid(r); }

void catlog_rec_decode(const catlog_rec_t *r, catlog_entry_t *out)
{
    out->seq = r->seq;
    out->unix_t = r->unix_t;
    out->action = r->action;
    out->secs = r->secs;
    out->big_bowl = r->flags & CATLOG_F_BIG;
    out->refill = (r->flags >> CATLOG_F_REFILL_SHIFT) & 0x0f;
    out->l_from = r->l_from / 10.0f;
    out->l_to = r->l_to / 10.0f;
    out->r_from = r->r_from / 10.0f;
    out->r_to = r->r_to / 10.0f;
    memcpy(out->chip, r->chip, sizeof out->chip);
    out->dev = (uint8_t)catlog_rec_dev(r);
}

int catlog_rec_dev(const catlog_rec_t *r) { return r->dev && r->dev <= CATLOG_DEVS ? r->dev - 1 : 0; }

static int16_t g10(float g)
{
    float v = g * 10.0f;
    if (v > 32767) v = 32767;
    if (v < -32768) v = -32768;
    return (int16_t)(v < 0 ? v - 0.5f : v + 0.5f);
}

bool catlog_chip_own(const uint8_t chip[7])
{
    static const uint8_t none[7];
    int n = s_named_n;
    if (!n || !memcmp(chip, none, 7)) return true;   // no names yet, or a record without chip
    for (int i = 0; i < n; i++)
        if (!memcmp(chip, s_named[i], 7)) return true;
    return false;
}

void catlog_stats_reset_all(catstats_t st[CATLOG_DEVS])
{
    for (int d = 0; d < CATLOG_DEVS; d++) catstats_reset(&st[d]);
}

void catlog_stats_account(catstats_t st[CATLOG_DEVS], const catlog_rec_t *r)
{
    const int dev = catlog_rec_dev(r);
    const int32_t zl = s_zero10[dev][0], zr = s_zero10[dev][1];
    catstats_add(&st[dev], r->unix_t, r->action, r->secs, r->flags & CATLOG_F_BIG, catlog_chip_own(r->chip),
                 r->l_from - zl, r->l_to - zl, r->r_from - zr, r->r_to - zr);
}

// A meal of the own cat, same rule as the statistics (with the current tara) - for "last meal" (MQTT, display)
static bool own_meal(const rec_t *r)
{
    if (!catlog_chip_own(r->chip)) return false;
    const int dev = catlog_rec_dev(r);
    const int32_t zl = s_zero10[dev][0], zr = s_zero10[dev][1];
    return catstats_is_meal(r->action, catstats_eaten10(r->flags & CATLOG_F_BIG, r->l_from - zl, r->l_to - zl,
                                                         r->r_from - zr, r->r_to - zr));
}

static void note_meal(const rec_t *r)
{
    rec_t *m = &s_last_meal[catlog_rec_dev(r)];
    if (own_meal(r) && (!m->magic || r->seq > m->seq)) *m = *r;
}

static bool same_event(const rec_t *a, const rec_t *b)
{
    uint32_t dt = a->unix_t > b->unix_t ? a->unix_t - b->unix_t : b->unix_t - a->unix_t;
    return a->dev == b->dev && a->action == b->action && a->secs == b->secs && a->l_from == b->l_from && a->l_to == b->l_to &&
           a->r_from == b->r_from && a->r_to == b->r_to && dt < 120 && a->unix_t && !memcmp(a->chip, b->chip, 7);   // t 0: no NTP
}

// Older firmware stored a feed message twice when the feeder repeated it (lost ack).
// Such a repeat directly follows the original (seq +1..3) with identical values: drop it by
// clearing its magic (flash bits can go 1 -> 0 without an erase), so totals and stats are right.
static void drop_repeats(void)
{
    rec_t *buf = s_secbuf;   // init only
    rec_t last;
    bool have_last = false;
    uint32_t dropped = 0;
    for (uint32_t sec = 0; sec < s_part->size / SECTOR; sec++) {
        if (esp_partition_read(s_part, sec * SECTOR, buf, SECTOR) != ESP_OK) continue;
        for (int i = 0; i < PER_SECTOR; i++) {
            if (!valid(&buf[i])) continue;
            if (have_last && buf[i].seq > last.seq && buf[i].seq - last.seq <= 3 && same_event(&buf[i], &last)) {
                const uint16_t zero = 0;
                if (esp_partition_write(s_part, (sec * PER_SECTOR + i) * REC_SIZE, &zero, sizeof zero) == ESP_OK) dropped++;
                continue;
            }
            last = buf[i];
            have_last = true;
        }
    }
    if (dropped) ESP_LOGI(TAG, "removed %lu repeated entries", (unsigned long)dropped);
}

// Visit all valid flash records oldest first: the sector after the write position holds the
// oldest records, the write sector itself the newest (its slots from s_next on are erased).
// Caller holds s_lock (or runs at init).
static void scan_chrono(void (*fn)(const rec_t *r, void *ctx), void *ctx)
{
    rec_t *buf = s_secbuf;
    const uint32_t nsec = s_part->size / SECTOR, sec0 = s_next / PER_SECTOR;
    for (uint32_t k = 1; k <= nsec; k++) {
        uint32_t sec = (sec0 + k) % nsec;
        if (esp_partition_read(s_part, sec * SECTOR, buf, SECTOR) != ESP_OK) continue;
        for (int i = 0; i < PER_SECTOR; i++)
            if (valid(&buf[i])) fn(&buf[i], ctx);
    }
}

static void stats_cb(const rec_t *r, void *ctx) { catlog_stats_account((catstats_t *)ctx, r); }   // ctx: CATLOG_DEVS stats

bool catlog_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    s_part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x40, "catlog");
    if (!s_part) {
        ESP_LOGE(TAG, "partition 'catlog' missing (flash the new partition table)");
        return false;
    }
    s_slots = s_part->size / REC_SIZE;
    drop_repeats();

    // find the newest record, count the valid ones, remember the newest meal
    rec_t *buf = s_secbuf;
    uint32_t best_seq = 0, best_slot = 0;
    bool any = false;
    for (uint32_t sec = 0; sec < s_part->size / SECTOR; sec++) {
        if (esp_partition_read(s_part, sec * SECTOR, buf, SECTOR) != ESP_OK) continue;
        for (int i = 0; i < PER_SECTOR; i++) {
            if (!valid(&buf[i])) continue;
            s_count++;
            note_meal(&buf[i]);
            if (!any || buf[i].seq > best_seq) {
                best_seq = buf[i].seq;
                best_slot = sec * PER_SECTOR + i;
                any = true;
            }
        }
    }
    s_next = any ? (best_slot + 1) % s_slots : 0;
    s_next_seq = any ? best_seq + 1 : 1;
    catlog_stats_reset_all(s_stats);
    scan_chrono(stats_cb, s_stats);
    ESP_LOGI(TAG, "%lu entries, next slot %lu, feeder 1: %.0f g in %lu meals",
             (unsigned long)s_count, (unsigned long)s_next, (s_stats[0].sum_l10 + s_stats[0].sum_r10) / 10.0, (unsigned long)s_stats[0].meals);
    return true;
}

bool catlog_append(const catlog_entry_t *e)
{
    if (!s_part) return false;
    rec_t r = {0};
    r.magic = MAGIC;
    r.unix_t = (uint32_t)e->unix_t;
    r.action = e->action;
    r.flags = (uint8_t)((e->big_bowl ? CATLOG_F_BIG : 0) | ((e->refill & 0x0f) << CATLOG_F_REFILL_SHIFT));
    r.secs = e->secs;
    r.l_from = g10(e->l_from);
    r.l_to = g10(e->l_to);
    r.r_from = g10(e->r_from);
    r.r_to = g10(e->r_to);
    memcpy(r.chip, e->chip, sizeof r.chip);
    r.dev = e->dev < CATLOG_DEVS ? e->dev + 1 : 1;

    xSemaphoreTake(s_lock, portMAX_DELAY);
    r.seq = s_next_seq;
    r.sum = checksum(&r);
    uint32_t off = s_next * REC_SIZE;
    bool ok = true;
    if (off % SECTOR == 0) {
        // entering a sector: drop its old records from the count before erasing
        rec_t *old = s_secbuf;
        uint32_t gone = 0;
        if (esp_partition_read(s_part, off, old, SECTOR) == ESP_OK)
            for (int i = 0; i < PER_SECTOR; i++)
                if (valid(&old[i])) gone++;
        ok = esp_partition_erase_range(s_part, off, SECTOR) == ESP_OK;
        if (ok && gone) {
            s_count = s_count > gone ? s_count - gone : 0;
            s_dropped = true;   // statistics over flash lose these records: the storage task rebuilds them
        }
    }
    if (ok) ok = esp_partition_write(s_part, off, &r, sizeof r) == ESP_OK;
    if (ok) {
        s_next = (s_next + 1) % s_slots;
        s_next_seq++;
        s_count++;
        catlog_stats_account(s_stats, &r);
        note_meal(&r);
    }
    xSemaphoreGive(s_lock);
    if (!ok) ESP_LOGE(TAG, "write failed at 0x%lx", (unsigned long)off);
    return ok;
}

uint32_t catlog_count(void) { return s_count; }
uint32_t catlog_newest_seq(void) { return s_next_seq ? s_next_seq - 1 : 0; }

// Walks backwards from the newest record. Holes (magic cleared by drop_repeats) are skipped,
// an erased slot (never written) ends the log. A cursor makes the paging done by /api/events
// (skip = previous skip + previous count) continue where the last call stopped.
int catlog_read(catlog_entry_t *out, int max, uint32_t skip)
{
    if (!s_part || !s_count) return 0;
    static uint32_t cur_skip = UINT32_MAX, cur_walked, cur_next = UINT32_MAX;
    int n = 0;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    uint32_t seen = 0, walked = 0;
    if (skip == cur_skip && s_next == cur_next) {   // continue the previous page
        seen = skip;
        walked = cur_walked;
    }
    while (walked < s_slots && n < max && seen < s_count) {
        uint32_t slot = (s_next + s_slots - 1 - walked) % s_slots;
        rec_t r;
        if (esp_partition_read(s_part, slot * REC_SIZE, &r, sizeof r) != ESP_OK) break;
        if (r.magic == 0xFFFF) break;                // erased: nothing older
        walked++;
        if (!valid(&r)) continue;                     // dropped repeat or damaged record
        if (seen++ < skip) continue;
        catlog_rec_decode(&r, &out[n]);
        n++;
        if (seen >= s_count) break;
    }
    cur_skip = skip + n;
    cur_walked = walked;
    cur_next = s_next;
    xSemaphoreGive(s_lock);
    return n;
}

// Every append takes one slot and one seq, so the slot of seq S is s_next - (s_next_seq - S).
// Records that are gone (dropped repeat, overwritten) are skipped.
int catlog_read_raw_from(uint32_t from, catlog_rec_t *out, int max)
{
    if (!s_part) return 0;
    int n = 0;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    uint32_t oldest = s_next_seq > s_slots - PER_SECTOR ? s_next_seq - (s_slots - PER_SECTOR) : 1;
    if (from < oldest) from = oldest;
    for (uint32_t seq = from; seq < s_next_seq && n < max; seq++) {
        uint32_t slot = (s_next + s_slots - (s_next_seq - seq)) % s_slots;
        rec_t r;
        if (esp_partition_read(s_part, slot * REC_SIZE, &r, sizeof r) != ESP_OK) continue;
        if (valid(&r) && r.seq == seq) out[n++] = r;
    }
    xSemaphoreGive(s_lock);
    return n;
}

void catlog_set_zero(int dev, float zl, float zr)
{
    if (dev < 0 || dev >= CATLOG_DEVS) return;
    int32_t l = g10(zl), r = g10(zr);
    if (l == s_zero10[dev][0] && r == s_zero10[dev][1]) return;
    s_zero10[dev][0] = l;
    s_zero10[dev][1] = r;
    s_rebuild = true;
}

void catlog_eaten10(const catlog_entry_t *e, int32_t *l10, int32_t *r10)
{
    const int dev = e->dev < CATLOG_DEVS ? e->dev : 0;
    int32_t zl = s_zero10[dev][0], zr = s_zero10[dev][1];
    int32_t lf = g10(e->l_from) - zl, lt = g10(e->l_to) - zl, rf = g10(e->r_from) - zr, rt = g10(e->r_to) - zr;
    int32_t all = catstats_eaten10(e->big_bowl, lf, lt, rf, rt);
    *l10 = e->big_bowl ? all : catstats_eaten10(false, lf, lt, 0, 0);
    *r10 = e->big_bowl ? 0 : catstats_eaten10(false, 0, 0, rf, rt);
}

bool catlog_take_rebuild_request(void)
{
    bool r = s_rebuild;
    s_rebuild = false;
    return r;
}

void catlog_set_named_chips(const uint8_t (*chips)[7], int n)
{
    if (n > NAMED_MAX) n = NAMED_MAX;
    if (n == s_named_n && (!n || !memcmp(s_named, chips, (size_t)n * 7))) return;
    if (!s_lock) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (n) memcpy(s_named, chips, (size_t)n * 7);
    s_named_n = n;
    memset(s_last_meal, 0, sizeof s_last_meal);
    const uint32_t next = s_next;
    xSemaphoreGive(s_lock);
    // the newest own meal per feeder may be another one now: walk back through flash. Without the lock, so
    // a long walk does not hold up the radio task; a record appended meanwhile is noted by catlog_append.
    rec_t found[CATLOG_DEVS] = {0};
    int missing = CATLOG_DEVS;
    for (uint32_t k = 1; s_part && k <= s_slots && missing; k++) {
        rec_t r;
        if (esp_partition_read(s_part, ((next + s_slots - k) % s_slots) * REC_SIZE, &r, sizeof r) != ESP_OK) break;
        if (r.magic == 0xFFFF) break;   // erased: nothing older
        const int dev = catlog_rec_dev(&r);
        if (!found[dev].magic && valid(&r) && own_meal(&r)) { found[dev] = r; missing--; }
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (int d = 0; d < CATLOG_DEVS; d++)
        if (found[d].magic && (!s_last_meal[d].magic || found[d].seq > s_last_meal[d].seq)) s_last_meal[d] = found[d];
    xSemaphoreGive(s_lock);
    s_rebuild = true;   // statistics: the storage task rebuilds them
}

bool catlog_take_drop_notice(void)
{
    bool r = s_dropped;
    s_dropped = false;
    return r;
}

typedef struct { catstats_t *st; uint32_t upto; } scan_ctx_t;
static void scan_cb(const rec_t *r, void *ctx)
{
    scan_ctx_t *c = ctx;
    catlog_stats_account(c->st, r);
    if (r->seq > c->upto) c->upto = r->seq;
}

void catlog_scan_stats(catstats_t out[CATLOG_DEVS], uint32_t *upto)
{
    catlog_stats_reset_all(out);
    scan_ctx_t c = {.st = out, .upto = 0};
    if (s_part) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        scan_chrono(scan_cb, &c);
        xSemaphoreGive(s_lock);
    }
    if (upto) *upto = c.upto;
}

void catlog_adopt_stats(const catstats_t st[CATLOG_DEVS], uint32_t upto)
{
    static catlog_rec_t newer[16];
    static catstats_t s[CATLOG_DEVS];   // RAM is tight: not on the stack
    memcpy(s, st, sizeof s);
    for (;;) {   // records appended while the caller was scanning
        int n = catlog_read_raw_from(upto + 1, newer, 16);
        for (int i = 0; i < n; i++) { catlog_stats_account(s, &newer[i]); upto = newer[i].seq; }
        xSemaphoreTake(s_lock, portMAX_DELAY);
        if (upto + 1 >= s_next_seq) {
            memcpy(s_stats, s, sizeof s_stats);
            xSemaphoreGive(s_lock);
            return;
        }
        xSemaphoreGive(s_lock);
        if (n == 0) upto = s_next_seq - 1;   // gap that cannot be filled any more
    }
}

static int clamp_dev(int dev) { return dev >= 0 && dev < CATLOG_DEVS ? dev : 0; }

void catlog_totals(int dev, float *eaten_g, uint32_t *meals, uint32_t *lid_cycles)
{
    dev = clamp_dev(dev);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (eaten_g) *eaten_g = (float)(s_stats[dev].sum_l10 + s_stats[dev].sum_r10) / 10.0f;
    if (meals) *meals = s_stats[dev].meals;
    if (lid_cycles) *lid_cycles = s_stats[dev].lid_cycles;
    xSemaphoreGive(s_lock);
}

bool catlog_last_meal(int dev, catlog_entry_t *out)
{
    if (!s_lock) return false;
    dev = clamp_dev(dev);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool have = s_last_meal[dev].magic != 0;
    if (have) catlog_rec_decode(&s_last_meal[dev], out);
    xSemaphoreGive(s_lock);
    return have;
}

void catlog_stats(int dev, catstats_t *out)
{
    dev = clamp_dev(dev);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_stats[dev];
    xSemaphoreGive(s_lock);
}
