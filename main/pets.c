#include "pets.h"

#include <string.h>
#include <time.h>
#include "catlog.h"
#include "catstats.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "kcal.h"
#include "nvs.h"

static pet_t s_p[PETS_MAX];
static SemaphoreHandle_t s_lock;
static uint32_t s_ver;

static void defaults(pet_t *p)
{
    memset(p, 0, sizeof *p);
    p->species = PET_CAT;
    p->factor_pct = 100;
}

static bool save(int pet)
{
    char k[4] = {'p', (char)('0' + pet), 0};
    nvs_handle_t h;
    if (nvs_open("pets", NVS_READWRITE, &h) != ESP_OK) return false;
    bool ok = nvs_set_blob(h, k, &s_p[pet], sizeof s_p[pet]) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    s_ver++;
    return ok;
}

void pets_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    nvs_handle_t h;
    bool open = nvs_open("pets", NVS_READONLY, &h) == ESP_OK;
    for (int i = 0; i < PETS_MAX; i++) {
        defaults(&s_p[i]);
        char k[4] = {'p', (char)('0' + i), 0};
        size_t n = sizeof s_p[i];
        if (!open || nvs_get_blob(h, k, &s_p[i], &n) != ESP_OK || n != sizeof s_p[i]) defaults(&s_p[i]);
        for (int b = 0; b < 2; b++)
            for (int f = 0; f < PETS_FOOD_HIST; f++) s_p[i].food[b][f].name[PETS_FOOD_NAME - 1] = 0;
    }
    if (open) nvs_close(h);
}

static bool valid(int pet) { return pet >= 0 && pet < PETS_MAX; }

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
    bool ok = save(pet);
    xSemaphoreGive(s_lock);
    return ok;
}

bool pets_set_food(int pet, int bowl, uint32_t since, uint16_t kcal10, const char *name)
{
    if (!valid(pet) || bowl < 0 || bowl > 1 || !name || strlen(name) >= PETS_FOOD_NAME || kcal10 > 9000) return false;
    for (const unsigned char *c = (const unsigned char *)name; *c; c++)
        if (*c < 0x20 || *c == 0x7f) return false;
    if (!since) {
        time_t now = time(NULL);
        since = now > 1735689600 ? (uint32_t)now : 1;   // clock not set yet: valid from the beginning
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    pet_food_t *f = s_p[pet].food[bowl];
    int n = 0;
    while (n < PETS_FOOD_HIST && f[n].since) n++;
    if (n && since >= f[n - 1].since && since - f[n - 1].since < 600) n--;   // correction of the last entry
    else if (n && since < f[n - 1].since) n = 0;   // older than the newest entry: start the list again
    if (n == PETS_FOOD_HIST) {                     // full: drop the oldest
        memmove(f, f + 1, sizeof *f * (PETS_FOOD_HIST - 1));
        n = PETS_FOOD_HIST - 1;
    }
    memset(&f[n], 0, sizeof f[n]);
    f[n].since = since;
    f[n].kcal10 = kcal10;
    strcpy(f[n].name, name);
    for (int i = n + 1; i < PETS_FOOD_HIST; i++) memset(&f[i], 0, sizeof f[i]);
    bool ok = save(pet);
    xSemaphoreGive(s_lock);
    return ok;
}

void pets_clear(int pet)
{
    if (!valid(pet)) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    defaults(&s_p[pet]);
    save(pet);
    xSemaphoreGive(s_lock);
}

uint32_t pets_version(void) { return s_ver; }

uint16_t pets_kcal10_at(const pet_t *p, int bowl, uint32_t t)
{
    const pet_food_t *f = p->food[bowl ? 1 : 0];
    uint16_t k = 0;
    for (int i = 0; i < PETS_FOOD_HIST && f[i].since; i++) {
        if (i == 0 || f[i].since <= t) k = f[i].kcal10;   // before the first entry: assume the first food
        else break;
    }
    return k;
}

uint32_t pets_goal(int pet)
{
    pet_t p;
    pets_get(pet, &p);
    return p.goal_kcal ? p.goal_kcal : kcal_goal(p.weight_g, p.factor_pct);
}

static uint32_t day_start(void)
{
    time_t now = time(NULL);
    if (now < 1735689600) return 0;
    struct tm tm;
    localtime_r(&now, &tm);
    tm.tm_hour = tm.tm_min = tm.tm_sec = 0;
    return (uint32_t)mktime(&tm);
}

int32_t pets_kcal_today10(int pet, bool *known)
{
    static struct { uint32_t seq, ver, day; int64_t at; int32_t k10; bool known; } c[PETS_MAX];
    if (!valid(pet)) { if (known) *known = false; return 0; }
    const uint32_t seq = catlog_newest_seq(), ver = s_ver, day = day_start();
    const int64_t now = esp_timer_get_time();
    if (c[pet].at && c[pet].seq == seq && c[pet].ver == ver && c[pet].day == day && now - c[pet].at < 60000000) {
        if (known) *known = c[pet].known;
        return c[pet].k10;
    }
    pet_t p;
    pets_get(pet, &p);
    int32_t k10 = 0;
    bool all_known = true;
    static catlog_entry_t e[16];   // RAM is tight: not on the stack (only the UI task calls this)
    for (uint32_t skip = 0; day && skip < 4096;) {
        int n = catlog_read(e, 16, skip);
        if (n <= 0) break;
        bool older = false;
        for (int i = 0; i < n; i++) {
            if ((uint32_t)e[i].unix_t < day) { older = true; break; }
            if (e[i].dev != pet || !catlog_chip_own(e[i].chip)) continue;
            int32_t l10, r10;
            catlog_eaten10(&e[i], &l10, &r10);
            if (!catstats_is_meal(e[i].action, l10 + r10)) continue;
            uint16_t kl = pets_kcal10_at(&p, 0, (uint32_t)e[i].unix_t), kr = pets_kcal10_at(&p, 1, (uint32_t)e[i].unix_t);
            if ((l10 && !kl) || (r10 && !kr)) all_known = false;
            k10 += kcal_meal10(l10, r10, kl, kr);
        }
        if (older) break;
        skip += n;
    }
    c[pet].seq = seq; c[pet].ver = ver; c[pet].day = day; c[pet].at = now; c[pet].k10 = k10; c[pet].known = all_known;
    if (known) *known = all_known;
    return k10;
}
