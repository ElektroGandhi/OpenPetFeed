#include "memwatch.h"
#include "pets.h"

#include <stdlib.h>
#include <stddef.h>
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
#include "store2.h"

static pet_t s_p[PETS_MAX];
static pet_ext_t s_x[PETS_MAX];       // profile details (nvs2 "px<N>", since 1.8.0), read on first use
static bool s_x_loaded[PETS_MAX];
static feeder_food_t s_f[PETS_FEEDERS];   // 4 x 1280 B; the sorts have no copy in RAM (read on every call)
static SemaphoreHandle_t s_lock, s_sum_lock;
static uint32_t s_ver;

typedef struct {                   // NVS "p<N>" of firmware 1.4.x: animal N and food of feeder N together
    uint8_t species, factor_pct;
    uint16_t weight_g, goal_kcal;
    struct { uint32_t since; uint16_t kcal10; char name[40]; } food[2][6];
} pet_v14_t;

// Layouts of firmware 1.6.0 in NVS "pets". 1.7.0 still writes them on every change, so a rollback to 1.6.0 finds the
// current sorts and food: keep them byte for byte.
typedef struct { uint32_t since; uint16_t kcal10; char name[PETS_FOOD_NAME]; } food_v16_t;   // "f<N>": [2][10]
typedef struct { uint16_t kcal10; char name[PETS_FOOD_NAME]; } sort_v16_t;                  // "sorts": [16]
typedef food_v16_t feeder_v16_t[2][PETS_FOOD_HIST];
_Static_assert(sizeof(food_v16_t) == 48 && sizeof(sort_v16_t) == 42, "layout of firmware 1.6.0");
_Static_assert(sizeof(pet_food_t) == 64 && sizeof(pets_add_t) == 24 && sizeof(pets_sort_t) == 152, "layout in nvs2");

// The nvs2 blobs start with the checksum of the 1.6.0 key as written along with them. A different one at a start means
// 1.6.0 changed that key after a rollback: it is taken over again, and the entries that stayed keep their pack data.
#define BLOB_VER 1
typedef struct { uint32_t crc_old; uint8_t ver, n, res[2]; } hdr2_t;
typedef struct { hdr2_t h; feeder_food_t f; } food2_t;              // nvs2 "fd<N>"
typedef struct { hdr2_t h; pets_sort_t s[PETS_SORTS]; } sorts2_t;   // nvs2 "sorts2": header and h.n sorts
typedef struct { sorts2_t b; sort_v16_t old[PETS_SORTS]; } sorts_ws_t;   // work area of a call (heap, 3.1 KB)

static void defaults(pet_t *p)
{
    memset(p, 0, sizeof *p);
    p->species = PET_CAT;
    p->factor_pct = 100;
}

static void key(char *k, char c, int i) { k[0] = c; k[1] = (char)('0' + i); k[2] = 0; }
static void key_fd(char *k, int d) { k[0] = 'f'; k[1] = 'd'; k[2] = (char)('0' + d); k[3] = 0; }

static bool nvs_put(const char *k, const void *v, size_t n)
{
    nvs_handle_t h;
    if (nvs_open("pets", NVS_READWRITE, &h) != ESP_OK) return false;
    bool ok = nvs_set_blob(h, k, v, n) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    s_ver++;
    return ok;
}

static uint32_t crc_of(const void *v, size_t n)   // FNV-1a: did an older firmware change its key since we wrote it?
{
    uint32_t h = 2166136261u;
    for (const uint8_t *b = v; n--; b++) h = (h ^ *b) * 16777619u;
    return h;
}

static void food_blank(pet_food_t *e)   // a new entry: constituents unknown, no parts
{
    memset(e, 0, sizeof *e);
    for (int i = 0; i < PETS_NUTR; i++) e->nutr[i] = PETS_NUTR_UNKNOWN;
}

static void sort_blank(pets_sort_t *s)
{
    memset(s, 0, sizeof *s);
    for (int i = 0; i < PETS_NUTR; i++) s->nutr[i] = PETS_NUTR_UNKNOWN;
}

static bool save_pet(int i) { char k[3]; key(k, 't', i); return nvs_put(k, &s_p[i], sizeof s_p[i]); }

