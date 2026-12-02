// Host test of main/pets.c: update from firmware 1.4.x (animal N = feeder N in "p<N>"), food history per feeder
// (sorted, correction within 10 min, delete, full), meals counted for the animal of their chip at any feeder with
// the food of that feeder at that time, and the rules for meals without a chip. Build and run: tools/test_pets.sh
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <time.h>
#include "../main/pets.c"
void memwatch_begin(mw_act_t a, const char *d) { (void)a; (void)d; }   // memory watch: tested in test_memwatch.c
void memwatch_end(mw_act_t a) { (void)a; }

host_blob_t g_blobs[24];
int g_nvs_writes;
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

static void reboot(void) { memset(s_p, 0, sizeof s_p); memset(s_f, 0, sizeof s_f); memset(s_sorts, 0x55, sizeof s_sorts); s_nsorts = 0; pets_init(); }
static pets_sort_t g_s[PETS_SORTS];
static int sorts(void) { return pets_sorts_get(g_s); }
static void fresh(void) { g_now_us += 61000000; }   // the summary cache times out after 60 s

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

    // ---- own sorts ("Meine Sorten")
    while (sorts()) pets_sort_delete(g_s[0].name);
    CHECK(pets_sort_save("Huhn", 3800) && pets_sort_save("Lachs", 900) && pets_sort_save("Huhn", 3900) &&
          sorts() == 2 && !strcmp(g_s[0].name, "Huhn") && g_s[0].kcal10 == 3900, "Sorte gespeichert; gleicher Name: neue kcal statt Doppel");
    CHECK(!pets_sort_save("", 3000) && !pets_sort_save("x", 0) && !pets_sort_save("x", 9001) && !pets_sort_save("a\nb", 3000) &&
          !pets_sort_save("0123456789012345678901234567890123456789", 3000) && sorts() == 2, "ungueltige Sorte abgelehnt");
    char nm[8];
    for (int i = 2; i < PETS_SORTS; i++) { snprintf(nm, sizeof nm, "S%d", i); pets_sort_save(nm, 1000); }
    CHECK(sorts() == PETS_SORTS && !pets_sort_save("zu viel", 1000) && pets_sort_save("Lachs", 950), "Liste voll: neue Sorte abgelehnt, vorhandene aenderbar");
    reboot();
    CHECK(sorts() == PETS_SORTS && g_s[1].kcal10 == 950, "Sorten nach Neustart da");
    CHECK(pets_sort_delete("Huhn") && !pets_sort_delete("Huhn") && sorts() == PETS_SORTS - 1 && !strcmp(g_s[0].name, "Lachs"), "Sorte geloescht");
    while (sorts()) pets_sort_delete(g_s[0].name);
    reboot();
    CHECK(sorts() == 0, "leere Liste bleibt leer (keine neue Uebernahme aus den Naepfen)");
    nvs_erase_key(0, "sorts");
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
    CHECK(host_sem == 0, "alle Sperren freigegeben");
    printf(fails ? "%d Fehler\n" : "alles ok\n", fails);
    return fails ? 1 : 0;
}
