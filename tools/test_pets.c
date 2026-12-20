#include <stddef.h>
// Host test of main/pets.c: update from firmware 1.4.x (animal N = feeder N in "p<N>"), food history per feeder
// (sorted, correction within 10 min, delete, full), meals counted for the animal of their chip at any feeder with
// the food of that feeder at that time, and the rules for meals without a chip. Since 1.7.0: own sorts with id and
// pack data and food entries with constituents and mix parts in nvs2 ("sorts2", "fd<N>"), taken over from the keys of
// 1.6.0 ("sorts", "f<N>"), which are still written for a rollback. Build and run: tools/test_pets.sh
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <time.h>
#include "../main/pets.c"
void memwatch_begin(mw_act_t a, const char *d) { (void)a; (void)d; }   // memory watch: tested in test_memwatch.c
void memwatch_end(mw_act_t a) { (void)a; }

host_blob_t g_blobs[HOST_BLOBS];
int g_nvs_writes;
// second NVS area (main/store2.h): the same store, keys with "~" in front; g_store2 = false: area not usable
static bool g_store2 = true;
static void key2(char *o, const char *k) { o[0] = '~'; strncpy(o + 1, k, 15); o[16] = 0; }
bool store2_ready(void) { return g_store2; }
bool store2_get(const char *k, void *buf, size_t *len) { char kk[17]; key2(kk, k); return g_store2 && nvs_get_blob(0, kk, buf, len) == 0; }
bool store2_set(const char *k, const void *buf, size_t len) { char kk[17]; key2(kk, k); return g_store2 && nvs_set_blob(0, kk, buf, len) == 0; }
bool store2_erase(const char *k) { char kk[17]; key2(kk, k); if (g_store2) nvs_erase_key(0, kk); return g_store2; }
bool store2_get_u8(const char *k, uint8_t *v) { size_t n = 1; return store2_get(k, v, &n) && n == 1; }
bool store2_set_u8(const char *k, uint8_t v) { return store2_set(k, &v, 1); }
int64_t g_now_us = 1000000;
static bool g_synced = true;
bool net_time_synced(void) { return g_synced; }
static int fails;
#define CHECK(c, msg) do { if (c) printf("OK   %s\n", msg); else { printf("FEHL %s\n", msg); fails++; } } while (0)

// animals and chips (catinfo): which animals exist, which chip belongs to whom
static uint8_t g_mask = 0x1;
static uint32_t g_cver, g_chver;
static const uint8_t CHIP_MILOW[7] = {1, 2, 3, 4, 5, 6, 7}, CHIP_AAYLA[7] = {8, 8, 8, 8, 8, 8, 8}, CHIP_FREMD[7] = {9, 9, 9, 9, 9, 9, 9};
bool catinfo_pet_exists(int p) { return p >= 0 && p < 4 && (g_mask >> p & 1); }
static int g_assigned = 2;
int catinfo_chip_pet(const uint8_t c[7]) { return !g_assigned ? -1 : !memcmp(c, CHIP_MILOW, 7) ? 0 : !memcmp(c, CHIP_AAYLA, 7) ? 1 : -1; }
int catinfo_chips_assigned(void) { return g_assigned; }
uint32_t catinfo_version(void) { return g_cver; }
uint32_t catinfo_chips_version(void) { return g_chver; }
static char g_name0[48];
static uint8_t g_learned[7];
static int g_learned_pet = -9;
bool catinfo_set_name(int p, const char *n) { if (p == 0) snprintf(g_name0, sizeof g_name0, "%s", n); if (n[0]) g_mask |= (uint8_t)(1 << p); return true; }
bool catinfo_chip_assign(const uint8_t c[7], int p) { memcpy(g_learned, c, 7); g_learned_pet = p; return true; }

// history (catlog), newest first; weights without tara
static catlog_entry_t g_log[64];
static int g_n;
static uint32_t g_seq;
static void meal(int dev, time_t t, float l, float r, const uint8_t *chip)
{
    memmove(&g_log[1], &g_log[0], sizeof g_log[0] * 63);
    g_log[0] = (catlog_entry_t){.seq = ++g_seq, .unix_t = t, .action = 1, .secs = 60, .dev = (uint8_t)dev,
                                .l_from = 50, .l_to = 50 - l, .r_from = 50, .r_to = 50 - r};
    if (chip) memcpy(g_log[0].chip, chip, 7);
    if (g_n < 64) g_n++;
}
uint32_t catlog_newest_seq(void) { return g_seq; }
int catlog_read(catlog_entry_t *out, int max, uint32_t skip)
{
    int n = 0;
    for (uint32_t i = skip; i < (uint32_t)g_n && n < max; i++) out[n++] = g_log[i];
    return n;
}
void catlog_eaten10(const catlog_entry_t *e, int32_t *l10, int32_t *r10)
{
    *l10 = lroundf((e->l_from - e->l_to) * 10);
    *r10 = lroundf((e->r_from - e->r_to) * 10);
}

static void reboot(void) { memset(s_x_loaded, 0, sizeof s_x_loaded); memset(s_x, 0x55, sizeof s_x); memset(s_p, 0, sizeof s_p); memset(s_f, 0x55, sizeof s_f); pets_init(); }
static pets_sort_t g_s[PETS_SORTS];
static int sorts(void) { return pets_sorts_get(g_s); }
static void fresh(void) { g_now_us += 61000000; }   // the summary cache times out after 60 s