// "f<N>" in the layout of 1.6.0 first, then "fd<N>" with its checksum: a reset in between leaves "f<N>" newer, and the
// next start takes it over (keeping the constituents of the entries that stayed). Without nvs2 only "f<N>" counts.
static bool save_food(int d)
{
    struct { feeder_v16_t old; food2_t nw; } *w = malloc(sizeof *w);   // 2.2 KB, not on the stack
    if (!w) return false;
    memset(w, 0, sizeof *w);
    for (int b = 0; b < 2; b++)
        for (int i = 0; i < PETS_FOOD_HIST; i++) {
            w->old[b][i].since = s_f[d].food[b][i].since;
            w->old[b][i].kcal10 = s_f[d].food[b][i].kcal10;
            memcpy(w->old[b][i].name, s_f[d].food[b][i].name, PETS_FOOD_NAME);
        }
    char k[4];
    key(k, 'f', d);
    bool ok = nvs_put(k, w->old, sizeof w->old);
    if (ok) {
        w->nw.h.crc_old = crc_of(w->old, sizeof w->old);
        w->nw.h.ver = BLOB_VER;
        w->nw.f = s_f[d];
        key_fd(k, d);
        ok = store2_set(k, &w->nw, sizeof w->nw) || !store2_ready();
    }
    free(w);
    return ok;
}

// Food of feeder d at the start: "fd<N>" (1.7.0); "f<N>" (1.6.0) when "fd<N>" is missing or 1.6.0 changed "f<N>" after a
// rollback; else empty. *have: something was stored. true = taken over from "f<N>" (to be stored again).
static bool food_load(nvs_handle_t h, bool open, int d, feeder_v16_t old, food2_t *nw, bool *have)
{
    char k[4];
    key(k, 'f', d);
    size_t n = sizeof(feeder_v16_t);
    const bool have_old = open && nvs_get_blob(h, k, old, &n) == ESP_OK && n == sizeof(feeder_v16_t);
    key_fd(k, d);
    n = sizeof *nw;
    const bool have_new = store2_get(k, nw, &n) && n == sizeof *nw && nw->h.ver == BLOB_VER;
    *have = have_old || have_new;
    memset(&s_f[d], 0, sizeof s_f[d]);
    if (have_new) {
        for (int b = 0; b < 2; b++)
            for (int i = 0; i < PETS_FOOD_HIST; i++) nw->f.food[b][i].name[PETS_FOOD_NAME - 1] = 0;
        if (!have_old || crc_of(old, sizeof(feeder_v16_t)) == nw->h.crc_old) { s_f[d] = nw->f; return false; }
    }
    if (!have_old) return false;
    for (int b = 0; b < 2; b++)
        for (int i = 0; i < PETS_FOOD_HIST && old[b][i].since; i++) {
            pet_food_t *e = &s_f[d].food[b][i];
            food_blank(e);
            e->since = old[b][i].since;
            e->kcal10 = old[b][i].kcal10;
            memcpy(e->name, old[b][i].name, PETS_FOOD_NAME);
            e->name[PETS_FOOD_NAME - 1] = 0;
            for (int j = 0; have_new && j < PETS_FOOD_HIST; j++) {   // the same entry under 1.7.0: keep its pack data
                const pet_food_t *x = &nw->f.food[b][j];
                if (x->since == e->since && x->kcal10 == e->kcal10 && !strcmp(x->name, e->name)) {
                    memcpy(e->nutr, x->nutr, sizeof e->nutr);
                    memcpy(e->parts, x->parts, sizeof e->parts);
                    break;
                }
            }
        }
    return true;
}

static bool text_ok(const char *t, size_t size)   // non-empty, NUL within size, no control characters
{
    if (!t || !t[0] || !memchr(t, 0, size)) return false;
    for (const unsigned char *c = (const unsigned char *)t; *c; c++)
        if (*c < 0x20 || *c == 0x7f) return false;
    return true;
}

static bool name_ok(const char *name) { return name && strlen(name) < PETS_FOOD_NAME && text_ok(name, PETS_FOOD_NAME); }

static const char *const UNITS[PETS_UNITS] = {"mg/kg", "IE/kg", "\xc2\xb5g/kg", "g/kg", "%"};   // micro sign U+00B5

const char *pets_unit_name(int u) { return u >= 0 && u < PETS_UNITS ? UNITS[u] : NULL; }

