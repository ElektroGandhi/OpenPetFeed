// Litter box and weight days of the animals (health.h): visits from Home Assistant, weights by hand, and since 1.14.0
// which weights count - discarded or confirmed by hand, and the automatic check against the days before.
// Split off health.c in 1.14.0; the list itself (nvs2, mutex) stays there (health_int.h).
#include "health_int.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include "net.h"
#include "storage.h"
#include "store2.h"

#define CHECK_N 7       // the check compares a box weight with the median of up to 7 earlier weights
#define CHECK_DAYS 14   // from the 14 days before,
#define CHECK_MIN 3     // when there are at least 3,
#define CHECK_PCT 5     // and finds it implausible more than 5 % off
#define MARKS (HEALTH_SRC_OFF | HEALTH_SRC_OK)

static int8_t s_check = -1;   // automatic check: 1 on, 0 off, -1 not read yet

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

// A box weight for day d. On a discarded day (also a discarded weight by hand) a new value starts the day afresh;
// the same value again stays discarded. Otherwise a weight by hand wins, else the lowest of the day counts, and a
// changed value loses its confirmation.
static void box_weight(health_day_t *d, uint16_t g)
{
    const uint16_t old = d->weight_g;
    if (d->src & HEALTH_SRC_OFF) {
        if (g != old) { d->weight_g = g; d->src &= (uint8_t)~(MARKS | HEALTH_SRC_HAND); }
    } else if (!(d->src & HEALTH_SRC_HAND) && (!(d->src & HEALTH_SRC_BOX) || g < old)) {
        d->weight_g = g;
        if (g != old) d->src &= (uint8_t)~HEALTH_SRC_OK;
    }
    d->src |= HEALTH_SRC_BOX;
}

bool health_litter_visit(int pet, uint32_t t, uint16_t weight_g, uint16_t secs, uint8_t kind)
{
    if (!health_pet_ok(pet) || kind > 3) return false;
    const int day = value_day(t);
    if (day < 0) return false;
    int n;
    health_lock();
    health_days_load(pet, &n);
    health_day_t *d = health_day_rec(day);
    bool ok = d != NULL;
    if (ok) {
        d->visits = (uint8_t)sat_add(d->visits, 1, 255);
        if (kind & 1) d->urine = (uint8_t)sat_add(d->urine, 1, 255);
        if (kind & 2) d->feces = (uint8_t)sat_add(d->feces, 1, 255);
        d->secs = (uint16_t)sat_add(d->secs, secs, 65535);
        if (weight_g) box_weight(d, weight_g);
        ok = health_days_save(pet);
    }
    health_unlock();
    if (ok) card_append(pet, t, weight_g, secs, kind);   // after unlock: the card may be busy for a while
    return ok;
}

bool health_litter_weight(int pet, uint32_t t, uint16_t weight_g)
{
    if (!health_pet_ok(pet) || !weight_g) return false;
    const int day = value_day(t);
    if (day < 0) return false;
    int n;
    health_lock();
    health_days_load(pet, &n);
    health_day_t *d = health_day_rec(day);
    bool ok = d != NULL;
    if (ok) {
        box_weight(d, weight_g);
        ok = health_days_save(pet);
    }
    health_unlock();
    return ok;
}

bool health_weight_manual(int pet, uint32_t t, uint16_t weight_g)
{
    if (!health_pet_ok(pet) || !weight_g || weight_g > 65000) return false;
    const int day = value_day(t);
    if (day < 0) return false;
    int n;
    health_lock();
    health_days_load(pet, &n);
    health_day_t *d = health_day_rec(day);
    bool ok = d != NULL;
    if (ok) {
        d->weight_g = weight_g;   // the last weight entered that day counts
        d->src = (uint8_t)((d->src | HEALTH_SRC_HAND) & ~MARKS);
        ok = health_days_save(pet);
    }
    health_unlock();
    return ok;
}

