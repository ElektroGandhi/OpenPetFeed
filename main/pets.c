#include "memwatch.h"
#include "pets.h"

#include <string.h>
#include <time.h>
#include "catinfo.h"
#include "catlog.h"
#include "catstats.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "kcal.h"
#include "net.h"
#include "nvs.h"

static pet_t s_p[PETS_MAX];
static feeder_food_t s_f[PETS_FEEDERS];
static pets_sort_t s_sorts[PETS_SORTS];
static int s_nsorts;
static SemaphoreHandle_t s_lock, s_sum_lock;
static uint32_t s_ver;

typedef struct {                   // NVS "p<N>" of firmware 1.4.x: animal N and food of feeder N together
    uint8_t species, factor_pct;
    uint16_t weight_g, goal_kcal;
    struct { uint32_t since; uint16_t kcal10; char name[40]; } food[2][6];
} pet_v14_t;

static void defaults(pet_t *p)
{
    memset(p, 0, sizeof *p);
    p->species = PET_CAT;
    p->factor_pct = 100;
}

static void key(char *k, char c, int i) { k[0] = c; k[1] = (char)('0' + i); k[2] = 0; }

static bool nvs_put(const char *k, const void *v, size_t n)
{
    nvs_handle_t h;
    if (nvs_open("pets", NVS_READWRITE, &h) != ESP_OK) return false;
    bool ok = nvs_set_blob(h, k, v, n) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    s_ver++;
    return ok;
}

static uint32_t crc_of(const void *v, size_t n)   // FNV-1a: did 1.4.x change "p<N>" since it was taken over?
{
    uint32_t h = 2166136261u;
    for (const uint8_t *b = v; n--; b++) h = (h ^ *b) * 16777619u;
    return h;
}

static bool save_pet(int i) { char k[3]; key(k, 't', i); return nvs_put(k, &s_p[i], sizeof s_p[i]); }
static bool save_food(int d) { char k[3]; key(k, 'f', d); return nvs_put(k, &s_f[d], sizeof s_f[d]); }
static bool save_sorts(void)   // always all slots (unused: empty name), so an emptied list stays empty
{
    for (int i = s_nsorts; i < PETS_SORTS; i++) memset(&s_sorts[i], 0, sizeof s_sorts[i]);
    return nvs_put("sorts", s_sorts, sizeof s_sorts);
}

static bool name_ok(const char *name)
{
    if (!name || !name[0] || strlen(name) >= PETS_FOOD_NAME) return false;
    for (const unsigned char *c = (const unsigned char *)name; *c; c++)
        if (*c < 0x20 || *c == 0x7f) return false;
    return true;
}

static int sort_find(const char *name)
{
    for (int i = 0; i < s_nsorts; i++) if (!strcmp(s_sorts[i].name, name)) return i;
    return -1;
}

// 1.6.0: no list yet -> take the sorts already in the bowl histories, newest first (not the guide values and mixes,
// they are offered anyway or are made of sorts)
static void sorts_load(nvs_handle_t h, bool open)
{
    size_t n = sizeof s_sorts;
    if (open && nvs_get_blob(h, "sorts", s_sorts, &n) == ESP_OK && n == sizeof s_sorts) {
        s_nsorts = 0;
        while (s_nsorts < PETS_SORTS && s_sorts[s_nsorts].name[0]) s_sorts[s_nsorts++].name[PETS_FOOD_NAME - 1] = 0;
        return;
    }
    memset(s_sorts, 0, sizeof s_sorts);
    s_nsorts = 0;
    for (;;) {
        const pet_food_t *best = NULL;
        for (int d = 0; d < PETS_FEEDERS; d++)
            for (int b = 0; b < 2; b++)
                for (int i = 0; i < PETS_FOOD_HIST && s_f[d].food[b][i].since; i++) {
                    const pet_food_t *f = &s_f[d].food[b][i];
                    if (!f->kcal10 || !name_ok(f->name) || sort_find(f->name) >= 0 || !strncmp(f->name, "Richtwert", 9) ||
                        !strncmp(f->name, "Mix", 3)) continue;
                    if (!best || f->since > best->since) best = f;
                }
        if (!best || s_nsorts == PETS_SORTS) break;
        s_sorts[s_nsorts].kcal10 = best->kcal10;
        strcpy(s_sorts[s_nsorts].name, best->name);
        s_nsorts++;
    }
    if (s_nsorts) save_sorts();
}

int pets_sorts_get(pets_sort_t out[PETS_SORTS])
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int n = s_nsorts;
    memcpy(out, s_sorts, sizeof *s_sorts * (size_t)n);
    xSemaphoreGive(s_lock);
    return n;
}