int pets_unit_parse(const char *s)
{
    if (!s) return -1;
    if (!strcmp(s, "\xce\xbcg/kg")) return PETS_U_UG_KG;   // Greek small mu U+03BC, as some keyboards type it
    for (int u = 0; u < PETS_UNITS; u++) if (!strcmp(s, UNITS[u])) return u;
    return -1;
}

bool pets_nutr_ok(const uint16_t nutr[PETS_NUTR])
{
    unsigned sum = 0;
    bool all = true;
    for (int i = 0; i < PETS_NUTR; i++) {
        if (nutr[i] == PETS_NUTR_UNKNOWN) { all = false; continue; }
        if (nutr[i] > 1000) return false;
        sum += nutr[i];
    }
    return !all || sum <= 1005;
}

bool pets_sort_ok(const pets_sort_t *s)
{
    if (!s || !text_ok(s->name, sizeof s->name) || !s->kcal10 || s->kcal10 > 9000 || !pets_nutr_ok(s->nutr)) return false;
    for (int i = 0; i < PETS_ADDS; i++) {
        const pets_add_t *a = &s->add[i];
        if (!a->n[0]) { if (a->v100 || a->u) return false; continue; }   // an amount without a name
        if (!text_ok(a->n, sizeof a->n) || a->u >= PETS_UNITS || a->v100 > PETS_ADD_MAX100) return false;
    }
    return true;
}

static int sort_at_id(const sorts2_t *b, int id)
{
    for (int i = 0; id > 0 && i < b->h.n; i++) if (b->s[i].id == id) return i;
    return -1;
}

static int sort_at_name(const sorts2_t *b, const char *name)
{
    for (int i = 0; name && i < b->h.n; i++) if (!strcmp(b->s[i].name, name)) return i;
    return -1;
}

// Next id: counts up (kept in the list header, h.res[0] = next id, 0 = not known yet) and wraps after 255, skipping ids
// in use. Not the smallest free id: food entries keep the ids of their mix parts, and a new sort must not inherit the
// additives of a deleted one.
static uint8_t free_id(sorts2_t *b)
{
    int start = b->h.res[0];
    if (!start) { start = 1; for (int i = 0; i < b->h.n; i++) if (b->s[i].id >= start) start = b->s[i].id % 255 + 1; }
    for (int k = 0; k < 255; k++) {
        const int id = (start - 1 + k) % 255 + 1;
        if (sort_at_id(b, id) < 0) { b->h.res[0] = (uint8_t)(id % 255 + 1); return (uint8_t)id; }
    }
    return 0;
}

// The 1.6.0 list (w->old, to its first empty name) becomes the list; a sort of the same name in prev[0..nprev-1] keeps its
// id and pack data, the others get the smallest free ids (first take-over: 1..n)
static void sorts_from_old(sorts_ws_t *w, pets_sort_t *prev, int nprev)
{
    int n = 0;
    for (int i = 0; i < PETS_SORTS && w->old[i].name[0]; i++) {
        w->old[i].name[PETS_FOOD_NAME - 1] = 0;
        pets_sort_t *s = &w->b.s[n++];
        int j = 0;
        while (j < nprev && strcmp(prev[j].name, w->old[i].name)) j++;
        if (j < nprev) { *s = prev[j]; prev[j].name[0] = 0; }   // each one only once
        else { sort_blank(s); strcpy(s->name, w->old[i].name); }
        s->kcal10 = w->old[i].kcal10;
    }
    w->b.h.n = (uint8_t)n;
    for (int i = 0; i < n; i++)
        if (!w->b.s[i].id) w->b.s[i].id = free_id(&w->b);
}