// ---------------------------------------------------------------- which weights count
// Box weight d[i] implausible (list newest first): see HEALTH_SRC_SUS. Earlier implausible days stay in the median,
// so a real lasting change is accepted after a few days instead of being hidden for good.
static bool suspect(const health_day_t *d, int n, int i)
{
    const health_day_t *x = &d[i];
    if (!x->weight_g || (x->src & (HEALTH_SRC_HAND | HEALTH_SRC_OK))) return false;
    uint16_t v[CHECK_N];
    int k = 0;
    for (int j = i + 1; j < n && k < CHECK_N && x->day - d[j].day <= CHECK_DAYS; j++) {
        if (!d[j].weight_g || (d[j].src & HEALTH_SRC_OFF)) continue;
        int m = k++;
        while (m > 0 && v[m - 1] > d[j].weight_g) { v[m] = v[m - 1]; m--; }   // sorted on the way in
        v[m] = d[j].weight_g;
    }
    if (k < CHECK_MIN) return false;
    const uint32_t med = k & 1 ? v[k / 2] : ((uint32_t)v[k / 2 - 1] + v[k / 2]) / 2;
    const uint32_t off = x->weight_g > med ? x->weight_g - med : med - x->weight_g;
    return off * 100 > med * CHECK_PCT;
}

static health_day_t copy_of(const health_day_t *d, int n, int i)
{
    health_day_t c = d[i];
    c.src = (uint8_t)((c.src & 15) | (suspect(d, n, i) ? HEALTH_SRC_SUS : 0));
    return c;
}

bool health_day_counts(const health_day_t *d)
{
    return d->weight_g && !(d->src & HEALTH_SRC_OFF) && !((d->src & HEALTH_SRC_SUS) && health_weight_check());
}

int health_days_from(int pet, int skip, health_day_t *out, int max)
{
    if (!health_pet_ok(pet) || skip < 0 || max <= 0) return 0;
    int n;
    health_lock();
    const health_day_t *d = health_days_load(pet, &n);
    int c = n - skip;
    if (c < 0) c = 0;
    if (c > max) c = max;
    for (int i = 0; i < c; i++) out[i] = copy_of(d, n, skip + i);
    health_unlock();
    return c;
}

int health_days(int pet, health_day_t *out, int max) { return health_days_from(pet, 0, out, max); }

uint16_t health_last_weight(int pet, uint16_t *day)
{
    uint16_t w = 0, dd = 0;
    if (health_pet_ok(pet)) {
        int n;
        health_lock();
        const health_day_t *d = health_days_load(pet, &n);
        for (int i = 0; i < n && !w; i++) {
            const health_day_t c = copy_of(d, n, i);
            if (health_day_counts(&c)) { w = c.weight_g; dd = c.day; }
        }
        health_unlock();
    }
    if (day) *day = dd;
    return w;
}

uint16_t health_scale_weight(int pet, uint32_t t)
{
    health_day_t d;
    const int day = health_day_of(t);
    if (day < 0 || health_days(pet, &d, 1) != 1 || d.day != day || (d.src & HEALTH_SRC_HAND) || !(d.src & HEALTH_SRC_BOX) ||
        !health_day_counts(&d))
        return 0;
    return d.weight_g;
}

bool health_weight_mark(int pet, int day, uint8_t mark)
{
    if (!health_pet_ok(pet) || (mark && mark != HEALTH_SRC_OFF && mark != HEALTH_SRC_OK)) return false;
    int n, i = 0;
    health_lock();
    health_day_t *d = health_days_load(pet, &n);
    while (i < n && d[i].day > day) i++;
    bool ok = i < n && d[i].day == day && d[i].weight_g;
    if (ok) {
        d[i].src = (uint8_t)((d[i].src & ~MARKS) | mark);
        ok = health_days_save(pet);
    }
    health_unlock();
    return ok;
}

bool health_weight_check(void)
{
    if (s_check < 0) {
        uint8_t v = 1;   // not stored yet: on
        store2_get_u8("wchk", &v);
        s_check = v ? 1 : 0;
    }
    return s_check == 1;
}

bool health_set_weight_check(bool on)
{
    if (health_weight_check() == on) return true;
    if (!store2_set_u8("wchk", on ? 1 : 0)) return false;
    s_check = on ? 1 : 0;
    health_litter_touch();
    return true;
}
