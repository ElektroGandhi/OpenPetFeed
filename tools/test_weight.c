// Host test of which weights count (since 1.14.0, main/health_weight.c, main/web_weight.c): the automatic check
// against the median of the days before, discarded and confirmed days, a new reading on a discarded day, the
// switch for the check, the newest weight that counts (profile, Home Assistant), and the HTTP API
// (GET /api/litter fields, POST /api/weight/mark, POST /api/weight/check). The last block replays Milow's days of
// December 2026 from the board. Build and run: tools/test_weight.sh
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../main/health.c"
#include "../main/health_weight.c"
#include "../main/web_fields.c"
#include "../main/web_health.c"
#include "../main/web_weight.c"
#include "test_board.h"

static uint32_t at(const char *date) { return health_day_time(health_day_parse(date), 8 * 60); }
static int D(const char *date) { return health_day_parse(date); }
static bool box(int pet, const char *date, int g) { return health_litter_visit(pet, at(date), (uint16_t)g, 60, 1); }

static health_day_t g_d[HEALTH_DAYS];
static health_day_t *rec(int pet, const char *date)   // copy as the API sees it (with the computed SUS bit)
{
    const int n = health_days(pet, g_d, HEALTH_DAYS);
    for (int i = 0; i < n; i++) if (g_d[i].day == D(date)) return &g_d[i];
    return NULL;
}
static bool sus(int pet, const char *date) { health_day_t *d = rec(pet, date); return d && (d->src & HEALTH_SRC_SUS); }
static bool counts(int pet, const char *date) { health_day_t *d = rec(pet, date); return d && health_day_counts(d); }
static const cJSON *day_of(const cJSON *ans, const char *date)
{
    const cJSON *d;
    cJSON_ArrayForEach(d, cJSON_GetObjectItemCaseSensitive(ans, "days")) if (!strcmp(str(d, "day"), date)) return d;
    return NULL;
}
static bool is_true(const cJSON *o, const char *k) { return cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, k)); }