// Reads the list into w->b: "sorts2" (1.7.0); "sorts" (1.6.0) when "sorts2" is missing or 1.6.0 changed "sorts" after a
// rollback; without both from the bowl histories, newest first, without the guide values and mixes (first start of
// 1.6.0). true = taken over (to be stored again).
static bool sorts_load(sorts_ws_t *w)
{
    nvs_handle_t h;
    size_t n = sizeof w->old;
    bool have_old = false;
    if (nvs_open("pets", NVS_READONLY, &h) == ESP_OK) {
        have_old = nvs_get_blob(h, "sorts", w->old, &n) == ESP_OK && n == sizeof w->old;
        nvs_close(h);
    }
    n = sizeof w->b;
    const bool have_new = store2_get("sorts2", &w->b, &n) && n >= sizeof w->b.h && w->b.h.ver == BLOB_VER &&
                          w->b.h.n <= PETS_SORTS && n == sizeof w->b.h + w->b.h.n * sizeof(pets_sort_t);
    if (!have_new) memset(&w->b.h, 0, sizeof w->b.h);
    for (int i = 0; i < w->b.h.n; i++) {
        w->b.s[i].name[PETS_FOOD_NAME - 1] = 0;
        for (int a = 0; a < PETS_ADDS; a++) w->b.s[i].add[a].n[PETS_ADD_NAME - 1] = 0;
    }
    if (have_new && (!have_old || crc_of(w->old, sizeof w->old) == w->b.h.crc_old)) return false;
    if (have_old) {
        pets_sort_t *prev = NULL;
        const int nprev = w->b.h.n;
        if (nprev && !(prev = malloc(sizeof *prev * (size_t)nprev))) return false;   // no memory: as stored in nvs2
        if (prev) memcpy(prev, w->b.s, sizeof *prev * (size_t)nprev);
        sorts_from_old(w, prev, nprev);
        free(prev);
        return true;
    }
    w->b.h.n = 0;
    for (;;) {
        const pet_food_t *best = NULL;
        for (int d = 0; d < PETS_FEEDERS; d++)
            for (int b = 0; b < 2; b++)
                for (int i = 0; i < PETS_FOOD_HIST && s_f[d].food[b][i].since; i++) {
                    const pet_food_t *f = &s_f[d].food[b][i];
                    if (!f->kcal10 || !name_ok(f->name) || sort_at_name(&w->b, f->name) >= 0 ||
                        !strncmp(f->name, "Richtwert", 9) || !strncmp(f->name, "Mix", 3)) continue;
                    if (!best || f->since > best->since) best = f;
                }
        if (!best || w->b.h.n == PETS_SORTS) break;
        pets_sort_t *s = &w->b.s[w->b.h.n];
        sort_blank(s);
        s->id = (uint8_t)(w->b.h.n + 1);
        s->kcal10 = best->kcal10;
        memcpy(s->nutr, best->nutr, sizeof s->nutr);
        strcpy(s->name, best->name);
        w->b.h.n++;
    }
    return w->b.h.n > 0;
}

// "sorts" in the layout of 1.6.0 (name and energy, all 16 slots, unused: empty name) first, then "sorts2" with its
// checksum (the order as in save_food)
static bool sorts_store(sorts_ws_t *w)
{
    memset(w->old, 0, sizeof w->old);
    for (int i = 0; i < w->b.h.n; i++) {
        w->old[i].kcal10 = w->b.s[i].kcal10;
        memcpy(w->old[i].name, w->b.s[i].name, PETS_FOOD_NAME);
    }
    if (!nvs_put("sorts", w->old, sizeof w->old)) return false;
    w->b.h.crc_old = crc_of(w->old, sizeof w->old);
    w->b.h.ver = BLOB_VER;
    return store2_set("sorts2", &w->b, sizeof w->b.h + w->b.h.n * sizeof(pets_sort_t)) || !store2_ready();
}

static sorts_ws_t *sorts_open(void)   // under s_lock; NULL = no memory
{
    sorts_ws_t *w = malloc(sizeof *w);
    if (w) sorts_load(w);   // a take-over is stored with the next change (pets_init stores it at once)
    return w;
}

int pets_sorts_get(pets_sort_t out[PETS_SORTS])
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    sorts_ws_t *w = sorts_open();
    const int n = w ? w->b.h.n : -1;
    if (w) memcpy(out, w->b.s, sizeof *out * (size_t)n);
    free(w);
    xSemaphoreGive(s_lock);
    return n;
}

bool pets_sort_find(int id, const char *name, pets_sort_t *out)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    sorts_ws_t *w = sorts_open();
    const int i = !w ? -1 : id > 0 ? sort_at_id(&w->b, id) : sort_at_name(&w->b, name);
    if (i >= 0) *out = w->b.s[i];
    free(w);
    xSemaphoreGive(s_lock);
    return i >= 0;
}