// the keys of 1.6.0, as 1.6.0 writes and reads them
static sort_v16_t o16[PETS_SORTS];
static void put_old_sorts(const char *const *names, const uint16_t *kcal, int n)
{
    memset(o16, 0, sizeof o16);
    for (int i = 0; i < n; i++) { o16[i].kcal10 = kcal[i]; strcpy(o16[i].name, names[i]); }
    nvs_set_blob(0, "sorts", o16, sizeof o16);
}
static int old_sorts(sort_v16_t o[PETS_SORTS])   // number of sorts 1.6.0 sees, -1 = none
{
    size_t n = sizeof(sort_v16_t) * PETS_SORTS;
    if (nvs_get_blob(0, "sorts", o, &n) || n != sizeof(sort_v16_t) * PETS_SORTS) return -1;
    int k = 0;
    while (k < PETS_SORTS && o[k].name[0]) k++;
    return k;
}
static bool old_food(int d, feeder_v16_t o)
{
    char k[3] = {'f', (char)('0' + d), 0};
    size_t n = sizeof(feeder_v16_t);
    return !nvs_get_blob(0, k, o, &n) && n == sizeof(feeder_v16_t);
}
static void add(pets_sort_t *s, int i, const char *n, uint32_t v100, int u)
{
    memset(&s->add[i], 0, sizeof s->add[i]);
    strcpy(s->add[i].n, n);
    s->add[i].v100 = v100;
    s->add[i].u = (uint8_t)u;
}

