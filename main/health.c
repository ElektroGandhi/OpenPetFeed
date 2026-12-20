// Health of the animals: extras, medication plans, litter days (health.h). All data in nvs2, read on demand into
// static buffers under one mutex (RAM is tight: no copies per animal kept, only the litter days of one animal).
#include "health.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "net.h"
#include "storage.h"
#include "store2.h"

#define PETS 4                          // = PETS_MAX (pets.h); kept here so the module stays free of pets.c
#define T2020 1577836800u               // 2020-01-01 00:00 UTC: earlier clocks are not set
#define DAY0 18262                      // 2020-01-01 in days since 1970-01-01
#define NO_TIME 0xFFFFu

_Static_assert(sizeof(health_extra_t) == 60, "nvs2 layout of hx<N>");
_Static_assert(sizeof(health_med_t) == 60, "nvs2 layout of hm<N>");
_Static_assert(sizeof(health_day_t) == 10, "nvs2 layout of hl<N>");

static SemaphoreHandle_t s_lock;
static uint32_t s_ver_ex = 1, s_ver_med = 1, s_ver_litter = 1;
static uint32_t s_given[PETS];          // newest dose noted per animal ("hg<N>")
static uint8_t s_has_meds;              // bit per animal: an active plan exists (saves the nvs2 read otherwise)
static union {                          // work buffer for lists (under s_lock)
    health_extra_t ex[HEALTH_EXTRAS];
    health_med_t med[HEALTH_MEDS];
} s_buf;
static health_day_t s_days[HEALTH_DAYS];   // litter days of animal s_days_pet, newest first (under s_lock)
static int s_days_n, s_days_pet = -1;

static void key(char *k, char c, int pet) { k[0] = 'h'; k[1] = c; k[2] = (char)('0' + pet); k[3] = 0; }
static bool pet_ok(int pet) { return pet >= 0 && pet < PETS; }
static void lock(void) { xSemaphoreTake(s_lock, portMAX_DELAY); }
static void unlock(void) { xSemaphoreGive(s_lock); }

// ---------------------------------------------------------------- local days
// Howard Hinnant's civil calendar algorithms (proleptic Gregorian), days since 1970-01-01
static int days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const int yoe = y - era * 400;
    const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static void civil_from_days(int z, int *y, int *m, int *d)
{
    z += 719468;
    const int era = (z >= 0 ? z : z - 146096) / 146097;
    const int doe = z - era * 146097;
    const int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int mp = (5 * doy + 2) / 153;
    *d = doy - (153 * mp + 2) / 5 + 1;
    *m = mp < 10 ? mp + 3 : mp - 9;
    *y = yoe + era * 400 + (*m <= 2);
}

int health_day_of(uint32_t t)
{
    if (t < T2020 - 14 * 3600) return -1;   // (local midnight of 2020-01-01 is up to 14 h before T2020)
    time_t tt = (time_t)t;
    struct tm tm;
    if (!localtime_r(&tt, &tm)) return -1;
    const int day = days_from_civil(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday) - DAY0;
    return day < 0 || day > 65534 ? -1 : day;
}

uint32_t health_day_time(int day, int minute)
{
    int y, m, d;
    civil_from_days(day + DAY0, &y, &m, &d);
    struct tm tm = {.tm_year = y - 1900, .tm_mon = m - 1, .tm_mday = d, .tm_hour = minute / 60, .tm_min = minute % 60,
                    .tm_isdst = -1};
    const time_t t = mktime(&tm);
    return t < 0 ? 0 : (uint32_t)t;
}

void health_day_str(int day, char out[11])
{
    int y, m, d;
    civil_from_days(day + DAY0, &y, &m, &d);
    snprintf(out, 11, "%04u-%02u-%02u", (unsigned)y % 10000u, (unsigned)m % 100u, (unsigned)d % 100u);
}