bool pets_sort_put(const pets_sort_t *in, uint8_t *id_out)
{
    if (!pets_sort_ok(in)) return false;
    pets_sort_t s;   // a clean copy: no bytes behind the names, additives in use first
    sort_blank(&s);
    s.kcal10 = in->kcal10;
    memcpy(s.nutr, in->nutr, sizeof s.nutr);
    strcpy(s.name, in->name);
    for (int i = 0, k = 0; i < PETS_ADDS; i++)
        if (in->add[i].n[0]) {
            strcpy(s.add[k].n, in->add[i].n);
            s.add[k].v100 = in->add[i].v100;
            s.add[k++].u = in->add[i].u;
        }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    sorts_ws_t *w = sorts_open();
    bool ok = w != NULL;
    if (ok) {
        const int same = sort_at_name(&w->b, s.name);
        int i = in->id ? sort_at_id(&w->b, in->id) : same;
        ok = in->id ? i >= 0 && (same < 0 || same == i)   // unknown id, or the name of another sort
                    : i >= 0 || w->b.h.n < PETS_SORTS;   // full
        if (ok) {
            if (i < 0) { s.id = free_id(&w->b); i = w->b.h.n++; }
            else s.id = w->b.s[i].id;
            w->b.s[i] = s;
            ok = sorts_store(w);
            if (ok && id_out) *id_out = s.id;
        }
    }
    free(w);
    xSemaphoreGive(s_lock);
    return ok;
}

bool pets_sort_save(const char *name, uint16_t kcal10)
{
    if (!name_ok(name) || !kcal10 || kcal10 > 9000) return false;
    pets_sort_t s;
    if (!pets_sort_find(0, name, &s)) { sort_blank(&s); strcpy(s.name, name); }
    s.id = 0;   // the sort of this name (if any) keeps its id and pack data
    s.kcal10 = kcal10;
    return pets_sort_put(&s, NULL);
}

static bool sort_delete(int id, const char *name)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    sorts_ws_t *w = sorts_open();
    const int i = !w ? -1 : id > 0 ? sort_at_id(&w->b, id) : sort_at_name(&w->b, name);
    bool ok = i >= 0;
    if (ok) {
        memmove(&w->b.s[i], &w->b.s[i + 1], sizeof *w->b.s * (size_t)(w->b.h.n - i - 1));
        w->b.h.n--;
        ok = sorts_store(w);
    }
    free(w);
    xSemaphoreGive(s_lock);
    return ok;
}

bool pets_sort_delete(const char *name) { return name && sort_delete(0, name); }
bool pets_sort_delete_id(int id) { return id > 0 && sort_delete(id, NULL); }