bool pets_sort_save(const char *name, uint16_t kcal10)
{
    if (!name_ok(name) || !kcal10 || kcal10 > 9000) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int i = sort_find(name);
    bool ok = i >= 0 || s_nsorts < PETS_SORTS;
    if (ok) {
        if (i < 0) { i = s_nsorts++; memset(&s_sorts[i], 0, sizeof s_sorts[i]); strcpy(s_sorts[i].name, name); }
        s_sorts[i].kcal10 = kcal10;
        ok = save_sorts();
    }
    xSemaphoreGive(s_lock);
    return ok;
}

bool pets_sort_delete(const char *name)
{
    if (!name) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int i = sort_find(name);
    bool ok = i >= 0;
    if (ok) {
        memmove(&s_sorts[i], &s_sorts[i + 1], sizeof *s_sorts * (size_t)(s_nsorts - i - 1));
        s_nsorts--;
        ok = save_sorts();
    }
    xSemaphoreGive(s_lock);
    return ok;
}

void pets_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    s_sum_lock = xSemaphoreCreateMutex();
    nvs_handle_t h;
    bool open = nvs_open("pets", NVS_READONLY, &h) == ESP_OK;
    bool migrate[PETS_MAX] = {0};   // "p<N>" stays: 1.4.x still finds its data after a rollback of the update
    static pet_v14_t old;   // not on the stack
    for (int i = 0; i < PETS_MAX; i++) {
        char k[3];
        size_t n;
        defaults(&s_p[i]);
        memset(&s_f[i], 0, sizeof s_f[i]);
        bool have_t = false, have_f = false;
        key(k, 't', i); n = sizeof s_p[i];
        have_t = open && nvs_get_blob(h, k, &s_p[i], &n) == ESP_OK && n == sizeof s_p[i];
        if (!have_t) defaults(&s_p[i]);
        key(k, 'f', i); n = sizeof s_f[i];
        have_f = open && nvs_get_blob(h, k, &s_f[i], &n) == ESP_OK && n == sizeof s_f[i];
        if (!have_f) memset(&s_f[i], 0, sizeof s_f[i]);
        // take over "p<N>" of 1.4.x: the first time, and again when 1.4.x changed it after a rollback of the update
        // (its checksum differs from the one noted at the take-over, NVS "m<N>")
        key(k, 'p', i); n = sizeof old;
        uint32_t noted = 0;
        char km[3];
        key(km, 'm', i);
        size_t nm = sizeof noted;
        if (open && nvs_get_blob(h, km, &noted, &nm) != ESP_OK) noted = 0;
        if (open && nvs_get_blob(h, k, &old, &n) == ESP_OK && n == sizeof old &&
            ((!have_t && !have_f) || crc_of(&old, sizeof old) != noted)) {
            defaults(&s_p[i]);
            memset(&s_f[i], 0, sizeof s_f[i]);
            s_p[i].species = old.species;
            s_p[i].factor_pct = old.factor_pct;
            s_p[i].weight_g = old.weight_g;
            s_p[i].goal_kcal = old.goal_kcal;
            for (int b = 0; b < 2; b++)
                for (int f = 0; f < 6; f++) {
                    s_f[i].food[b][f].since = old.food[b][f].since;
                    s_f[i].food[b][f].kcal10 = old.food[b][f].kcal10;
                    memcpy(s_f[i].food[b][f].name, old.food[b][f].name, PETS_FOOD_NAME);
                }
            migrate[i] = true;
        }
        for (int b = 0; b < 2; b++)
            for (int f = 0; f < PETS_FOOD_HIST; f++) s_f[i].food[b][f].name[PETS_FOOD_NAME - 1] = 0;
    }
    sorts_load(h, open);   // after the bowl histories: a first start of 1.6.0 takes its sorts from there
    if (open) nvs_close(h);
    for (int i = 0; i < PETS_MAX; i++)
        if (migrate[i] && save_pet(i) && save_food(i)) {
            char k[3];
            key(k, 'p', i);
            size_t n = sizeof old;
            if (nvs_open("pets", NVS_READONLY, &h) == ESP_OK) {
                bool got = nvs_get_blob(h, k, &old, &n) == ESP_OK;
                nvs_close(h);
                uint32_t c = crc_of(&old, sizeof old);
                key(k, 'm', i);
                if (got) nvs_put(k, &c, sizeof c);
            }
        }
}

static bool valid(int pet) { return pet >= 0 && pet < PETS_MAX; }
static bool valid_dev(int d) { return d >= 0 && d < PETS_FEEDERS; }

void pets_get(int pet, pet_t *out)
{
    if (!valid(pet)) { defaults(out); return; }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_p[pet];
    xSemaphoreGive(s_lock);
}