int main(int argc, char **argv)
{
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();
    setvbuf(stdout, NULL, _IOLBF, 0);
    snprintf(g_card, sizeof g_card, "%s", argc > 1 ? argv[1] : "/tmp");
    health_init();
    CHECK(health_weight_check(), "Pruefung ab Werk an");

    // ---------------------------------------------------------------- automatic check
    static const char *const base[] = {"2026-11-01", "2026-11-02", "2026-11-03", "2026-11-04"};
    static const int bw[] = {7800, 7700, 7900, 7800};
    CHECK(box(0, base[0], bw[0]) && !sus(0, base[0]) && counts(0, base[0]), "erster Wert: nichts zum Vergleichen, zaehlt");
    CHECK(box(0, base[1], bw[1]) && box(0, base[2], bw[2]) && !sus(0, base[2]), "dritter Wert: erst zwei Vortage, nie auffaellig");
    CHECK(box(0, base[3], bw[3]) && !sus(0, base[3]), "7,8 kg bei Median 7,8 kg: unauffaellig");
    CHECK(box(0, "2026-11-05", 8200) && sus(0, "2026-11-05") && !counts(0, "2026-11-05"),
          "8,2 kg bei Median 7,8 kg (+5,1 %): auffaellig, zaehlt nicht");
    uint16_t wd = 0;
    CHECK(health_last_weight(0, &wd) == 7800 && wd == D("2026-11-04"), "neuestes Gewicht: der letzte Tag, der zaehlt");
    CHECK(health_scale_weight(0, at("2026-11-05")) == 0, "auffaelliger Tag geht nicht ins Profil");
    CHECK(box(0, "2026-11-06", 7400) && sus(0, "2026-11-06"), "7,4 kg (-5,1 %): auch nach unten auffaellig");
    CHECK(box(0, "2026-11-07", 7500) && !sus(0, "2026-11-07"),
          "auffaellige Vortage bleiben in der Basis (Median 7,8 kg): 7,5 kg unauffaellig");
    CHECK(box(0, "2026-11-08", 7500) && box(0, "2026-11-08", 7700) && !sus(0, "2026-11-08") && rec(0, "2026-11-08")->weight_g == 7500,
          "niedrigster Wert des Tages gilt weiter (7,5 kg, -3,8 %)");

    // window: only the 14 days before, at most 7 values
    CHECK(box(1, "2026-10-01", 5000) && box(1, "2026-10-02", 5000) && box(1, "2026-10-03", 5000) &&
          box(1, "2026-10-20", 6000) && !sus(1, "2026-10-20"), "Werte aelter als 14 Tage zaehlen nicht zur Basis");

    // ---------------------------------------------------------------- switch
    uint32_t v = health_litter_version();
    health_set_weight_check(false);
    CHECK(!health_weight_check() && health_litter_version() != v, "Pruefung aus: Version zaehlt hoch (MQTT, App)");
    CHECK(sus(0, "2026-11-05") && counts(0, "2026-11-05"), "Pruefung aus: auffaellig bleibt sichtbar, zaehlt aber");
    health_set_weight_check(true);
    s_check = -1;   // as after a restart: read again from nvs2
    CHECK(health_weight_check() && !counts(0, "2026-11-05"), "Schalter bleibt nach Neustart gespeichert");

    // ---------------------------------------------------------------- by hand: discard, confirm, automatic
    CHECK(health_weight_mark(0, D("2026-11-05"), HEALTH_SRC_OK) && counts(0, "2026-11-05") && !sus(0, "2026-11-05"),
          "bestaetigt: zaehlt trotz Abweichung");
    CHECK(health_weight_mark(0, D("2026-11-05"), 0) && !counts(0, "2026-11-05"), "wieder automatisch: zaehlt nicht");
    CHECK(health_weight_mark(0, D("2026-11-04"), HEALTH_SRC_OFF) && !counts(0, "2026-11-04") &&
          (rec(0, "2026-11-04")->src & HEALTH_SRC_OFF), "verworfen: zaehlt nicht, Wert bleibt fuers Rueckgaengig");
    CHECK(!health_weight_mark(0, D("2026-10-30"), HEALTH_SRC_OFF) && !health_weight_mark(0, D("2026-11-04"), 3) &&
          !health_weight_mark(7, D("2026-11-04"), 0), "Tag ohne Datensatz, falsche Marke, falsches Tier: abgelehnt");
    CHECK(health_litter_visit(2, at("2026-11-04"), 0, 30, 1) && !health_weight_mark(2, D("2026-11-04"), HEALTH_SRC_OFF),
          "Tag ohne Gewicht: nichts zu verwerfen");
    CHECK(box(0, "2026-11-04", 7800) && (rec(0, "2026-11-04")->src & HEALTH_SRC_OFF),
          "derselbe Wert noch einmal: bleibt verworfen");
    CHECK(box(0, "2026-11-04", 7850) && !(rec(0, "2026-11-04")->src & HEALTH_SRC_OFF) &&
          rec(0, "2026-11-04")->weight_g == 7850, "neuer Wert am verworfenen Tag: faengt neu an, zaehlt wieder");
    CHECK(health_weight_mark(0, D("2026-11-05"), HEALTH_SRC_OK) && box(0, "2026-11-05", 8150) &&
          !(rec(0, "2026-11-05")->src & HEALTH_SRC_OK), "neuer, niedrigerer Wert: Bestaetigung faellt weg");
    CHECK(health_weight_mark(0, D("2026-11-07"), HEALTH_SRC_OFF) && health_weight_manual(0, at("2026-11-07"), 7600) &&
          counts(0, "2026-11-07") && !(rec(0, "2026-11-07")->src & (HEALTH_SRC_OFF | HEALTH_SRC_OK)),
          "Gewicht von Hand am verworfenen Tag: zaehlt");
    CHECK(health_weight_manual(0, at("2026-11-09"), 9000) && !sus(0, "2026-11-09") && counts(0, "2026-11-09"),
          "Gewicht von Hand ist nie auffaellig");
    CHECK(box(0, "2026-11-10", 7600) && !sus(0, "2026-11-10"), "nach Hand-Wert: 7,6 kg unauffaellig");
    v = health_litter_version();
    CHECK(health_weight_mark(0, D("2026-11-09"), HEALTH_SRC_OFF) && health_litter_version() != v &&
          health_last_weight(0, NULL) == 7600, "verworfener Hand-Wert zaehlt nicht mehr, Version zaehlt hoch");

    // ---------------------------------------------------------------- HTTP
    web_health_register(NULL);
    const cJSON *a = call(HTTP_GET, "/api/litter", "pet=0", NULL), *d;
    CHECK(a && is_true(a, "check") && (d = day_of(a, "2026-11-06")) && !strcmp(str(d, "flag"), "sus") && !is_true(d, "counts"),
          "GET: check, auffaelliger Tag mit flag \"sus\" und counts false");
    CHECK(a && (d = day_of(a, "2026-11-09")) && !strcmp(str(d, "flag"), "off") && num(d, "src") == 2,
          "GET: verworfener Tag \"off\", src nur Quelle (1..3)");
    CHECK(a && (d = day_of(a, "2026-11-10")) && !strcmp(str(d, "flag"), "") && is_true(d, "counts"), "GET: normaler Tag");
    a = call(HTTP_POST, "/api/weight/mark", NULL, "{\"pet\":0,\"day\":\"2026-11-10\",\"mark\":\"off\"}");
    CHECK(a && (d = day_of(a, "2026-11-10")) && !strcmp(str(d, "flag"), "off"), "POST mark off: Antwort wie GET");
    a = call(HTTP_POST, "/api/weight/mark", NULL, "{\"pet\":0,\"day\":\"2026-11-06\",\"mark\":\"ok\"}");
    CHECK(a && (d = day_of(a, "2026-11-06")) && !strcmp(str(d, "flag"), "ok") && is_true(d, "counts"), "POST mark ok");
    a = call(HTTP_POST, "/api/weight/mark", NULL, "{\"pet\":0,\"day\":\"2026-11-06\",\"mark\":\"auto\"}");
    CHECK(a && (d = day_of(a, "2026-11-06")) && !strcmp(str(d, "flag"), "sus"), "POST mark auto");
    call(HTTP_POST, "/api/weight/mark", NULL, "{\"pet\":0,\"day\":\"2026-11-31\",\"mark\":\"off\"}");
    CHECK(refused("Tag"), "POST mark: ungueltiges Datum -> 400");
    call(HTTP_POST, "/api/weight/mark", NULL, "{\"pet\":0,\"day\":\"2026-11-06\",\"mark\":\"weg\"}");
    CHECK(refused("mark"), "POST mark: unbekannte Marke -> 400");
    call(HTTP_POST, "/api/weight/mark", NULL, "{\"pet\":0,\"day\":\"2026-09-01\",\"mark\":\"off\"}");
    CHECK(refused("kein Gewicht"), "POST mark: Tag ohne Gewicht -> 400");
    call(HTTP_POST, "/api/weight/mark", NULL, "{\"day\":\"2026-11-06\",\"mark\":\"off\"}");
    CHECK(refused("Tier"), "POST mark: Tier fehlt -> 400");
    a = call(HTTP_POST, "/api/weight/check", NULL, "{\"on\":false}");
    CHECK(a && !is_true(a, "check") && !health_weight_check(), "POST check aus");
    call(HTTP_POST, "/api/weight/check", NULL, "{\"on\":1}");
    CHECK(refused("on"), "POST check: on muss true/false sein");
    a = call(HTTP_POST, "/api/weight/check", NULL, "{\"on\":true}");
    CHECK(a && is_true(a, "check"), "POST check an");
    g_auth = false;
    call(HTTP_POST, "/api/weight/mark", NULL, "{\"pet\":0,\"day\":\"2026-11-06\",\"mark\":\"off\"}");
    CHECK(g_401 == 1 && !(rec(0, "2026-11-06")->src & HEALTH_SRC_OFF), "ohne Token: 401, nichts geaendert");
    g_auth = true;

    // ---------------------------------------------------------------- the profile follows (review 2026-12-21)
    char t0[11], t1[11], t2[11], t3[11];
    const int today = health_day_of((uint32_t)time(NULL));
    health_day_str(today, t0); health_day_str(today - 1, t1); health_day_str(today - 2, t2); health_day_str(today - 3, t3);
    CHECK(box(1, t3, 4200) && box(1, t2, 4210) && box(1, t1, 4190), "Tier 2: drei Klo-Werte der letzten Tage");
    call(HTTP_POST, "/api/weight", NULL, "{\"pet\":1,\"weight_g\":420}");
    CHECK(g_pet[1].weight_g == 420, "Tippfehler von Hand (420 g) geht ins Profil");
    a = call(HTTP_POST, "/api/weight/mark", NULL, jf("{\"pet\":1,\"day\":\"%s\",\"mark\":\"off\"}", t0));
    CHECK(a && g_pet[1].weight_g == 4190, "verworfen: Profil zurueck auf 4,19 kg (ueber die 20-%-Sperre hinweg)");
    CHECK(box(1, t0, 4205) && counts(1, t0) && rec(1, t0)->weight_g == 4205 && !(rec(1, t0)->src & HEALTH_SRC_HAND),
          "Klo-Wert nach verworfenem Hand-Wert: Tag faengt neu an und zaehlt");
    g_weight_manual = true;
    call(HTTP_POST, "/api/weight/mark", NULL, jf("{\"pet\":1,\"day\":\"%s\",\"mark\":\"off\"}", t0));
    CHECK(g_pet[1].weight_g == 4190 && !counts(1, t0), "Profil \"Gewicht nur von Hand\": Markieren aendert es nicht");
    g_weight_manual = false;
    CHECK(health_weight_mark(1, D(t1), HEALTH_SRC_OFF) && health_weight_mark(1, D(t2), HEALTH_SRC_OFF), "Tier 2: Vortage verworfen");
    g_pet[1].weight_g = 4500;   // profile weight edited by hand meanwhile
    call(HTTP_POST, "/api/weight/mark", NULL, jf("{\"pet\":1,\"day\":\"%s\",\"mark\":\"off\"}", t3));
    CHECK(g_pet[1].weight_g == 4500, "neuestes Gewicht, das zaehlt, ist Wochen alt: Profil bleibt");
    call(HTTP_POST, "/api/weight/check", NULL, "{\"on\":true}");
    CHECK(g_pet[1].weight_g == 4500, "Schalter holt kein altes Gewicht ins Profil");
    g_st_ready = false;
    call(HTTP_POST, "/api/weight/check", NULL, "{\"on\":false}");
    CHECK(refused("gespeichert") && health_weight_check(), "nvs2 kaputt: Schalter bleibt, Antwort 400");
    g_st_ready = true;

    // ---------------------------------------------------------------- Milow, December 2026 (board values)
    static const struct { const char *day; int g; } m[] = {
        {"2026-12-05", 7700}, {"2026-12-06", 7700}, {"2026-12-07", 7800}, {"2026-12-08", 8100}, {"2026-12-09", 8100},
        {"2026-12-10", 8100}, {"2026-12-13", 8000}, {"2026-12-14", 7700}, {"2026-12-15", 8000}, {"2026-12-16", 7900},
        {"2026-12-17", 7800}, {"2026-12-18", 7700}, {"2026-12-19", 7600}, {"2026-12-20", 7600}, {"2026-12-21", 8200}};
    bool all = true;
    for (size_t i = 0; i < sizeof m / sizeof m[0]; i++) all &= box(2, m[i].day, m[i].g);
    CHECK(all && sus(2, "2026-12-21"), "Milow: 21.12. (8,2 kg nach 7,6 kg) faellt der Pruefung auf");
    CHECK(sus(2, "2026-12-08"), "Milow: ohne Bereinigung wirkt der 08.12. nach den drei zu leichten Tagen auffaellig");
    CHECK(health_weight_mark(2, D("2026-12-06"), HEALTH_SRC_OFF) && health_weight_mark(2, D("2026-12-07"), HEALTH_SRC_OFF) &&
          health_weight_mark(2, D("2026-12-21"), HEALTH_SRC_OFF) && health_weight_manual(2, at("2026-12-05"), 8300),
          "Milow: 06., 07., 21. verworfen, 05.12. 8,3 kg von Hand");
    int nsus = 0;
    for (size_t i = 0; i < sizeof m / sizeof m[0] - 1; i++) nsus += sus(2, m[i].day);
    CHECK(nsus == 0 && health_last_weight(2, &wd) == 7600 && wd == D("2026-12-20"),
          "Milow bereinigt: kein Tag mehr auffaellig, neuestes Gewicht 7,6 kg vom 20.12.");

    printf(fails ? "%d FEHLER\n" : "alles ok\n", fails);
    return fails ? 1 : 0;
}