void pets_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    s_sum_lock = xSemaphoreCreateMutex();
    struct { pet_v14_t v14; feeder_v16_t old; food2_t nw; } *w = malloc(sizeof *w);   // 2.8 KB, only here
    nvs_handle_t h;
    bool open = w && nvs_open("pets", NVS_READONLY, &h) == ESP_OK;
    bool migrate[PETS_MAX] = {0};   // "p<N>" stays: 1.4.x still finds its data after a rollback of the update
    bool taken[PETS_MAX] = {0};     // "f<N>" taken over: store "fd<N>"
    for (int i = 0; i < PETS_MAX; i++) {
        char k[3];
        size_t n;
        defaults(&s_p[i]);
        memset(&s_f[i], 0, sizeof s_f[i]);
        if (!w) continue;   // no memory at the start: defaults, nothing is written over
        bool have_t = false, have_f = false;
        key(k, 't', i); n = sizeof s_p[i];
        have_t = open && nvs_get_blob(h, k, &s_p[i], &n) == ESP_OK && n == sizeof s_p[i];
        if (!have_t) defaults(&s_p[i]);
        taken[i] = food_load(h, open, i, w->old, &w->nw, &have_f);
        // take over "p<N>" of 1.4.x: the first time, and again when 1.4.x changed it after a rollback of the update
        // (its checksum differs from the one noted at the take-over, NVS "m<N>")
        key(k, 'p', i); n = sizeof w->v14;
        uint32_t noted = 0;
        char km[3];
        key(km, 'm', i);
        size_t nm = sizeof noted;
        if (open && nvs_get_blob(h, km, &noted, &nm) != ESP_OK) noted = 0;
        if (open && nvs_get_blob(h, k, &w->v14, &n) == ESP_OK && n == sizeof w->v14 &&
            ((!have_t && !have_f) || crc_of(&w->v14, sizeof w->v14) != noted)) {
            defaults(&s_p[i]);
            memset(&s_f[i], 0, sizeof s_f[i]);
            s_p[i].species = w->v14.species;
            s_p[i].factor_pct = w->v14.factor_pct;
            s_p[i].weight_g = w->v14.weight_g;
            s_p[i].goal_kcal = w->v14.goal_kcal;
            for (int b = 0; b < 2; b++)
                for (int f = 0; f < 6; f++) {
                    pet_food_t *e = &s_f[i].food[b][f];
                    if (w->v14.food[b][f].since) food_blank(e);
                    e->since = w->v14.food[b][f].since;
                    e->kcal10 = w->v14.food[b][f].kcal10;
                    memcpy(e->name, w->v14.food[b][f].name, PETS_FOOD_NAME);
                }
            migrate[i] = true;
        }
        for (int b = 0; b < 2; b++)
            for (int f = 0; f < PETS_FOOD_HIST; f++) s_f[i].food[b][f].name[PETS_FOOD_NAME - 1] = 0;
    }
    if (open) nvs_close(h);
    for (int i = 0; i < PETS_MAX; i++) {
        if (!migrate[i]) {
            if (taken[i]) save_food(i);
            continue;
        }
        if (save_pet(i) && save_food(i)) {
            char k[3];
            key(k, 'p', i);
            size_t n = sizeof w->v14;
            if (nvs_open("pets", NVS_READONLY, &h) == ESP_OK) {
                bool got = nvs_get_blob(h, k, &w->v14, &n) == ESP_OK;
                nvs_close(h);
                uint32_t c = crc_of(&w->v14, sizeof w->v14);
                key(k, 'm', i);
                if (got) nvs_put(k, &c, sizeof c);
            }
        }
    }
    free(w);
    // own sorts after the bowl histories: a first start of 1.6.0 takes its sorts from there
    sorts_ws_t *sw = malloc(sizeof *sw);
    if (sw && sorts_load(sw)) sorts_store(sw);
    free(sw);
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
    char k[4] = {'p', 'x', (char)('0' + pet), 0};
    store2_erase(k);
    memset(&s_x[pet], 0, sizeof s_x[pet]);
    s_x_loaded[pet] = true;
    xSemaphoreGive(s_lock);
}

void pets_food_get(int dev, feeder_food_t *out)
{
    if (!valid_dev(dev)) { memset(out, 0, sizeof *out); return; }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_f[dev];
    xSemaphoreGive(s_lock);
}

static bool parts_ok(const pets_part_t p[PETS_PARTS])   // used: id 1..255 and 1..100 %, together 100 %; unused: all 0
{
    int sum = 0;
    for (int i = 0; i < PETS_PARTS; i++) {
        if (!p[i].id) { if (p[i].pct) return false; continue; }
        if (p[i].pct < 1 || p[i].pct > 100) return false;
        sum += p[i].pct;
    }
    return sum == 0 || sum == 100;
}

bool pets_set_food(int dev, int bowl, uint32_t since, uint16_t kcal10, const char *name)
{
    return pets_set_food_ex(dev, bowl, since, kcal10, name, NULL, NULL);
}