bool pets_set_profile(int pet, uint8_t species, uint16_t weight_g, uint8_t factor_pct, uint16_t goal_kcal)
{
    if (!valid(pet) || species > PET_DOG || factor_pct < 40 || factor_pct > 250 || goal_kcal > 9000)
        return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    pet_t *p = &s_p[pet];
    p->species = species;
    p->weight_g = weight_g;
    p->factor_pct = factor_pct;
    p->goal_kcal = goal_kcal;
    bool ok = save_pet(pet);
    xSemaphoreGive(s_lock);
    return ok;
}

void pets_clear(int pet)
{
    if (!valid(pet)) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    defaults(&s_p[pet]);
    save_pet(pet);
    xSemaphoreGive(s_lock);
}

void pets_food_get(int dev, feeder_food_t *out)
{
    if (!valid_dev(dev)) { memset(out, 0, sizeof *out); return; }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_f[dev];
    xSemaphoreGive(s_lock);
}

bool pets_set_food(int dev, int bowl, uint32_t since, uint16_t kcal10, const char *name)
{
    if (!valid_dev(dev) || bowl < 0 || bowl > 1 || !name || strlen(name) >= PETS_FOOD_NAME || kcal10 > 9000) return false;
    for (const unsigned char *c = (const unsigned char *)name; *c; c++)
        if (*c < 0x20 || *c == 0x7f) return false;   // empty name allowed here (old entries)
    const bool now_food = !since;   // "from now on": always the newest entry, whatever the clock says
    if (now_food) {
        time_t now = time(NULL);
        since = now > 1735689600 && net_time_synced() ? (uint32_t)now : 1;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    pet_food_t *f = s_f[dev].food[bowl];
    int n = 0;
    while (n < PETS_FOOD_HIST && f[n].since) n++;
    // clock not set (no NTP yet) or behind the newest entry: right after the newest one
    if (now_food && n && since < f[n - 1].since + 600) since = f[n - 1].since + 600;
    int at = -1;
    for (int i = 0; i < n; i++)   // correction: an entry within 10 minutes is replaced
        if ((since > f[i].since ? since - f[i].since : f[i].since - since) < 600) { at = i; break; }
    if (at >= 0) {                // take it out, insert again below (the time may move)
        memmove(&f[at], &f[at + 1], sizeof *f * (size_t)(n - at - 1));
        n--;
        memset(&f[n], 0, sizeof f[n]);
    }
    if (n == PETS_FOOD_HIST) {    // full: drop the oldest
        memmove(f, f + 1, sizeof *f * (PETS_FOOD_HIST - 1));
        n = PETS_FOOD_HIST - 1;
        memset(&f[n], 0, sizeof f[n]);
    }
    int pos = n;
    while (pos > 0 && f[pos - 1].since > since) pos--;
    memmove(&f[pos + 1], &f[pos], sizeof *f * (size_t)(n - pos));
    memset(&f[pos], 0, sizeof f[pos]);
    f[pos].since = since;
    f[pos].kcal10 = kcal10;
    strcpy(f[pos].name, name);
    bool ok = save_food(dev);
    xSemaphoreGive(s_lock);
    return ok;
}

bool pets_food_delete(int dev, int bowl, uint32_t since)
{
    if (!valid_dev(dev) || bowl < 0 || bowl > 1) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    pet_food_t *f = s_f[dev].food[bowl];
    int n = 0, at = -1;
    while (n < PETS_FOOD_HIST && f[n].since) { if (f[n].since == since) at = n; n++; }
    bool ok = at >= 0;
    if (ok) {
        memmove(&f[at], &f[at + 1], sizeof *f * (size_t)(n - at - 1));
        memset(&f[n - 1], 0, sizeof f[n - 1]);
        ok = save_food(dev);
    }
    xSemaphoreGive(s_lock);
    return ok;
}

void pets_food_clear(int dev)
{
    if (!valid_dev(dev)) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memset(&s_f[dev], 0, sizeof s_f[dev]);
    save_food(dev);
    xSemaphoreGive(s_lock);
}

uint32_t pets_version(void) { return s_ver; }

uint16_t pets_kcal10_at(const feeder_food_t *ff, int bowl, uint32_t t)
{
    const pet_food_t *f = ff->food[bowl ? 1 : 0];
    uint16_t k = 0;
    for (int i = 0; i < PETS_FOOD_HIST && f[i].since; i++) {
        if (i == 0 || f[i].since <= t) k = f[i].kcal10;   // before the first entry: assume the first food
        else break;
    }
    return k;
}

uint16_t pets_food_kcal10(int dev, int bowl, uint32_t t)
{
    if (!valid_dev(dev)) return 0;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    uint16_t k = pets_kcal10_at(&s_f[dev], bowl, t);
    xSemaphoreGive(s_lock);
    return k;
}

uint32_t pets_goal(int pet)
{
    pet_t p;
    pets_get(pet, &p);
    return p.goal_kcal ? p.goal_kcal : kcal_goal(p.weight_g, p.factor_pct);
}

static uint8_t pets_mask(void)
{
    uint8_t m = 0;
    for (int i = 0; i < PETS_MAX; i++) if (catinfo_pet_exists(i)) m |= 1u << i;
    return m;
}

int pets_meal_pet(const catlog_entry_t *e)
{
    bool chip = false;
    for (int i = 0; i < 7; i++) chip |= e->chip[i] != 0;
    if (chip) {
        int p = catinfo_chip_pet(e->chip);
        if (p >= 0) return valid(p) && catinfo_pet_exists(p) ? p : -1;
        if (catinfo_chips_assigned()) return -1;   // a chip is known: an unknown one is a strange animal
        // no chip assigned yet (new animal): like a meal without a chip
    }
    const uint8_t m = pets_mask();
    if (m && !(m & (m - 1))) for (int i = 0; i < PETS_MAX; i++) if (m == 1u << i) return i;
    return -1;
}

static uint32_t day_start(void)
{
    time_t now = time(NULL);
    if (now < 1735689600 || !net_time_synced()) return 0;   // before NTP the clock is the build time: no "today"
    struct tm tm;
    localtime_r(&now, &tm);
    tm.tm_hour = tm.tm_min = tm.tm_sec = 0;
    return (uint32_t)mktime(&tm);
}

#define WINDOW_S (14 * 86400)   // which animals eat at which feeder: the last 14 days

void pets_summary(pets_summary_t *out)
{
    static pets_summary_t c;
    static struct { uint32_t seq, ver, cver, chv, day; uint8_t mask; int64_t at; } k;
    static catlog_entry_t e[16];   // RAM is tight: not on the stack
    xSemaphoreTake(s_sum_lock, portMAX_DELAY);
    memwatch_begin(MW_STATS, NULL);
    const uint32_t seq = catlog_newest_seq(), ver = s_ver, cver = catinfo_version(), chv = catinfo_chips_version();
    const uint32_t day = day_start();
    const uint8_t mask = pets_mask();
    const int64_t now = esp_timer_get_time();
    if (!(k.at && k.seq == seq && k.ver == ver && k.cver == cver && k.chv == chv && k.day == day && k.mask == mask &&
          now - k.at < 60000000)) {
        memset(&c, 0, sizeof c);
        c.pets = mask;
        for (int i = 0; i < PETS_MAX; i++) { c.pet[i].known = true; c.pet[i].last_dev = -1; }
        for (int d = 0; d < PETS_FEEDERS; d++) c.dev[d].known = true;
        const uint32_t tnow = (uint32_t)time(NULL), from = tnow > WINDOW_S ? tnow - WINDOW_S : 0;
        for (uint32_t skip = 0; skip < 4096;) {
            int n = catlog_read(e, 16, skip);
            if (n <= 0) break;
            bool older = false;
            for (int i = 0; i < n; i++) {
                const uint32_t t = (uint32_t)e[i].unix_t;
                if (t < from) { older = true; break; }
                int32_t l10, r10;
                catlog_eaten10(&e[i], &l10, &r10);
                if (!catstats_is_meal(e[i].action, l10 + r10)) continue;
                const int p = pets_meal_pet(&e[i]), d = e[i].dev < PETS_FEEDERS ? e[i].dev : 0;
                if (p < 0) continue;
                c.dev[d].pets |= 1u << p;
                pets_day_t *pd = &c.pet[p];
                if (!pd->last_t) { pd->last_t = t; pd->last_dev = (int8_t)d; }   // newest first
                if (!day || t < day) continue;
                const uint16_t kl = pets_food_kcal10(d, 0, t), kr = pets_food_kcal10(d, 1, t);
                const bool known = !((l10 && !kl) || (r10 && !kr));
                const int32_t kc = kcal_meal10(l10, r10, kl, kr);
                pd->kcal10 += kc; pd->g10 += l10 + r10; pd->meals++; pd->known &= known;
                c.dev[d].kcal10 += kc; c.dev[d].g10 += l10 + r10; c.dev[d].meals++; c.dev[d].known &= known;
            }
            if (older) break;
            skip += n;
        }
        k.seq = seq; k.ver = ver; k.cver = cver; k.chv = chv; k.day = day; k.mask = mask; k.at = now;
    }
    *out = c;
    memwatch_end(MW_STATS);
    xSemaphoreGive(s_sum_lock);
}

void pets_learn_chip(const uint8_t chip[7])
{
    if (!catinfo_pet_exists(0)) {
        pets_clear(0);
        catinfo_set_name(0, "Milow");
    }
    catinfo_chip_assign(chip, 0);
}