int health_day_parse(const char *s)
{
    int y, m, d;
    char extra;
    if (!s || strlen(s) != 10 || s[4] != '-' || s[7] != '-' || sscanf(s, "%4d-%2d-%2d%c", &y, &m, &d, &extra) != 3)
        return -1;
    for (int i = 0; i < 10; i++) if (i != 4 && i != 7 && (s[i] < '0' || s[i] > '9')) return -1;
    if (y < 2020 || m < 1 || m > 12 || d < 1) return -1;
    static const uint8_t len[12] = {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    if (d > len[m - 1] || (m == 2 && d == 29 && !leap)) return -1;
    const int day = days_from_civil(y, m, d) - DAY0;
    return day > 65534 ? -1 : day;
}

// ---------------------------------------------------------------- init
void health_init(void)
{
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    lock();
    s_days_pet = -1;
    s_has_meds = 0;
    char k[4];
    for (int p = 0; p < PETS; p++) {
        size_t n = sizeof s_given[p];
        key(k, 'g', p);
        if (!store2_get(k, &s_given[p], &n) || n != sizeof s_given[p]) s_given[p] = 0;
        n = sizeof s_buf.med;
        key(k, 'm', p);
        if (!store2_get(k, s_buf.med, &n)) n = 0;
        for (size_t i = 0; i < n / sizeof s_buf.med[0]; i++)
            if (s_buf.med[i].active && s_buf.med[i].name[0]) s_has_meds |= (uint8_t)(1u << p);
    }
    unlock();
}

// ---------------------------------------------------------------- text fields
static bool text_ok(const char *s, size_t field, bool need)   // NUL inside the field, no control characters
{
    const size_t n = strnlen(s, field);
    if (n == field || (need && !n)) return false;
    for (size_t i = 0; i < n; i++) if ((uint8_t)s[i] < 0x20 || s[i] == 0x7f) return false;
    return true;
}

static void text_copy(char *dst, const char *src, size_t field)   // zero-filled, so the stored blob is defined
{
    memset(dst, 0, field);
    memcpy(dst, src, strnlen(src, field - 1));
}

// Reads a list blob into out (count of whole entries; 0 when missing)
static int list_read(char c, int pet, void *out, size_t entry, int max)
{
    char k[4];
    key(k, c, pet);
    size_t n = entry * (size_t)max;
    if (!store2_get(k, out, &n)) return 0;
    return (int)(n / entry);
}

static bool list_write(char c, int pet, const void *in, size_t len)
{
    char k[4];
    key(k, c, pet);
    return len ? store2_set(k, in, len) : store2_erase(k);
}

// ---------------------------------------------------------------- extras
int health_extras_get(int pet, health_extra_t out[HEALTH_EXTRAS])
{
    if (!pet_ok(pet) || !s_lock) return 0;
    lock();
    int n = list_read('x', pet, s_buf.ex, sizeof s_buf.ex[0], HEALTH_EXTRAS);
    for (int i = 0; i < n; i++) {
        s_buf.ex[i].name[sizeof s_buf.ex[i].name - 1] = 0;
        s_buf.ex[i].note[sizeof s_buf.ex[i].note - 1] = 0;
        if (s_buf.ex[i].unit >= HU_N) s_buf.ex[i].unit = HU_G;
    }
    memcpy(out, s_buf.ex, sizeof s_buf.ex[0] * (size_t)n);
    memset(out + n, 0, sizeof s_buf.ex[0] * (size_t)(HEALTH_EXTRAS - n));
    unlock();
    return n;
}

bool health_extras_set(int pet, const health_extra_t *in, int n)
{
    if (!pet_ok(pet) || !s_lock || n < 0 || n > HEALTH_EXTRAS || (n && !in)) return false;
    for (int i = 0; i < n; i++)
        if (!text_ok(in[i].name, sizeof in[i].name, true) || !text_ok(in[i].note, sizeof in[i].note, false) ||
            in[i].unit >= HU_N)
            return false;
    lock();
    memset(&s_buf, 0, sizeof s_buf);
    for (int i = 0; i < n; i++) {
        text_copy(s_buf.ex[i].name, in[i].name, sizeof s_buf.ex[i].name);
        text_copy(s_buf.ex[i].note, in[i].note, sizeof s_buf.ex[i].note);
        s_buf.ex[i].amount10 = in[i].amount10;
        s_buf.ex[i].unit = in[i].unit;
    }
    const bool ok = list_write('x', pet, s_buf.ex, sizeof s_buf.ex[0] * (size_t)n);
    s_ver_ex++;
    unlock();
    return ok;
}

uint32_t health_extras_version(void) { return s_ver_ex; }

// ---------------------------------------------------------------- medication plans
int health_meds_get(int pet, health_med_t out[HEALTH_MEDS])
{
    if (!pet_ok(pet) || !s_lock) return 0;
    lock();
    int n = list_read('m', pet, s_buf.med, sizeof s_buf.med[0], HEALTH_MEDS);
    for (int i = 0; i < n; i++) {
        s_buf.med[i].name[sizeof s_buf.med[i].name - 1] = 0;
        s_buf.med[i].dose[sizeof s_buf.med[i].dose - 1] = 0;
    }
    memcpy(out, s_buf.med, sizeof s_buf.med[0] * (size_t)n);
    memset(out + n, 0, sizeof s_buf.med[0] * (size_t)(HEALTH_MEDS - n));
    unlock();
    return n;
}

static bool med_ok(const health_med_t *m)
{
    if (!text_ok(m->name, sizeof m->name, true) || !text_ok(m->dose, sizeof m->dose, false)) return false;
    if (!m->every_days || m->active > 1) return false;
    int used = 0;
    for (int i = 0; i < 4; i++) {
        if (m->times[i] == NO_TIME) continue;
        if (m->times[i] >= 1440) return false;
        used++;
    }
    const int sd = health_day_of(m->start);
    if (m->flags & ~HEALTH_MED_ON_DEMAND) return false;
    return (used || (m->flags & HEALTH_MED_ON_DEMAND)) && sd >= 0 && (!m->end || health_day_of(m->end) >= sd);   // on demand: times optional
}

bool health_meds_set(int pet, const health_med_t *in, int n)
{
    if (!pet_ok(pet) || !s_lock || n < 0 || n > HEALTH_MEDS || (n && !in)) return false;
    for (int i = 0; i < n; i++) if (!med_ok(&in[i])) return false;
    lock();
    memset(&s_buf, 0, sizeof s_buf);
    uint8_t has = 0;
    for (int i = 0; i < n; i++) {
        health_med_t *m = &s_buf.med[i];
        text_copy(m->name, in[i].name, sizeof m->name);
        text_copy(m->dose, in[i].dose, sizeof m->dose);
        m->every_days = in[i].every_days;
        m->active = in[i].active;
        m->start = in[i].start;
        m->end = in[i].end;
        m->flags = in[i].flags;
        // times sorted, each once, unused at the end
        for (int j = 0; j < 4; j++) m->times[j] = NO_TIME;
        for (int j = 0; j < 4; j++) {
            uint16_t v = in[i].times[j];
            if (v == NO_TIME) continue;
            int k = 0;
            while (k < 4 && m->times[k] < v) k++;
            if (k < 4 && m->times[k] == v) continue;
            memmove(&m->times[k + 1], &m->times[k], sizeof m->times[0] * (size_t)(3 - k));
            m->times[k] = v;
        }
        if (m->active) has = 1;
    }
    const bool ok = list_write('m', pet, s_buf.med, sizeof s_buf.med[0] * (size_t)n);
    if (ok && has) s_has_meds |= (uint8_t)(1u << pet);
    else if (ok) s_has_meds &= (uint8_t)~(1u << pet);
    s_ver_med++;
    unlock();
    return ok;
}

// Does plan m dose on local day d?
static bool med_on_day(const health_med_t *m, int sd, int ed, int d)
{
    return d >= sd && d <= ed && (d - sd) % m->every_days == 0;
}

uint32_t health_med_next_at(int pet, uint32_t now, bool *due)
{
    bool dummy;
    if (!due) due = &dummy;
    *due = false;
    if (!pet_ok(pet) || !s_lock || !(s_has_meds >> pet & 1)) return 0;
    const int today = health_day_of(now);
    if (today < 0) return 0;
    uint32_t next = 0, last = 0;   // next planned dose after now, latest planned dose at or before now
    lock();
    const int n = list_read('m', pet, s_buf.med, sizeof s_buf.med[0], HEALTH_MEDS);
    for (int i = 0; i < n; i++) {
        const health_med_t *m = &s_buf.med[i];
        if (!m->active || !m->name[0] || !m->every_days || (m->flags & HEALTH_MED_ON_DEMAND)) continue;   // on demand: never due
        const int sd = health_day_of(m->start);
        const int ed = m->end ? health_day_of(m->end) : 0x7fffffff;
        if (sd < 0 || ed < 0) continue;
        // latest dose at or before now: the window reaches back into yesterday at most
        for (int d = today - 1; d <= today; d++) {
            if (!med_on_day(m, sd, ed, d)) continue;
            for (int j = 0; j < 4 && m->times[j] != NO_TIME; j++) {
                const uint32_t t = health_day_time(d, m->times[j]);
                if (t < m->start) continue;   // a plan made today at 14:00 does not owe the 08:00 dose
                if (t <= now && now - t < HEALTH_MED_DUE_WINDOW && t > last) last = t;
            }
        }
        // next dose: first dosing day from today on, then the one after it
        int d = today > sd ? today : sd;
        const int r = (d - sd) % m->every_days;
        if (r) d += m->every_days - r;
        for (int k = 0; k < 2 && d <= ed; k++, d += m->every_days) {
            uint32_t best = 0;
            for (int j = 0; j < 4 && m->times[j] != NO_TIME; j++) {
                const uint32_t t = health_day_time(d, m->times[j]);
                if (t > now && t >= m->start && (!best || t < best)) best = t;
            }
            if (best) {
                if (!next || best < next) next = best;
                break;   // every time on a later dosing day is later
            }
        }
    }
    const uint32_t given = s_given[pet];
    unlock();
    *due = last && (uint64_t)given + HEALTH_MED_EARLY < last;
    return next;
}

uint32_t health_med_next(int pet, bool *due)   // nothing is due while the clock is not set (build time after a restart)
{
    if (!net_time_synced()) { *due = false; return 0; }
    return health_med_next_at(pet, (uint32_t)time(NULL), due);
}

void health_med_given(int pet, uint32_t t)
{
    if (!pet_ok(pet) || !s_lock) return;
    if (!t) t = (uint32_t)time(NULL);   // a dose "in the future" (wrong clock) would stay newest: nothing due ever again
    else if (net_time_synced() && t > (uint32_t)time(NULL) + 86400u) return;
    lock();
    if (t > s_given[pet]) {
        char k[4];
        key(k, 'g', pet);
        s_given[pet] = t;
        store2_set(k, &t, sizeof t);
        s_ver_med++;
    }
    unlock();
}

uint32_t health_med_given_last(int pet) { return pet_ok(pet) ? s_given[pet] : 0; }
uint32_t health_med_version(void) { return s_ver_med; }

// ---------------------------------------------------------------- litter days
static void days_load(int pet)   // under s_lock
{
    if (s_days_pet == pet) return;
    s_days_n = list_read('l', pet, s_days, sizeof s_days[0], HEALTH_DAYS);
    s_days_pet = pet;
}

// Record of local day `day` (inserted in order, newest first), NULL = older than all kept days while the list is full
static health_day_t *day_rec(int day)
{
    int i = 0;
    while (i < s_days_n && s_days[i].day > day) i++;
    if (i < s_days_n && s_days[i].day == day) return &s_days[i];
    if (i == HEALTH_DAYS) return NULL;
    const int keep = s_days_n < HEALTH_DAYS ? s_days_n : HEALTH_DAYS - 1;   // full: the oldest goes
    memmove(&s_days[i + 1], &s_days[i], sizeof s_days[0] * (size_t)(keep - i));
    s_days_n = keep + 1;
    memset(&s_days[i], 0, sizeof s_days[i]);
    s_days[i].day = (uint16_t)day;
    return &s_days[i];
}

static bool days_save(int pet)   // under s_lock
{
    const bool ok = list_write('l', pet, s_days, sizeof s_days[0] * (size_t)s_days_n);
    if (!ok) s_days_pet = -1;    // reload what nvs2 really holds
    s_ver_litter++;
    return ok;
}

static int sat_add(int a, int b, int max) { return a + b > max ? max : a + b; }

// Day of t for a new value; -1 = invalid (before 2020, or more than a day ahead of the clock once NTP has set it;
// before that the clock is the build time)
static int value_day(uint32_t t)
{
    if (net_time_synced() && t > (uint32_t)time(NULL) + 86400u) return -1;
    return health_day_of(t);
}

static void card_append(int pet, uint32_t t, uint16_t weight_g, uint16_t secs, uint8_t kind)
{
    static const char *const kinds[4] = {"null", "\"urine\"", "\"feces\"", "\"both\""};
    const char *root = storage_card_take(200);
    if (!root) return;
    char path[96], line[112];
    snprintf(path, sizeof path, "%s/klo.jsonl", root);
    const int n = snprintf(line, sizeof line, "{\"t\":%lu,\"pet\":%d,\"weight_g\":%u,\"secs\":%u,\"kind\":%s}\n",
                           (unsigned long)t, pet, (unsigned)weight_g, (unsigned)secs, kinds[kind & 3]);
    FILE *f = fopen(path, "a");
    if (f) {
        fwrite(line, 1, (size_t)n, f);
        fclose(f);
    }
    storage_card_release();
}

bool health_litter_visit(int pet, uint32_t t, uint16_t weight_g, uint16_t secs, uint8_t kind)
{
    if (!pet_ok(pet) || !s_lock || kind > 3) return false;
    const int day = value_day(t);
    if (day < 0) return false;
    lock();
    days_load(pet);
    health_day_t *d = day_rec(day);
    bool ok = d != NULL;
    if (ok) {
        d->visits = (uint8_t)sat_add(d->visits, 1, 255);
        if (kind & 1) d->urine = (uint8_t)sat_add(d->urine, 1, 255);
        if (kind & 2) d->feces = (uint8_t)sat_add(d->feces, 1, 255);
        d->secs = (uint16_t)sat_add(d->secs, secs, 65535);
        if (weight_g) {
            if (!(d->src & 2) && (!(d->src & 1) || weight_g < d->weight_g)) d->weight_g = weight_g;   // by hand wins
            d->src |= 1;
        }
        ok = days_save(pet);
    }
    unlock();
    if (ok) card_append(pet, t, weight_g, secs, kind);   // after unlock: the card may be busy for a while
    return ok;
}

bool health_litter_weight(int pet, uint32_t t, uint16_t weight_g)
{
    if (!pet_ok(pet) || !s_lock || !weight_g) return false;
    const int day = value_day(t);
    if (day < 0) return false;
    lock();
    days_load(pet);
    health_day_t *d = day_rec(day);
    bool ok = d != NULL;
    if (ok) {
        if (!(d->src & 2) && (!(d->src & 1) || weight_g < d->weight_g)) d->weight_g = weight_g;   // by hand wins
        d->src |= 1;
        ok = days_save(pet);
    }
    unlock();
    return ok;
}

bool health_weight_manual(int pet, uint32_t t, uint16_t weight_g)
{
    if (!pet_ok(pet) || !s_lock || !weight_g || weight_g > 65000) return false;
    const int day = value_day(t);
    if (day < 0) return false;
    lock();
    days_load(pet);
    health_day_t *d = day_rec(day);
    bool ok = d != NULL;
    if (ok) {
        d->weight_g = weight_g;   // the last weight entered that day counts
        d->src |= 2;
        ok = days_save(pet);
    }
    unlock();
    return ok;
}

int health_days_from(int pet, int skip, health_day_t *out, int max)
{
    if (!pet_ok(pet) || !s_lock || skip < 0 || max <= 0) return 0;
    lock();
    days_load(pet);
    int n = s_days_n - skip;
    if (n < 0) n = 0;
    if (n > max) n = max;
    memcpy(out, &s_days[skip < s_days_n ? skip : 0], sizeof s_days[0] * (size_t)n);
    unlock();
    return n;
}

int health_days(int pet, health_day_t *out, int max) { return health_days_from(pet, 0, out, max); }

uint16_t health_last_weight(int pet, uint16_t *day)
{
    uint16_t w = 0, dd = 0;
    if (pet_ok(pet) && s_lock) {
        lock();
        days_load(pet);
        for (int i = 0; i < s_days_n && !w; i++) if (s_days[i].weight_g) { w = s_days[i].weight_g; dd = s_days[i].day; }
        unlock();
    }
    if (day) *day = dd;
    return w;
}

uint16_t health_scale_weight(int pet, uint32_t t)
{
    health_day_t d;
    const int day = health_day_of(t);
    if (day < 0 || health_days(pet, &d, 1) != 1 || d.day != day || (d.src & 2) || !(d.src & 1)) return 0;
    return d.weight_g;
}

uint32_t health_litter_version(void) { return s_ver_litter; }

void health_clear(int pet)
{
    if (!pet_ok(pet) || !s_lock) return;
    lock();
    char k[4];
    static const char kinds[] = "xmgl";
    for (int i = 0; i < 4; i++) { key(k, kinds[i], pet); store2_erase(k); }
    s_given[pet] = 0;
    s_has_meds &= (uint8_t)~(1u << pet);
    if (s_days_pet == pet) s_days_pet = -1;
    s_ver_ex++;
    s_ver_med++;
    s_ver_litter++;
    unlock();
}