bool pets_set_food_ex(int dev, int bowl, uint32_t since, uint16_t kcal10, const char *name,
                      const uint16_t nutr[PETS_NUTR], const pets_part_t parts[PETS_PARTS])
{
    if (!valid_dev(dev) || bowl < 0 || bowl > 1 || !name || strlen(name) >= PETS_FOOD_NAME || kcal10 > 9000) return false;
    for (const unsigned char *c = (const unsigned char *)name; *c; c++)
        if (*c < 0x20 || *c == 0x7f) return false;   // empty name allowed here (old entries)
    if ((nutr && !pets_nutr_ok(nutr)) || (parts && !parts_ok(parts))) return false;
    pet_food_t e;
    food_blank(&e);
    e.kcal10 = kcal10;
    strcpy(e.name, name);
    if (nutr) memcpy(e.nutr, nutr, sizeof e.nutr);
    for (int i = 0, k = 0; parts && i < PETS_PARTS; i++)
        if (parts[i].id) e.parts[k++] = parts[i];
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
    e.since = since;
    f[pos] = e;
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

void pets_ext_get(int pet, pet_ext_t *out)
{
    memset(out, 0, sizeof *out);
    if (!valid(pet)) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (!s_x_loaded[pet]) {
        char k[4] = {'p', 'x', (char)('0' + pet), 0};
        size_t n = sizeof s_x[pet];
        memset(&s_x[pet], 0, sizeof s_x[pet]);
        // 1.8.x stored the profile without `flags` (shorter): read it, the new fields stay 0
        if (!store2_get(k, &s_x[pet], &n) || (n != sizeof s_x[pet] && n != offsetof(pet_ext_t, flags))) memset(&s_x[pet], 0, sizeof s_x[pet]);
        s_x_loaded[pet] = true;
    }
    *out = s_x[pet];
    xSemaphoreGive(s_lock);
}

bool pets_ext_set(int pet, const pet_ext_t *in)
{
    if (!valid(pet) || in->sex > 2 || in->neutered > 2 || in->activity > 2 || in->outdoor > 1 || in->bcs > 9) return false;
    pet_ext_t x = *in;
    x.ext = 1;
    char k[4] = {'p', 'x', (char)('0' + pet), 0};
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const bool ok = store2_set(k, &x, sizeof x);
    if (ok) { s_x[pet] = x; s_x_loaded[pet] = true; s_ver++; }
    xSemaphoreGive(s_lock);
    return ok;
}

bool pets_weight_from_scale(int pet, uint16_t weight_g)
{
    if (!valid(pet) || weight_g < 500) return false;
    pet_ext_t x;
    pets_ext_get(pet, &x);
    if (x.flags & PET_X_WEIGHT_MANUAL) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    pet_t *p = &s_p[pet];
    const uint32_t w = p->weight_g;
    bool ok = !w || (weight_g * 10u >= w * 8u && weight_g * 10u <= w * 12u);   // a wrong reading must not jump the goal
    if (ok && weight_g != w) { p->weight_g = weight_g; ok = save_pet(pet); if (ok) s_ver++; }
    xSemaphoreGive(s_lock);
    return ok;
}

void pets_profile_of(int pet, kcal_profile_t *out)
{
    pet_t p;
    pet_ext_t x;
    pets_get(pet, &p);
    pets_ext_get(pet, &x);
    memset(out, 0, sizeof *out);
    out->species = p.species;
    out->neutered = x.ext ? x.neutered : 2;
    out->activity = x.ext ? x.activity : 1;
    out->outdoor = x.outdoor;
    out->bcs = x.bcs;
    out->rib_mm = x.rib_mm;
    out->leg_mm = x.leg_mm;
    out->age_m = -1;
    if (x.birth_ym) {
        const time_t now = time(NULL);
        struct tm tm;
        localtime_r(&now, &tm);
        const int ym = (tm.tm_year + 1900) * 12 + tm.tm_mon;
        if (ym >= x.birth_ym && ym - x.birth_ym < 600) out->age_m = (int16_t)(ym - x.birth_ym);
    }
}

uint32_t pets_goal(int pet)
{
    pet_t p;
    pets_get(pet, &p);
    if (p.goal_kcal) return p.goal_kcal;
    pet_ext_t x;
    pets_ext_get(pet, &x);
    if (!x.ext) return kcal_goal(p.weight_g, p.factor_pct);   // animal without details: the old factor
    kcal_profile_t k;
    pets_profile_of(pet, &k);
    return kcal_goal_auto(p.weight_g, &k);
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
        for (uint32_t skip = 0, old_run = 0; skip < 4096;) {   // old_run: 1 meal stamped before NTP must not end it
            int n = catlog_read(e, 16, skip);
            if (n <= 0) break;
            bool older = false;
            for (int i = 0; i < n; i++) {
                const uint32_t t = (uint32_t)e[i].unix_t;
                if (t >= from) old_run = 0; else if (++old_run >= 32) { older = true; break; } else continue;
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
                c.dev[d].bowl10[0] += l10; c.dev[d].bowl10[1] += r10;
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