int main(void)
{
    setenv("TZ", "UTC0", 1);
    tzset();
    const time_t now = time(NULL), day0 = now / 86400 * 86400;

    // ---- update from 1.4.x: "p0" holds animal 1 and the food of feeder 1
    pet_v14_t old = {.species = PET_CAT, .factor_pct = 120, .weight_g = 4800, .goal_kcal = 0};
    old.food[0][0].since = 1000; old.food[0][0].kcal10 = 3750; strcpy(old.food[0][0].name, "Trocken A");
    old.food[1][0].since = 1000; old.food[1][0].kcal10 = 770; strcpy(old.food[1][0].name, "Nass B");
    nvs_set_blob(0, "p0", &old, sizeof old);
    reboot();
    pet_t p;
    feeder_food_t f;
    pets_get(0, &p);
    pets_food_get(0, &f);
    CHECK(p.factor_pct == 120 && p.weight_g == 4800 && f.food[0][0].kcal10 == 3750 && !strcmp(f.food[1][0].name, "Nass B"),
          "Update von 1.4.x: Profil von Tier 1 und Futter von Napf 1 uebernommen");
    CHECK(sorts() == 2 && !strcmp(g_s[0].name, "Trocken A") && g_s[0].kcal10 == 3750 && !strcmp(g_s[1].name, "Nass B"),
          "erster Start von 1.6.0: Meine Sorten aus den Futterlisten der Naepfe uebernommen");
    CHECK(host_blob("p0", 0) >= 0 && host_blob("t0", 0) >= 0 && host_blob("f0", 0) >= 0,
          "t0/f0 geschrieben, p0 bleibt (1.4.x findet seine Daten nach einem Rueckfall des Updates)");
    reboot();
    pets_food_get(0, &f);
    CHECK(f.food[0][0].kcal10 == 3750 && (pets_get(0, &p), p.weight_g == 4800), "nach Neustart: neue Eintraege werden gelesen");
    // rollback to 1.4.x: it changes "p0" (weight, food); the next 1.5.0 start takes that over again
    pets_set_profile(0, PET_CAT, 5000, 120, 0);          // a change under 1.5.0 ...
    reboot();
    CHECK((pets_get(0, &p), p.weight_g == 5000), "eigene Aenderung unter 1.5.0 bleibt (p0 unveraendert: keine neue Uebernahme)");
    old.weight_g = 9000; old.food[0][0].kcal10 = 3900;   // ... then 1.4.x after a rollback writes p0
    nvs_set_blob(0, "p0", &old, sizeof old);
    reboot();
    pets_get(0, &p);
    pets_food_get(0, &f);
    CHECK(p.weight_g == 9000 && f.food[0][0].kcal10 == 3900, "nach Rueckfall unter 1.4.x geaendert: 1.5.0 uebernimmt p0 erneut");
    reboot();
    CHECK((pets_get(0, &p), p.weight_g == 9000), "danach keine weitere Uebernahme");

    // ---- food history of feeder 1, left bowl
    pets_food_clear(0);
    const uint32_t d3 = (uint32_t)(day0 - 3 * 86400), d1 = (uint32_t)(day0 - 86400);
    CHECK(pets_set_food(0, 0, d1, 4000, "Neu") && pets_set_food(0, 0, d3, 3500, "Alt"), "zwei Futter eingetragen, das aeltere danach");
    pets_food_get(0, &f);
    CHECK(f.food[0][0].since == d3 && f.food[0][1].since == d1, "nachgetragener Wechsel wird nach Zeit einsortiert (Liste bleibt)");
    CHECK(pets_kcal10_at(&f, 0, d3 - 100) == 3500 && pets_kcal10_at(&f, 0, d3 + 100) == 3500 && pets_kcal10_at(&f, 0, d1 + 5) == 4000,
          "Energie zur Zeit: vor dem ersten Eintrag das erste Futter, danach das jeweils gueltige");
    CHECK(pets_set_food(0, 0, d1 + 300, 4100, "Neu korrigiert") && (pets_food_get(0, &f), f.food[0][1].kcal10 == 4100 && !f.food[0][2].since),
          "Korrektur innerhalb von 10 min ersetzt den Eintrag");
    CHECK(!pets_food_delete(0, 0, 12345) && pets_food_delete(0, 0, d3) && (pets_food_get(0, &f), f.food[0][0].kcal10 == 4100 && !f.food[0][1].since),
          "falscher Eintrag geloescht (unbekannte Zeit abgelehnt)");
    for (int i = 0; i < PETS_FOOD_HIST + 3; i++) pets_set_food(0, 1, 2000 + (uint32_t)i * 1000, (uint16_t)(100 + i), "x");
    pets_food_get(0, &f);
    CHECK(f.food[1][0].kcal10 == 103 && f.food[1][PETS_FOOD_HIST - 1].kcal10 == 100 + PETS_FOOD_HIST + 2, "voll: der aelteste faellt weg");
    // "from now on" while the clock is wrong (no NTP, build time): still the newest entry
    pets_food_clear(2);
    pets_set_food(2, 0, (uint32_t)now + 86400, 3000, "Zukunft");    // entry dated after the board's clock
    g_synced = false;
    CHECK(pets_set_food(2, 0, 0, 3100, "ohne Uhr") && (pets_food_get(2, &f), f.food[0][1].kcal10 == 3100 && f.food[0][1].since > f.food[0][0].since),
          "Uhr nicht gestellt: neues Futter wird trotzdem der neueste Eintrag");
    g_synced = true;
    CHECK(pets_set_food(2, 0, 0, 3200, "Uhr hinter dem Eintrag") && (pets_food_get(2, &f), f.food[0][2].kcal10 == 3200),
          "Uhr hinter dem neuesten Eintrag: neues Futter wird trotzdem der neueste");
    CHECK(!pets_set_food(0, 2, 0, 1, "x") && !pets_set_food(4, 0, 0, 1, "x") && !pets_set_food(0, 0, 0, 9001, "x") &&
          !pets_set_food(0, 0, 0, 1, "a\nb"), "ungueltige Schale, Napf, Energie, Name abgelehnt");

    // ---- meals: Milow (animal 1) and Aayla (animal 2) at two feeders
    pets_food_clear(0);
    pets_food_clear(1);
    pets_set_food(0, 0, (uint32_t)(day0 - 86400), 4000, "Trocken Napf 1");                 // 400 kcal/100 g
    pets_set_food(0, 0, (uint32_t)(day0 + 3600 * 2), 3000, "Wechsel um 2 Uhr");             // 300 kcal/100 g from 02:00
    pets_set_food(1, 0, (uint32_t)(day0 - 86400), 3500, "Hund trocken Napf 2");             // 350 kcal/100 g
    g_mask = 0x3;
    meal(0, day0 - 3600, 10, 0, CHIP_MILOW);                // yesterday: not today
    meal(0, day0 + 3600, 10, 0, CHIP_MILOW);                // 01:00 feeder 1, 10 g * 400 = 40 kcal
    meal(0, day0 + 3600 * 3, 20, 0, CHIP_MILOW);            // 03:00 feeder 1, 20 g * 300 = 60 kcal (food changed)
    meal(1, day0 + 3600 * 4, 100, 0, CHIP_AAYLA);            // Aayla at feeder 2: 100 g * 350 = 350 kcal
    meal(0, day0 + 3600 * 5, 10, 0, CHIP_AAYLA);             // Aayla also at feeder 1: 10 g * 300 = 30 kcal
    meal(0, day0 + 3600 * 6, 15, 0, CHIP_FREMD);            // strange cat: nobody's
    meal(0, day0 + 3600 * 7, 5, 0, NULL);                   // no chip, two animals: nobody's
    meal(1, day0 + 3600 * 8, 0, 4, CHIP_AAYLA);              // right bowl of feeder 2: food unknown
    fresh();
    pets_summary_t s;
    pets_summary(&s);
    CHECK(s.pets == 0x3, "zwei Tiere");
    CHECK(s.pet[0].kcal10 == 1000 && s.pet[0].g10 == 300 && s.pet[0].meals == 2 && s.pet[0].known,
          "Milow: 40 + 60 kcal, jede Mahlzeit mit dem Futter, das damals in der Schale war");
    CHECK(s.pet[1].kcal10 == 3800 && s.pet[1].g10 == 1140 && s.pet[1].meals == 3 && !s.pet[1].known,
          "Aayla: Mahlzeiten an beiden Naepfen gezaehlt (350 + 30 kcal), Futter einer Schale unbekannt");
    CHECK(s.pet[0].last_dev == 0 && s.pet[1].last_dev == 1 && s.pet[1].last_t == (uint32_t)(day0 + 3600 * 8), "letzte Mahlzeit und Napf je Tier");
    CHECK(s.dev[0].pets == 0x3 && s.dev[1].pets == 0x2, "Napf 1: Milow und Aayla fressen dort; Napf 2: nur Aayla");
    CHECK(s.dev[0].kcal10 == 1300 && s.dev[0].meals == 3 && s.dev[1].kcal10 == 3500 && !s.dev[1].known,
          "je Napf: alle eigenen Tiere zusammen, fremde und unklare zaehlen nicht");

    // only one animal: a meal without chip is hers; the strange chip still is not
    g_mask = 0x1;
    fresh();
    pets_summary(&s);
    CHECK(s.pets == 0x1 && s.pet[0].meals == 3 && s.pet[0].g10 == 350 && s.pet[1].meals == 0,
          "nur ein Tier: Mahlzeit ohne Chip gehoert ihm (alte Eintraege), Aayla-Chip zaehlt fuer kein Tier mehr");
    catlog_entry_t e = g_log[0];
    CHECK(pets_meal_pet(&e) == -1 && (memset(e.chip, 0, 7), pets_meal_pet(&e) == 0), "pets_meal_pet: geloeschtes Tier -1, ohne Chip das einzige Tier");

    // before NTP the clock is the build time: no "today" (no inflated figures)
    g_synced = false;
    fresh();
    pets_summary(&s);
    CHECK(s.pet[0].meals == 0 && s.pet[0].last_t, "ohne NTP-Zeit: keine Tageswerte, letzte Mahlzeit bleibt bekannt");
    g_synced = true;

    // a new animal, no chip assigned yet: its chipped meals are its own (like meals without a chip)
    g_assigned = 0; g_mask = 0x1;
    fresh();
    pets_summary(&s);
    CHECK(s.pet[0].meals == 7, "noch kein Chip zugeordnet: auch gechippte Mahlzeiten gehoeren dem einzigen Tier");
    g_assigned = 2; g_mask = 0x3;

    // cache: a new meal is counted at once, also before the 60 s are over
    g_mask = 0x3;
    fresh();
    pets_summary(&s);
    const int32_t before = s.pet[0].kcal10;
    meal(0, day0 + 3600 * 9, 10, 0, CHIP_MILOW);
    pets_summary(&s);
    CHECK(s.pet[0].kcal10 == before + 300, "neue Mahlzeit sofort gezaehlt (Cache haengt am Verlauf)");
    pets_set_food(0, 0, (uint32_t)(day0 + 3600 * 2), 3500, "Wechsel korrigiert");   // within 10 min of 02:00: correction
    pets_summary(&s);
    CHECK(s.pet[0].kcal10 == 400 + 700 + 350, "Futter korrigiert: alte Mahlzeiten sofort neu gerechnet");
    // since 1.13.6: a meal stamped before NTP (build time, weeks back) is the newest record - the walk goes on past it
    const int32_t was = s.pet[0].kcal10;
    meal(0, day0 - 30 * 86400, 5, 0, CHIP_MILOW);
    pets_summary(&s);
    CHECK(s.pet[0].kcal10 == was && s.pet[0].last_t == (uint32_t)(day0 + 3600 * 9),
          "Mahlzeit mit Bauzeit-Stempel versteckt die Tageswerte davor nicht");

    // ---- own sorts ("Meine Sorten")
    while (sorts()) pets_sort_delete(g_s[0].name);
    CHECK(pets_sort_save("Huhn", 3800) && pets_sort_save("Lachs", 900) && pets_sort_save("Huhn", 3900) &&
          sorts() == 2 && !strcmp(g_s[0].name, "Huhn") && g_s[0].kcal10 == 3900, "Sorte gespeichert; gleicher Name: neue kcal statt Doppel");
    CHECK(!pets_sort_save("", 3000) && !pets_sort_save("x", 0) && !pets_sort_save("x", 9001) && !pets_sort_save("a\nb", 3000) &&
          !pets_sort_save("0123456789012345678901234567890123456789", 3000) && sorts() == 2, "ungueltige Sorte abgelehnt");
    char nm[16];
    for (int i = 2; i < PETS_SORTS; i++) { snprintf(nm, sizeof nm, "S%d", i); pets_sort_save(nm, 1000); }
    CHECK(sorts() == PETS_SORTS && !pets_sort_save("zu viel", 1000) && pets_sort_save("Lachs", 950), "Liste voll: neue Sorte abgelehnt, vorhandene aenderbar");
    reboot();
    CHECK(sorts() == PETS_SORTS && g_s[1].kcal10 == 950, "Sorten nach Neustart da");
    CHECK(pets_sort_delete("Huhn") && !pets_sort_delete("Huhn") && sorts() == PETS_SORTS - 1 && !strcmp(g_s[0].name, "Lachs"), "Sorte geloescht");
    while (sorts()) pets_sort_delete(g_s[0].name);
    reboot();
    CHECK(sorts() == 0, "leere Liste bleibt leer (keine neue Uebernahme aus den Naepfen)");
    nvs_erase_key(0, "sorts");   // first start of 1.6.0: neither "sorts" nor "sorts2"
    store2_erase("sorts2");
    for (int d = 0; d < PETS_FEEDERS; d++) pets_food_clear(d);
    pets_set_food(3, 0, 5000, 3750, "Richtwert trocken");
    pets_set_food(3, 0, 9000, 2000, "Mix: Huhn 50 % + Lachs 50 %");
    pets_set_food(3, 1, 7000, 800, "Pastete");
    pets_set_food(3, 1, 8000, 0, "ohne kcal");
    pets_set_food(2, 0, 6000, 3000, "Trocken alt");
    reboot();
    CHECK(sorts() == 2 && !strcmp(g_s[0].name, "Pastete") && !strcmp(g_s[1].name, "Trocken alt"), "Uebernahme: neueste zuerst, ueber alle Naepfe");
    bool clean = true;
    for (int i = 0; i < sorts(); i++) clean = clean && strncmp(g_s[i].name, "Richtwert", 9) && strncmp(g_s[i].name, "Mix", 3) && strcmp(g_s[i].name, "ohne kcal");
    CHECK(clean, "Uebernahme ohne Richtwerte, Mischungen und Futter ohne kcal");
    pets_food_clear(3);

    // ---- 1.7.0: own sorts with id and pack data (nvs2 "sorts2"), the 1.6.0 list "sorts" is kept up to date
    const char *nm3[] = {"Huhn", "Lachs", "Rind"};
    const uint16_t kc3[] = {3900, 950, 1100};
    store2_erase("sorts2");
    put_old_sorts(nm3, kc3, 3);   // as 1.6.0 left it
    reboot();
    CHECK(sorts() == 3 && g_s[0].id == 1 && g_s[1].id == 2 && g_s[2].id == 3 && !strcmp(g_s[1].name, "Lachs") &&
          g_s[1].kcal10 == 950 && g_s[0].nutr[PETS_P] == PETS_NUTR_UNKNOWN && g_s[2].nutr[PETS_M] == PETS_NUTR_UNKNOWN &&
          !g_s[0].add[0].n[0], "1.7.0 erster Start: Sorten aus \"sorts\" uebernommen, ids 1..n, Packungsangaben unbekannt");
    CHECK(host_blob("~sorts2", 0) >= 0 && old_sorts(o16) == 3, "sorts2 geschrieben, \"sorts\" bleibt fuer 1.6.0");
    pets_sort_t so, r;
    sort_blank(&so);
    so.id = 1; so.kcal10 = 3900; strcpy(so.name, "Huhn");
    const uint16_t nu[PETS_NUTR] = {320, 150, 25, 75, 100};
    memcpy(so.nutr, nu, sizeof nu);
    add(&so, 0, "Taurin", 150000, PETS_U_MG_KG);
    add(&so, 1, "Vitamin D3", 80000, PETS_U_IE_KG);
    add(&so, 2, "Biotin", 25, PETS_U_G_KG);           // 0.25 g/kg
    add(&so, 3, "Kupfer \xc2\xb5", 1234567, PETS_U_UG_KG);
    uint8_t id = 0;
    CHECK(pets_sort_put(&so, &id) && id == 1, "Sorte mit Bestandteilen und 4 Zusatzstoffen gespeichert");
    reboot();
    CHECK(pets_sort_find(1, NULL, &r) && !memcmp(&r, &so, sizeof r), "nach Neustart: Bestandteile und Zusatzstoffe unveraendert (Rundweg)");
    so.add[1].n[0] = 0; so.add[1].v100 = 0; so.add[1].u = 0;   // gap in the middle: the rest moves up
    CHECK(pets_sort_put(&so, NULL) && pets_sort_find(1, NULL, &r) && !strcmp(r.add[1].n, "Biotin") && !strcmp(r.add[2].n, "Kupfer \xc2\xb5") &&
          !r.add[3].n[0], "Luecke in den Zusatzstoffen: die folgenden ruecken auf");
    // renaming by id keeps the id; another sort's name or an unknown id is refused
    sort_blank(&so); so.id = 2; so.kcal10 = 960; strcpy(so.name, "Wildlachs");
    CHECK(pets_sort_put(&so, &id) && id == 2 && sorts() == 3 && g_s[1].id == 2 && !strcmp(g_s[1].name, "Wildlachs") && !pets_sort_find(0, "Lachs", &r),
          "Umbenennen mit id: id und Platz bleiben");
    strcpy(so.name, "Huhn");
    CHECK(!pets_sort_put(&so, NULL) && (so.id = 99, strcpy(so.name, "Neu"), !pets_sort_put(&so, NULL)) && sorts() == 3,
          "Umbenennen auf den Namen einer anderen Sorte und unbekannte id abgelehnt");
    CHECK(old_sorts(o16) == 3 && !strcmp(o16[1].name, "Wildlachs") && o16[1].kcal10 == 960, "\"sorts\" (1.6.0) nach dem Speichern aktuell");
    // ids count up: a new sort never takes the id of a deleted one (old mixes keep pointing at their parts)
    CHECK(pets_sort_save("Pute", 3700) && pets_sort_find(0, "Pute", &r) && r.id == 4, "neue Sorte: id 4");
    CHECK(pets_sort_delete_id(2) && !pets_sort_delete_id(2) && !pets_sort_delete_id(77) && pets_sort_save("Ente", 3600) &&
          pets_sort_find(0, "Ente", &r) && r.id == 5 && sorts() == 4 && !strcmp(g_s[3].name, "Ente"),
          "nach Loeschen von id 2 bekommt die naechste neue Sorte id 5, nicht die alte 2");
    CHECK(pets_sort_delete("Ente") && old_sorts(o16) == 3 && !strcmp(o16[2].name, "Pute"), "Loeschen nach Name (1.6.0) geht weiter, \"sorts\" folgt");
    // the 1.6.0 call keeps the pack data of the sort
    CHECK(pets_sort_save("Huhn", 4000) && pets_sort_find(0, "Huhn", &r) && r.id == 1 && r.kcal10 == 4000 && r.nutr[PETS_P] == 320 &&
          !strcmp(r.add[0].n, "Taurin"), "pets_sort_save (gleicher Name): neue kcal, Packungsangaben bleiben");
    // validation
    sort_blank(&so); strcpy(so.name, "Test"); so.kcal10 = 3000;
    CHECK(pets_sort_ok(&so), "gueltige Sorte ohne Angaben");
    so.nutr[PETS_P] = 1001;
    bool bad = !pets_sort_ok(&so);
    memcpy(so.nutr, (uint16_t[]){300, 200, 100, 105, 301}, sizeof so.nutr);    // 100.6 %
    bad = bad && !pets_sort_ok(&so);
    so.nutr[PETS_M] = 300;                                                  // 100.5 %
    bool good = pets_sort_ok(&so);
    memcpy(so.nutr, (uint16_t[]){600, 500, PETS_NUTR_UNKNOWN, PETS_NUTR_UNKNOWN, PETS_NUTR_UNKNOWN}, sizeof so.nutr);
    good = good && pets_sort_ok(&so);                                       // the sum counts only when all five are known
    for (int i = 0; i < PETS_NUTR; i++) so.nutr[i] = PETS_NUTR_UNKNOWN;
    add(&so, 0, "123456789012345", 1, PETS_U_PCT);                          // 15 bytes
    good = good && pets_sort_ok(&so);
    memset(so.add[0].n, 'x', PETS_ADD_NAME);                                // 16 bytes, no end
    bad = bad && !pets_sort_ok(&so);
    add(&so, 0, "", 5, PETS_U_MG_KG);                                       // amount without a name
    bad = bad && !pets_sort_ok(&so);
    add(&so, 0, "a\tb", 5, PETS_U_MG_KG);
    bad = bad && !pets_sort_ok(&so);
    add(&so, 0, "Zink", 5, PETS_UNITS);
    bad = bad && !pets_sort_ok(&so);
    add(&so, 0, "Zink", PETS_ADD_MAX100 + 1, PETS_U_MG_KG);
    bad = bad && !pets_sort_ok(&so) && !pets_sort_put(&so, NULL);
    add(&so, 0, "Zink", PETS_ADD_MAX100, PETS_U_MG_KG);
    good = good && pets_sort_ok(&so);
    so.kcal10 = 0;
    bad = bad && !pets_sort_ok(&so);
    CHECK(good && bad && sorts() == 3, "Pruefung: Bestandteile 0..100 %, Summe <= 100,5 % wenn alle bekannt, Zusatzstoff-Name 1..15 Byte, Einheit, Menge");
    CHECK(pets_unit_parse("\xc2\xb5g/kg") == PETS_U_UG_KG && pets_unit_parse("\xce\xbcg/kg") == PETS_U_UG_KG && pets_unit_parse("%") == PETS_U_PCT &&
          pets_unit_parse("mg") < 0 && !strcmp(pets_unit_name(PETS_U_IE_KG), "IE/kg") && !pets_unit_name(PETS_UNITS), "Einheiten");
    // rollback to 1.6.0, which changes "sorts" (energy, deletes, adds); the next 1.7.0 start takes that over and keeps
    // the ids and pack data of the sorts that stayed
    int before_w = old_sorts(o16);
    o16[0].kcal10 = 4100;                               // Huhn
    memmove(&o16[1], &o16[2], sizeof o16[0]);            // Wildlachs deleted (Pute moves up)
    memset(&o16[2], 0, sizeof o16[2]);
    strcpy(o16[2].name, "Neu unter 1.6"); o16[2].kcal10 = 800;
    nvs_set_blob(0, "sorts", o16, sizeof o16);
    reboot();
    CHECK(before_w == 3 && sorts() == 3 && g_s[0].id == 1 && g_s[0].kcal10 == 4100 && g_s[0].nutr[PETS_F] == 150 && !strcmp(g_s[0].add[0].n, "Taurin") &&
          !strcmp(g_s[1].name, "Pute") && g_s[1].id == 4 && !strcmp(g_s[2].name, "Neu unter 1.6") && g_s[2].id > 4 &&
          g_s[2].nutr[PETS_P] == PETS_NUTR_UNKNOWN, "nach Rueckfall unter 1.6.0 geaendert: uebernommen, ids und Packungsangaben bleiben, neue Sorte mit neuer id");
    int w0 = g_nvs_writes;
    reboot();
    CHECK(g_nvs_writes == w0 && sorts() == 3 && g_s[0].nutr[PETS_P] == 320, "danach keine weitere Uebernahme (nichts geschrieben)");
    // nvs2 not usable: the list still works with name and energy (as 1.6.0); afterwards the pack data is back
    g_store2 = false;
    reboot();
    CHECK(sorts() == 3 && g_s[0].nutr[PETS_P] == PETS_NUTR_UNKNOWN && pets_sort_save("Ohne nvs2", 500) && sorts() == 4,
          "nvs2 nicht nutzbar: Sorten mit Name und kcal weiter nutzbar");
    g_store2 = true;
    reboot();
    CHECK(sorts() == 4 && g_s[0].nutr[PETS_P] == 320 && g_s[0].id == 1 && !strcmp(g_s[3].name, "Ohne nvs2") && g_s[3].id > g_s[1].id && g_s[3].id > g_s[2].id,
          "nvs2 wieder da: neue Sorte uebernommen, Packungsangaben der anderen sind wieder da");

    // ---- 1.7.0: food entries with constituents and mix parts (nvs2 "fd<N>"), "f<N>" (1.6.0) is kept up to date
    feeder_v16_t of;
    memset(of, 0, sizeof of);
    of[0][0] = (food_v16_t){.since = 10000, .kcal10 = 3800, .name = "Trocken"};
    of[0][1] = (food_v16_t){.since = 20000, .kcal10 = 3900, .name = "Trocken neu"};
    of[1][0] = (food_v16_t){.since = 15000, .kcal10 = 850, .name = "Pastete"};
    nvs_set_blob(0, "f1", of, sizeof of);
    store2_erase("fd1");
    reboot();
    pets_food_get(1, &f);
    CHECK(f.food[0][1].since == 20000 && f.food[0][1].kcal10 == 3900 && !strcmp(f.food[0][1].name, "Trocken neu") && !f.food[0][2].since &&
          !strcmp(f.food[1][0].name, "Pastete") && f.food[0][0].nutr[PETS_P] == PETS_NUTR_UNKNOWN && !f.food[0][0].parts[0].id &&
          host_blob("~fd1", 0) >= 0, "1.7.0 erster Start: Futterverlauf aus \"f1\" uebernommen (Bestandteile unbekannt), fd1 geschrieben");
    const uint16_t mixn[PETS_NUTR] = {280, 120, 30, 70, 220};
    const pets_part_t mixp[PETS_PARTS] = {{0, 0}, {1, 60}, {0, 0}, {4, 40}};   // gaps: used parts move to the front
    CHECK(pets_set_food_ex(1, 0, 30000, 3500, "Mix: Huhn 60 % + Pute 40 %", mixn, mixp), "Mischung mit Bestandteilen und Anteilen eingefuellt");
    reboot();
    pets_food_get(1, &f);
    const pet_food_t *fe = &f.food[0][2];
    CHECK(fe->since == 30000 && fe->kcal10 == 3500 && !memcmp(fe->nutr, mixn, sizeof mixn) && fe->parts[0].id == 1 && fe->parts[0].pct == 60 &&
          fe->parts[1].id == 4 && fe->parts[1].pct == 40 && !fe->parts[2].id && f.food[0][1].nutr[PETS_A] == PETS_NUTR_UNKNOWN,
          "nach Neustart: Bestandteile und Anteile des Eintrags da (Rundweg)");
    CHECK(old_food(1, of) && of[0][2].since == 30000 && of[0][2].kcal10 == 3500 && !strcmp(of[0][2].name, "Mix: Huhn 60 % + Pute 40 %") &&
          of[0][0].since == 10000, "\"f1\" (1.6.0) nach dem Speichern aktuell");
    const uint16_t onen[PETS_NUTR] = {300, PETS_NUTR_UNKNOWN, PETS_NUTR_UNKNOWN, PETS_NUTR_UNKNOWN, 100};
    CHECK(pets_set_food_ex(1, 0, 30000 + 120, 3600, "Huhn", onen, NULL) && (pets_food_get(1, &f), f.food[0][2].kcal10 == 3600 &&
          f.food[0][2].nutr[PETS_P] == 300 && f.food[0][2].nutr[PETS_F] == PETS_NUTR_UNKNOWN && !f.food[0][2].parts[0].id && !f.food[0][3].since),
          "Korrektur innerhalb von 10 min ersetzt auch Bestandteile und Anteile");
    CHECK(pets_set_food(1, 1, 40000, 900, "alt") && (pets_food_get(1, &f), f.food[1][1].nutr[PETS_M] == PETS_NUTR_UNKNOWN && !f.food[1][1].parts[0].id),
          "pets_set_food (alter Aufruf): Bestandteile unbekannt, keine Anteile");
    const pets_part_t p99[PETS_PARTS] = {{1, 50}, {2, 49}}, p0[PETS_PARTS] = {{1, 100}, {2, 0}}, p101[PETS_PARTS] = {{1, 101}},
                      pid0[PETS_PARTS] = {{1, 90}, {0, 10}}, p100[PETS_PARTS] = {{7, 25}, {8, 25}, {9, 25}, {10, 25}};
    const uint16_t n1001[PETS_NUTR] = {1001, 0, 0, 0, 0}, n1006[PETS_NUTR] = {500, 200, 100, 100, 106};
    int nf = 0;
    pets_food_get(1, &f);
    while (nf < PETS_FOOD_HIST && f.food[0][nf].since) nf++;
    CHECK(!pets_set_food_ex(1, 0, 50000, 3000, "x", NULL, p99) && !pets_set_food_ex(1, 0, 50000, 3000, "x", NULL, p0) &&
          !pets_set_food_ex(1, 0, 50000, 3000, "x", NULL, p101) && !pets_set_food_ex(1, 0, 50000, 3000, "x", NULL, pid0) &&
          !pets_set_food_ex(1, 0, 50000, 3000, "x", n1001, NULL) && !pets_set_food_ex(1, 0, 50000, 3000, "x", n1006, NULL) &&
          (pets_food_get(1, &f), !f.food[0][nf].since), "ungueltige Anteile (Summe 99, 0 %, 101 %, ohne id) und Bestandteile abgelehnt");
    CHECK(pets_set_food_ex(1, 0, 50000, 3000, "Mix 4", NULL, p100) && (pets_food_get(1, &f), f.food[0][nf].parts[3].id == 10 &&
          f.food[0][nf].nutr[PETS_P] == PETS_NUTR_UNKNOWN), "vier Anteile zu 25 % angenommen");
    // rollback to 1.6.0, which adds food to "f1"; the next 1.7.0 start takes it over, the other entries keep their data
    old_food(1, of);
    of[0][nf + 1] = (food_v16_t){.since = 60000, .kcal10 = 3300, .name = "unter 1.6 eingefuellt"};
    of[1][0].kcal10 = 860;                               // corrected under 1.6.0: its pack data is no longer sure
    nvs_set_blob(0, "f1", of, sizeof of);
    reboot();
    pets_food_get(1, &f);
    CHECK(f.food[0][nf + 1].since == 60000 && !strcmp(f.food[0][nf + 1].name, "unter 1.6 eingefuellt") &&
          f.food[0][nf + 1].nutr[PETS_P] == PETS_NUTR_UNKNOWN && f.food[0][2].nutr[PETS_P] == 300 && f.food[0][nf].parts[3].id == 10 &&
          f.food[1][0].kcal10 == 860, "nach Rueckfall unter 1.6.0 eingefuellt: uebernommen, die anderen Eintraege behalten ihre Angaben");
    w0 = g_nvs_writes;
    reboot();
    CHECK(g_nvs_writes == w0 && (pets_food_get(1, &f), f.food[0][2].nutr[PETS_P] == 300), "danach keine weitere Uebernahme");
    pets_food_clear(1);
    while (sorts()) pets_sort_delete_id(g_s[0].id);

    // profiles
    CHECK(pets_set_profile(1, PET_DOG, 18000, 160, 0) && pets_goal(1) == kcal_goal(18000, 160) &&
          pets_set_profile(1, PET_DOG, 18000, 160, 900) && pets_goal(1) == 900, "Tagesziel aus Gewicht oder von Hand");
    CHECK(!pets_set_profile(1, 2, 1, 100, 0) && !pets_set_profile(1, PET_CAT, 1, 30, 0) && !pets_set_profile(4, PET_CAT, 1, 100, 0),
          "ungueltiges Profil abgelehnt");
    pets_clear(1);
    CHECK((pets_get(1, &p), p.species == PET_CAT && p.weight_g == 0 && p.factor_pct == 100), "Tier geloescht: Profil zurueckgesetzt");
    // "Chip anlernen" on the display: animal 1; without animal 1 it is created as the cat "Milow"
    g_mask = 0; g_name0[0] = 0;
    pets_set_profile(0, PET_DOG, 18000, 160, 0);
    pets_learn_chip(CHIP_FREMD);
    CHECK(!strcmp(g_name0, "Milow") && (g_mask & 1) && g_learned_pet == 0 && !memcmp(g_learned, CHIP_FREMD, 7) &&
          (pets_get(0, &p), p.species == PET_CAT), "Chip anlernen ohne Tier 1: Katze Milow angelegt, Chip gehoert ihr");
    snprintf(g_name0, sizeof g_name0, "Mimi"); g_learned_pet = -9;
    pets_learn_chip(CHIP_AAYLA);
    CHECK(!strcmp(g_name0, "Mimi") && g_learned_pet == 0 && !memcmp(g_learned, CHIP_AAYLA, 7), "Chip anlernen mit Tier 1: Name bleibt, Chip gehoert Tier 1");
    // profile details (1.8.0, nvs2 "px<N>"): stored, survive a restart, the goal comes from the ideal weight
    {
        g_mask |= 0x4;
        pets_clear(2);
        pets_set_profile(2, PET_CAT, 8000, 100, 0);
        CHECK(pets_goal(2) == kcal_goal(8000, 100), "ohne Details: Ziel mit dem alten Faktor");
        pet_ext_t x = {.sex = 1, .neutered = 1, .activity = 0, .outdoor = 1, .bcs = 7, .birth_ym = 2012 * 12 + 4};
        CHECK(pets_ext_set(2, &x), "Details gespeichert");
        reboot();
        pet_ext_t y;
        pets_ext_get(2, &y);
        kcal_profile_t k;
        pets_profile_of(2, &k);
        const uint16_t id = kcal_ideal_g(8000, &k);
        CHECK(y.ext && y.sex == 1 && y.bcs == 7 && y.outdoor && k.age_m > 160 && id == 6667 && kcal_factor_pct(&k, 8000, id) == 80 &&
              pets_goal(2) == kcal_goal(6667, 80), "nach Neustart: BCS 7 -> Idealgewicht 6667 g, Abnehmziel 0,8 x Ruhebedarf");
        pets_set_profile(2, PET_CAT, 8000, 100, 300);
        CHECK(pets_goal(2) == 300, "Ziel von Hand hat Vorrang");
        pet_ext_t bad = y; bad.bcs = 10;
        CHECK(!pets_ext_set(2, &bad), "BCS 10 abgelehnt");
        pets_clear(2);
        pets_ext_get(2, &y);
        CHECK(!y.ext && (reboot(), pets_ext_get(2, &y), !y.ext), "Tier geloescht: Details weg (auch nach Neustart)");
        // 1.9.0: a profile stored by 1.8.x (without `flags`) is still read; scale weight unless "by hand"
        pet_ext_t old = {.ext = 1, .sex = 1, .neutered = 1, .bcs = 6, .flags = 0x55};
        CHECK(store2_set("px2", &old, offsetof(pet_ext_t, flags)), "Profil wie unter 1.8.x abgelegt (ohne flags)");
        reboot();
        pets_ext_get(2, &y);
        CHECK(y.ext && y.bcs == 6 && y.sex == 1 && y.flags == 0, "1.8.x-Profil gelesen, flags = 0 (Gewicht automatisch)");
        pets_set_profile(2, PET_CAT, 8000, 100, 0);
        CHECK(pets_weight_from_scale(2, 8200) && (pets_get(2, &p), p.weight_g == 8200), "Klo-Gewicht 8,2 kg uebernommen");
        CHECK(!pets_weight_from_scale(2, 11000) && !pets_weight_from_scale(2, 6000) && (pets_get(2, &p), p.weight_g == 8200),
              "Spruenge ueber 20 % (11 kg, 6 kg) verworfen");
        CHECK(!pets_weight_from_scale(2, 300), "unter 0,5 kg verworfen");
        y.flags = PET_X_WEIGHT_MANUAL;
        CHECK(pets_ext_set(2, &y) && !pets_weight_from_scale(2, 8300) && (pets_get(2, &p), p.weight_g == 8200), "Gewicht von Hand: Klo aendert nichts");
        reboot();
        CHECK((pets_ext_get(2, &y), y.flags == PET_X_WEIGHT_MANUAL), "Einstellung von Hand bleibt nach Neustart");
        pets_clear(2);
        pets_set_profile(2, PET_CAT, 0, 100, 0);
        CHECK(pets_weight_from_scale(2, 4100) && (pets_get(2, &p), p.weight_g == 4100), "ohne Gewicht: erstes Klo-Gewicht gilt");
        pets_clear(2);
    }
    CHECK(host_sem == 0, "alle Sperren freigegeben");
    printf(fails ? "%d Fehler\n" : "alles ok\n", fails);
    return fails ? 1 : 0;
}
