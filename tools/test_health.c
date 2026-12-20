// Host test of main/health.c: local days (midnight, both changes of daylight saving time), extras, medication plans
// (next dose, "due" incl. every other day, end date, several times a day, early dose, 12 h window), litter and
// weight days (aggregation, manual weight wins, ring of 180 days, out-of-order days), persistence after a restart,
// klo.jsonl on the SD card, nvs2 missing; and the HTTP API (main/web_health.c: validation, answers in chunks, weight
// into the profile). Build and run: tools/test_health.sh (argument: a temp folder for the card)
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../main/health.c"
#include "../main/web_health.c"

static int fails;
#define CHECK(c, msg) do { if (c) printf("OK   %s\n", msg); else { printf("FEHL %s\n", msg); fails++; } } while (0)

// ---- nvs2 in memory (store2.h)
typedef struct { char k[16]; unsigned char v[2048]; size_t n; bool used; } blob_t;
static blob_t g_st[32];
static bool g_st_ready = true;
static int g_st_reads;
static blob_t *st_find(const char *k, bool make)
{
    for (int i = 0; i < 32; i++) if (g_st[i].used && !strcmp(g_st[i].k, k)) return &g_st[i];
    if (make) for (int i = 0; i < 32; i++) if (!g_st[i].used) { snprintf(g_st[i].k, sizeof g_st[i].k, "%s", k); g_st[i].used = true; return &g_st[i]; }
    return NULL;
}
bool store2_get(const char *k, void *buf, size_t *len)
{
    g_st_reads++;
    blob_t *b = g_st_ready ? st_find(k, false) : NULL;
    if (!b || *len < b->n) return false;   // like nvs_get_blob: missing, or buffer too small
    memcpy(buf, b->v, b->n);
    *len = b->n;
    return true;
}
bool store2_set(const char *k, const void *buf, size_t len)
{
    if (!g_st_ready || !len || len > sizeof g_st[0].v || strlen(k) > 15) return false;
    blob_t *b = st_find(k, true);
    if (!b) return false;
    memcpy(b->v, buf, len);
    b->n = len;
    return true;
}
bool store2_erase(const char *k)
{
    if (!g_st_ready) return false;
    blob_t *b = st_find(k, false);
    if (b) b->used = false;
    return true;
}
static long st_size(const char *k) { blob_t *b = st_find(k, false); return b ? (long)b->n : -1; }

// ---- SD card (storage.h): a temp folder
static char g_card[200];
static bool g_card_in;
static int g_card_takes, g_card_held;
const char *storage_card_take(int ms) { (void)ms; if (!g_card_in) return NULL; g_card_takes++; g_card_held++; return g_card; }
void storage_card_release(void) { g_card_held--; }
static bool g_synced = true;
bool net_time_synced(void) { return g_synced; }

// ---- the rest of the board for web_health.c: animals, profile, settings, memory watch, web helpers, httpd
static uint8_t g_mask = 0x7;   // animals 1..3 exist, animal 4 does not
bool catinfo_pet_exists(int p) { return p >= 0 && p < 4 && (g_mask >> p & 1); }
static pet_t g_pet[4] = {{.species = PET_CAT, .factor_pct = 100, .weight_g = 4000}};
static int g_profile_sets;
void pets_get(int pet, pet_t *out) { *out = g_pet[pet]; }
static int g_scale_n, g_scale_pet = -1, g_scale_g;   // litter box weight handed to the profile (since 1.9.0)
bool pets_weight_from_scale(int pet, uint16_t g) { g_scale_n++; g_scale_pet = pet; g_scale_g = g; return true; }
bool pets_set_profile(int pet, uint8_t sp, uint16_t w, uint8_t f, uint16_t goal)
{
    if (pet < 0 || pet > 3) return false;
    g_pet[pet] = (pet_t){.species = sp, .factor_pct = f, .weight_g = w, .goal_kcal = goal};
    g_profile_sets++;
    return true;
}
static bool g_med_on = true;
bool settings_med_on(void) { return g_med_on; }
static int g_mw;
void memwatch_begin(mw_act_t a, const char *d) { (void)a; (void)d; g_mw++; }
void memwatch_end(mw_act_t a) { (void)a; g_mw--; }
static bool g_auth = true;   // since 1.12.0: access token (web_auth_ok) - the test switches it off once
static int g_401;
bool web_auth_ok(httpd_req_t *req) { (void)req; return g_auth; }
esp_err_t web_send_401(httpd_req_t *req) { (void)req; g_401++; return ESP_OK; }
esp_err_t web_marked(httpd_req_t *req)   // like web.c (since 1.13.6 shared): token for non-GET, memory watch
{
    esp_err_t (*h)(httpd_req_t *) = (esp_err_t (*)(httpd_req_t *))req->user_ctx;
    if (req->method != HTTP_GET && !web_auth_ok(req)) return web_send_401(req);
    memwatch_begin(MW_WEB, req->uri);
    const esp_err_t r = h(req);
    memwatch_end(MW_WEB);
    return r;
}
cJSON *web_read_json(httpd_req_t *req, size_t max) { return req->body && strlen(req->body) < max ? cJSON_Parse(req->body) : NULL; }
int web_query_int(httpd_req_t *req, const char *key, int def)
{
    const size_t n = strlen(key);
    for (const char *q = req->query; q && *q;) {
        if (!strncmp(q, key, n) && q[n] == '=') return atoi(q + n + 1);
        q = strchr(q, '&');
        if (q) q++;
    }
    return def;
}
int web_query_pet(httpd_req_t *req)
{
    const int p = web_query_int(req, "pet", -1);
    if (p >= 0 && p < 4) return p;
    for (int i = 0; i < 4; i++) if (catinfo_pet_exists(i)) return i;
    return 0;
}
static httpd_uri_t g_uris[12];
static int g_nuris, g_status, g_chunks;
static bool g_done;
static char g_body[24000];
static size_t g_blen;
esp_err_t httpd_register_uri_handler(httpd_handle_t h, const httpd_uri_t *u)
{
    (void)h;
    if (g_nuris >= 12) return ESP_FAIL;
    g_uris[g_nuris++] = *u;
    return ESP_OK;
}
esp_err_t httpd_resp_send_err(httpd_req_t *r, httpd_err_code_t c, const char *m)
{
    (void)r;
    g_status = (int)c;
    g_blen = (size_t)snprintf(g_body, sizeof g_body, "%s", m);
    g_done = true;
    return ESP_OK;
}
esp_err_t httpd_resp_set_type(httpd_req_t *r, const char *t) { (void)r; (void)t; return ESP_OK; }
esp_err_t httpd_resp_set_hdr(httpd_req_t *r, const char *f, const char *v) { (void)r; (void)f; (void)v; return ESP_OK; }
esp_err_t httpd_resp_send_chunk(httpd_req_t *r, const char *b, ssize_t n)
{
    (void)r;
    if (!b) { g_done = true; return ESP_OK; }
    if (g_done || n < 0 || g_blen + (size_t)n >= sizeof g_body) return ESP_FAIL;
    memcpy(g_body + g_blen, b, (size_t)n);
    g_blen += (size_t)n;
    g_body[g_blen] = 0;
    g_chunks++;
    return ESP_OK;
}
static cJSON *g_ans;
static cJSON *call(httpd_method_t m, const char *uri, const char *query, const char *body)   // parsed answer, NULL = error
{
    cJSON_Delete(g_ans);
    g_ans = NULL;
    g_status = 404; g_chunks = 0; g_done = false; g_blen = 0; g_body[0] = 0;
    for (int i = 0; i < g_nuris; i++) {
        if (g_uris[i].method != m || strcmp(g_uris[i].uri, uri)) continue;
        httpd_req_t req = {.uri = uri, .user_ctx = g_uris[i].user_ctx, .query = query, .body = body, .method = (int)m};
        g_status = 200;
        g_uris[i].handler(&req);
        if (g_status == 200 && g_done) g_ans = cJSON_Parse(g_body);
        break;
    }
    return g_ans;
}
static double num(const cJSON *o, const char *k) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsNumber(v) ? v->valuedouble : -999; }
static const char *str(const cJSON *o, const char *k) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(v) ? v->valuestring : "-"; }
static const cJSON *elem(const cJSON *o, const char *k, int i) { return cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(o, k), i); }
static int count(const cJSON *o, const char *k) { return cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(o, k)); }
static bool refused(const char *part)   // HTTP 400 with this text
{
    const bool ok = g_status == 400 && strstr(g_body, part);
    if (!ok) printf("     Antwort %d: %.120s\n", g_status, g_body);
    return ok;
}
static char g_q[600];
static const char *jf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static const char *jf(const char *fmt, ...)   // request body with numbers filled in
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_q, sizeof g_q, fmt, ap);
    va_end(ap);
    return g_q;
}

static int klo_lines(void)
{
    char p[256];
    snprintf(p, sizeof p, "%s/klo.jsonl", g_card);
    FILE *f = fopen(p, "r");
    if (!f) return 0;
    int n = 0, c;
    while ((c = fgetc(f)) != EOF) n += c == '\n';
    fclose(f);
    return n;
}

static void reboot(void)   // RAM state of the module gone, nvs2 stays
{
    memset(s_given, 0x55, sizeof s_given);
    s_has_meds = 0xAA;
    memset(s_days, 0x55, sizeof s_days);
    s_days_n = 77;
    s_days_pet = 0;
    health_init();
}

// local time (mktime) for readable test data; the DST checks below also use fixed UTC values from `date`
static uint32_t at(const char *date, int h, int m) { return health_day_time(health_day_parse(date), h * 60 + m); }
static int D(const char *date) { return health_day_parse(date); }

static health_med_t med(const char *name, int start_day, int end_day, int every, int t0, int t1, int t2, int t3)
{
    health_med_t m;
    memset(&m, 0, sizeof m);
    snprintf(m.name, sizeof m.name, "%s", name);
    snprintf(m.dose, sizeof m.dose, "1/2 Tablette");
    m.times[0] = (uint16_t)t0; m.times[1] = (uint16_t)t1; m.times[2] = (uint16_t)t2; m.times[3] = (uint16_t)t3;
    m.every_days = (uint8_t)every;
    m.active = 1;
    m.start = health_day_time(start_day, 0);
    m.end = end_day < 0 ? 0 : health_day_time(end_day, 0);
    return m;
}
#define NT 0xFFFF
#define HM(h, m) ((h) * 60 + (m))

static bool next_is(int pet, uint32_t now, uint32_t want_next, bool want_due)
{
    bool due = !want_due;
    const uint32_t n = health_med_next_at(pet, now, &due);
    if (n != want_next || due != want_due)
        printf("     jetzt %lu: next %lu (erwartet %lu), due %d (erwartet %d)\n", (unsigned long)now, (unsigned long)n,
               (unsigned long)want_next, due, want_due);
    return n == want_next && due == want_due;
}

static health_day_t g_d[HEALTH_DAYS + 5];
static int days(int pet) { return health_days(pet, g_d, HEALTH_DAYS + 5); }
static health_day_t *find(int pet, int day)
{
    int n = days(pet);
    for (int i = 0; i < n; i++) if (g_d[i].day == day) return &g_d[i];
    return NULL;
}
static int visits(int pet, int day) { health_day_t *d = find(pet, day); return d ? d->visits : -1; }   // -1 = no record

int main(int argc, char **argv)
{
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);   // as net.c sets it (Europe/Berlin)
    tzset();
    setvbuf(stdout, NULL, _IOLBF, 0);   // lines visible also when a broken implementation crashes
    snprintf(g_card, sizeof g_card, "%s", argc > 1 ? argv[1] : "/tmp");
    health_init();

    // ---------------------------------------------------------------- local days
    char s[11];
    CHECK(D("2020-01-01") == 0 && D("2026-12-03") == 2528 && (health_day_str(2528, s), !strcmp(s, "2026-12-03")),
          "Tage seit 2020-01-01: Datum hin und zurueck");
    CHECK(D("2024-02-29") > 0 && D("2026-02-29") < 0 && D("2026-13-01") < 0 && D("2026-1-01") < 0 && D("2019-12-31") < 0 &&
          D("2026-12-03x") < 0 && D("") < 0 && D("2026-12-32") < 0 && D("2026-04-31") < 0, "ungueltige Daten abgelehnt");
    CHECK(health_day_of(1792879800) == D("2026-10-25") && health_day_of(1792968600) == D("2026-10-25") &&
          health_day_of(1792879140) == D("2026-10-24"), "Herbst-Umstellung: 00:10 Sommerzeit und 23:50 Winterzeit am selben Tag");
    CHECK(health_day_of(1774739400) == D("2026-03-29") && health_day_of(1774821000) == D("2026-03-29") &&
          health_day_of(1774823400) == D("2026-03-30"), "Fruehjahrs-Umstellung: 23-Stunden-Tag richtig begrenzt");
    CHECK(health_day_of(1794263400) == D("2026-11-09") && health_day_of(1794267000) == D("2026-11-10"),
          "Mitternacht in Ortszeit (00:30 MEZ ist in UTC noch der Vortag)");
    CHECK(health_day_time(D("2026-03-29"), HM(8, 0)) == 1774764000u && health_day_time(D("2026-03-28"), HM(8, 0)) == 1774681200u,
          "08:00 Ortszeit vor und nach der Umstellung");
    CHECK(health_day_of(1000) < 0 && health_day_of(1577836800u - 20 * 3600) < 0, "Uhr vor 2020 (nicht gestellt): kein Tag");

    // ---------------------------------------------------------------- extras
    health_extra_t ex[HEALTH_EXTRAS], got[HEALTH_EXTRAS];
    memset(ex, 0, sizeof ex);
    snprintf(ex[0].name, sizeof ex[0].name, "Gelenkpulver");
    ex[0].amount10 = 15; ex[0].unit = HU_G;
    snprintf(ex[0].note, sizeof ex[0].note, "500 mg Glucosamin je g");
    snprintf(ex[1].name, sizeof ex[1].name, "Vitamin B12 \xc2\xb5");
    ex[1].amount10 = 2500; ex[1].unit = HU_UG;
    uint32_t v = health_extras_version();
    CHECK(health_extras_set(0, ex, 2) && health_extras_version() != v, "Zusaetze gespeichert, Version geaendert");
    CHECK(health_extras_get(0, got) == 2 && !memcmp(&got[0], &ex[0], sizeof ex[0]) && !memcmp(&got[1], &ex[1], sizeof ex[1]) &&
          !got[2].name[0], "Zusaetze gelesen wie gespeichert (UTF-8, Notiz, Einheit)");
    CHECK(health_extras_get(1, got) == 0 && st_size("hx0") == 2 * 60, "anderes Tier leer; nvs2 hx0 = 2 Eintraege zu 60 Byte");
    health_extra_t wrong = ex[0];
    memset(wrong.name, 'A', sizeof wrong.name);   // 24 bytes without NUL
    CHECK(!health_extras_set(0, &wrong, 1), "Name ohne Platz fuer NUL (24 Byte) abgelehnt");
    wrong = ex[0]; memset(wrong.name, 'A', 23); wrong.name[23] = 0;
    CHECK(health_extras_set(1, &wrong, 1) && health_extras_get(1, got) == 1 && strlen(got[0].name) == 23, "Name mit 23 Byte angenommen");
    wrong = ex[0]; wrong.name[0] = 0;
    CHECK(!health_extras_set(0, &wrong, 1), "leerer Name abgelehnt");
    wrong = ex[0]; wrong.unit = HU_N;
    CHECK(!health_extras_set(0, &wrong, 1), "unbekannte Einheit abgelehnt");
    wrong = ex[0]; wrong.note[3] = '\n';
    CHECK(!health_extras_set(0, &wrong, 1), "Steuerzeichen in der Notiz abgelehnt");
    wrong = ex[0]; memset(wrong.note, 'n', sizeof wrong.note);
    CHECK(!health_extras_set(0, &wrong, 1), "Notiz ohne NUL (32 Byte) abgelehnt");
    health_extra_t seven[7];
    for (int i = 0; i < 7; i++) seven[i] = ex[0];
    CHECK(!health_extras_set(0, seven, 7) && health_extras_set(2, seven, 6) && health_extras_get(2, got) == 6, "hoechstens 6 Zusaetze");
    CHECK(health_extras_get(0, got) == 2 && !strcmp(got[0].name, "Gelenkpulver"), "nach Ablehnungen: Liste unveraendert");
    CHECK(health_extras_set(2, NULL, 0) && health_extras_get(2, got) == 0 && st_size("hx2") < 0, "leere Liste: Schluessel geloescht");
    CHECK(!health_extras_set(4, ex, 1) && !health_extras_set(-1, ex, 1) && health_extras_get(4, got) == 0, "Tier 5 / -1 abgelehnt");

    // ---------------------------------------------------------------- medication plans
    const int X = D("2026-11-10");
    health_med_t m[HEALTH_MEDS], mg[HEALTH_MEDS];
    // animal 1: 08:00 and 20:00 daily from X (times given unsorted, with a duplicate)
    m[0] = med("Prednisolon", X, -1, 1, HM(20, 0), HM(8, 0), NT, HM(8, 0));
    v = health_med_version();
    CHECK(health_meds_set(0, m, 1) && health_med_version() != v, "Plan gespeichert, Version geaendert");
    CHECK(health_meds_get(0, mg) == 1 && mg[0].times[0] == HM(8, 0) && mg[0].times[1] == HM(20, 0) && mg[0].times[2] == NT &&
          mg[0].times[3] == NT && !strcmp(mg[0].dose, "1/2 Tablette"), "Uhrzeiten sortiert, doppelte entfernt");
    CHECK(next_is(0, at("2026-11-10", 7, 0), at("2026-11-10", 8, 0), false), "vor der ersten Gabe: naechste 08:00, nichts faellig");
    CHECK(next_is(0, at("2026-11-09", 21, 0), at("2026-11-10", 8, 0), false), "vor dem Beginn: naechste am ersten Tag, nichts faellig");
    CHECK(next_is(0, at("2026-11-10", 9, 0), at("2026-11-10", 20, 0), true), "09:00 ohne Gabe: 08:00 faellig, naechste 20:00");
    v = health_med_version();
    health_med_given(0, at("2026-11-10", 9, 5));
    CHECK(health_med_version() != v && health_med_given_last(0) == at("2026-11-10", 9, 5), "Gabe notiert: Version geaendert");
    CHECK(next_is(0, at("2026-11-10", 9, 10), at("2026-11-10", 20, 0), false), "nach der Gabe: nicht mehr faellig");
    CHECK(next_is(0, at("2026-11-10", 20, 30), at("2026-11-11", 8, 0), true), "20:30: Abendgabe faellig, naechste morgen 08:00");
    health_med_given(0, at("2026-11-10", 9, 0));   // an older dose noted later changes nothing
    CHECK(health_med_given_last(0) == at("2026-11-10", 9, 5), "aeltere Gabe nachgetragen: neueste bleibt");
    health_med_given(0, at("2026-11-11", 7, 30));   // up to 1 h early counts for 08:00
    CHECK(next_is(0, at("2026-11-11", 8, 30), at("2026-11-11", 20, 0), false), "Gabe 30 min vor 08:00 zaehlt fuer 08:00");
    health_med_given(0, at("2026-11-12", 6, 30));   // 1.5 h early: does not
    CHECK(next_is(0, at("2026-11-12", 8, 30), at("2026-11-12", 20, 0), true), "Gabe 90 min vor 08:00 zaehlt nicht");
    const uint32_t last = health_med_given_last(0);   // since 1.13.6: a dose a month ahead (wrong phone clock) would
    health_med_given(0, (uint32_t)time(NULL) + 30 * 86400u);   // be the newest for good - nothing due ever again
    CHECK(health_med_given_last(0) == last, "Gabe in der Zukunft (Uhr falsch) abgelehnt");

    // animal 2: once a day at 08:00 - the 12 h window
    m[0] = med("Thyreostatikum", X, -1, 1, HM(8, 0), NT, NT, NT);
    health_meds_set(1, m, 1);
    CHECK(next_is(1, at("2026-11-10", 19, 59), at("2026-11-11", 8, 0), true), "11 h 59 min nach 08:00: noch faellig");
    CHECK(next_is(1, at("2026-11-10", 20, 1), at("2026-11-11", 8, 0), false), "nach 12 h: nicht mehr faellig");
    CHECK(next_is(1, at("2026-11-11", 8, 0), at("2026-11-12", 8, 0), true), "genau zur Zeit: faellig, naechste morgen");

    // animal 3: every other day, end date, start in the future, inactive
    m[0] = med("Antibiotikum", X, -1, 2, HM(8, 0), NT, NT, NT);
    health_meds_set(2, m, 1);
    CHECK(next_is(2, at("2026-11-10", 9, 0), at("2026-11-12", 8, 0), true), "jeden 2. Tag: nach der Gabe am Tag 1 kommt Tag 3");
    CHECK(next_is(2, at("2026-11-11", 9, 0), at("2026-11-12", 8, 0), false), "jeden 2. Tag: am Tag dazwischen nichts faellig");
    CHECK(next_is(2, at("2026-11-12", 8, 30), at("2026-11-14", 8, 0), true), "jeden 2. Tag: Tag 3 faellig");
    CHECK(next_is(2, at("2026-12-24", 7, 0), at("2026-12-24", 8, 0), false), "jeden 2. Tag: nach 44 Tagen wieder ein Gabetag");
    m[0] = med("Antibiotikum", X, X + 1, 1, HM(8, 0), HM(20, 0), NT, NT);
    health_meds_set(2, m, 1);
    CHECK(next_is(2, at("2026-11-11", 9, 0), at("2026-11-11", 20, 0), true), "Ende morgen: letzte Gabe am Endtag 20:00");
    CHECK(next_is(2, at("2026-11-11", 21, 0), 0, true), "nach der letzten Gabe: keine naechste, letzte faellig");
    CHECK(next_is(2, at("2026-11-12", 9, 0), 0, false), "Tag nach dem Ende: nichts mehr");
    m[0] = med("Wurmkur", X + 5, -1, 30, HM(18, 0), NT, NT, NT);
    health_meds_set(2, m, 1);
    CHECK(next_is(2, at("2026-11-10", 9, 0), at("2026-11-15", 18, 0), false), "Beginn in 5 Tagen: erste Gabe dann");
    m[0].active = 0;
    health_meds_set(2, m, 1);
    const int reads = g_st_reads;
    CHECK(next_is(2, at("2026-11-15", 19, 0), 0, false) && g_st_reads == reads, "Plan aus: keine Gabe, nvs2 nicht gelesen");

    // animal 4: two plans, different rhythm; and over the change to summer time
    m[0] = med("Morgens", X, -1, 1, HM(8, 0), NT, NT, NT);
    m[1] = med("Mittags", X + 1, -1, 3, HM(12, 0), NT, NT, NT);
    health_meds_set(3, m, 2);
    CHECK(next_is(3, at("2026-11-10", 13, 0), at("2026-11-11", 8, 0), true), "zwei Plaene: 08:00 des einen zuerst");
    CHECK(next_is(3, at("2026-11-11", 9, 0), at("2026-11-11", 12, 0), true), "zwei Plaene: dann 12:00 des anderen");
    CHECK(next_is(3, at("2026-11-12", 7, 0), at("2026-11-12", 8, 0), false), "zwei Plaene: 12:00 von gestern nach 19 h verfallen");
    m[0] = med("Morgens", D("2026-03-01"), -1, 1, HM(8, 0), NT, NT, NT);
    health_meds_set(3, m, 1);
    CHECK(next_is(3, 1774728000u, 1774764000u, false), "Sa 21:00 MEZ -> So 08:00 MESZ (06:00 UTC)");

    // validation
    health_med_t mb = med("X", X, -1, 1, HM(8, 0), NT, NT, NT), ms[7];
    health_meds_get(3, mg);
    mb.name[0] = 0;
    CHECK(!health_meds_set(3, &mb, 1), "Plan ohne Name abgelehnt");
    mb = med("X", X, -1, 1, NT, NT, NT, NT);
    CHECK(!health_meds_set(3, &mb, 1), "Plan ohne Uhrzeit abgelehnt");
    mb = med("X", X, -1, 1, 1440, NT, NT, NT);
    CHECK(!health_meds_set(3, &mb, 1), "Uhrzeit 24:00 abgelehnt");
    mb = med("X", X, -1, 0, HM(8, 0), NT, NT, NT);
    CHECK(!health_meds_set(3, &mb, 1), "every_days 0 abgelehnt");
    mb = med("X", X, X - 1, 1, HM(8, 0), NT, NT, NT);
    CHECK(!health_meds_set(3, &mb, 1), "Ende vor Beginn abgelehnt");
    mb = med("X", X, X, 1, HM(8, 0), NT, NT, NT);
    CHECK(health_meds_set(2, &mb, 1), "Ende = Beginn (ein Tag) angenommen");
    mb = med("X", X, -1, 1, HM(8, 0), NT, NT, NT); mb.start = 0;
    CHECK(!health_meds_set(3, &mb, 1), "Beginn vor 2020 abgelehnt");
    mb = med("X", X, -1, 1, HM(8, 0), NT, NT, NT); mb.active = 2;
    CHECK(!health_meds_set(3, &mb, 1), "active 2 abgelehnt");
    mb = med("X", X, -1, 1, HM(8, 0), NT, NT, NT); memset(mb.dose, 'd', sizeof mb.dose);
    CHECK(!health_meds_set(3, &mb, 1), "Dosis ohne NUL abgelehnt");
    for (int i = 0; i < 7; i++) ms[i] = med("X", X, -1, 1, HM(8, 0), NT, NT, NT);
    CHECK(!health_meds_set(3, ms, 7), "7 Plaene abgelehnt");
    health_med_t now_m[HEALTH_MEDS];
    CHECK(health_meds_get(3, now_m) == 1 && !memcmp(now_m, mg, sizeof now_m[0]), "nach Ablehnungen: Plaene unveraendert");
    // with the real clock: next is within the next day
    m[0] = med("Uhr", D("2026-01-01"), -1, 1, HM(0, 0), HM(6, 0), HM(12, 0), HM(18, 0));
    health_meds_set(2, m, 1);
    bool due;
    const uint32_t nx = health_med_next(2, &due), tnow = (uint32_t)time(NULL);
    CHECK(nx > tnow && nx <= tnow + 6 * 3600 + 3600, "health_med_next mit der echten Uhr: naechste in hoechstens 6 h");

    // ---------------------------------------------------------------- litter days (animal 1)
    v = health_litter_version();
    CHECK(health_litter_visit(0, 1794263400, 4900, 60, 1) && health_litter_visit(0, 1794267000, 4850, 45, 2) &&
          health_litter_version() != v, "zwei Besuche um Mitternacht (23:30 und 00:30 MEZ)");
    CHECK(days(0) == 2 && g_d[0].day == D("2026-11-10") && g_d[1].day == D("2026-11-09") && g_d[0].feces == 1 &&
          g_d[0].urine == 0 && g_d[1].urine == 1 && g_d[0].weight_g == 4850 && g_d[1].weight_g == 4900,
          "zwei Ortstage, neueste zuerst (in UTC waere es derselbe Tag)");
    health_litter_visit(0, at("2026-11-10", 12, 0), 4800, 30, 3);
    health_litter_visit(0, at("2026-11-10", 13, 0), 0, 20, 0);
    health_litter_visit(0, at("2026-11-10", 14, 0), 4950, 25, 1);
    health_day_t *d = find(0, D("2026-11-10"));
    CHECK(d && d->visits == 4 && d->urine == 2 && d->feces == 2 && d->secs == 120 && d->weight_g == 4800 && d->src == 1,
          "Tag: Besuche, Urin/Kot nach Art, Sekunden summiert, niedrigstes Gewicht der Box");
    health_litter_visit(0, 1792879800, 4700, 10, 1);   // 2026-10-25 00:10 CEST
    health_litter_visit(0, 1792968600, 4710, 10, 2);   // 2026-10-25 23:50 CET
    health_litter_visit(0, 1792879140, 4720, 10, 1);   // 2026-10-24 23:59 CEST
    d = find(0, D("2026-10-25"));
    CHECK(d && d->visits == 2 && d->urine == 1 && d->feces == 1 && visits(0, D("2026-10-24")) == 1,
          "Herbst-Umstellung: 25-Stunden-Tag ist ein Tag");
    health_litter_visit(0, 1774739400, 4600, 10, 1);   // 2026-03-29 00:10 CET
    health_litter_visit(0, 1774821000, 4600, 10, 1);   // 2026-03-29 23:50 CEST
    health_litter_visit(0, 1774823400, 4600, 10, 1);   // 2026-03-30 00:30 CEST
    CHECK(visits(0, D("2026-03-29")) == 2 && visits(0, D("2026-03-30")) == 1,
          "Fruehjahrs-Umstellung: 23-Stunden-Tag ist ein Tag");
    health_litter_visit(0, at("2026-11-01", 9, 0), 0, 5, 0);   // older day after newer ones
    int n = days(0);
    bool sorted = true;
    for (int i = 1; i < n; i++) sorted = sorted && g_d[i - 1].day > g_d[i].day;
    CHECK(n == 7 && sorted && visits(0, D("2026-11-01")) == 1,
          "nachgereichter aelterer Tag eingeordnet, Liste bleibt absteigend");
    CHECK(!health_litter_visit(0, at("2026-11-10", 9, 0), 0, 0, 4) && !health_litter_visit(0, 0, 0, 0, 0) &&
          !health_litter_visit(4, at("2026-11-10", 9, 0), 0, 0, 0) &&
          !health_litter_visit(0, (uint32_t)time(NULL) + 2 * 86400, 0, 0, 0) && days(0) == 7,
          "ungueltige Art, Zeit 0, Tier 5, Zeit in der Zukunft abgelehnt");
    for (int i = 0; i < 300; i++) health_litter_visit(0, at("2026-11-02", 10, 0), 0, 300, 3);
    d = find(0, D("2026-11-02"));
    CHECK(d && d->visits == 255 && d->urine == 255 && d->secs == 65535, "Zaehler bleiben am Hoechstwert stehen");

    // ---------------------------------------------------------------- weight by hand wins (animal 3)
    health_litter_visit(2, at("2026-11-20", 8, 0), 4800, 0, 0);
    CHECK(health_weight_manual(2, at("2026-11-20", 18, 0), 4700) && (d = find(2, D("2026-11-20"))) && d->weight_g == 4700 &&
          d->src == 3, "Gewicht von Hand ersetzt das der Box (src 3)");
    health_litter_visit(2, at("2026-11-20", 19, 0), 4600, 0, 0);
    CHECK((d = find(2, D("2026-11-20"))) && d->weight_g == 4700 && d->visits == 2, "spaeterer, leichterer Wert der Box aendert nichts");
    CHECK(health_weight_manual(2, at("2026-11-20", 20, 0), 4750) && (d = find(2, D("2026-11-20"))) && d->weight_g == 4750,
          "zweite Eingabe am selben Tag: die letzte zaehlt");
    CHECK(health_weight_manual(2, at("2026-11-21", 8, 0), 4760) && (d = find(2, D("2026-11-21"))) && d->src == 2 && !d->visits,
          "nur von Hand: src 2, keine Besuche");
    health_litter_visit(2, at("2026-11-22", 8, 0), 0, 10, 1);
    uint16_t wd;
    CHECK(health_last_weight(2, &wd) == 4760 && wd == D("2026-11-21"), "letztes Gewicht: neuester Tag mit Gewicht");
    CHECK(!health_weight_manual(2, at("2026-11-20", 8, 0), 0) && !health_weight_manual(2, at("2026-11-20", 8, 0), 65001),
          "Gewicht 0 und ueber 65000 g abgelehnt");

    // ---------------------------------------------------------------- ring of 180 days (animal 2)
    const int R0 = D("2026-03-01");
    bool all = true;
    for (int i = 0; i <= HEALTH_DAYS; i++) all = all && health_litter_visit(1, health_day_time(R0 + i, 12 * 60), 4000, 1, 0);
    n = days(1);
    CHECK(all && n == HEALTH_DAYS && g_d[0].day == R0 + HEALTH_DAYS && g_d[HEALTH_DAYS - 1].day == R0 + 1 && !find(1, R0),
          "181 Tage: der aelteste faellt weg, 180 bleiben");
    CHECK(st_size("hl1") == HEALTH_DAYS * 10, "nvs2 hl1: 180 Tage zu 10 Byte");
    CHECK(!health_litter_visit(1, health_day_time(R0, 12 * 60), 4000, 1, 0) && days(1) == HEALTH_DAYS && !find(1, R0),
          "Liste voll: Besuch an einem Tag vor allen gespeicherten abgelehnt");
    CHECK(health_litter_visit(1, health_day_time(R0 + 50, 13 * 60), 0, 1, 0) && visits(1, R0 + 50) == 2 && days(1) == HEALTH_DAYS,
          "Liste voll: Besuch an einem vorhandenen Tag zaehlt dazu");
    health_day_t part[20];
    CHECK(health_days_from(1, 170, part, 20) == 10 && part[0].day == g_d[170].day && health_days_from(1, 180, part, 20) == 0 &&
          health_days(1, part, 3) == 3 && part[2].day == R0 + HEALTH_DAYS - 2, "Lesen in Stuecken (skip/max)");

    // ---------------------------------------------------------------- restart
    health_day_t before[HEALTH_DAYS];
    const int nb = health_days(0, before, HEALTH_DAYS);
    reboot();
    CHECK(health_days(0, g_d, HEALTH_DAYS) == nb && !memcmp(g_d, before, sizeof before[0] * (size_t)nb), "nach Neustart: Klo-Tage gleich");
    CHECK(health_extras_get(0, got) == 2 && !memcmp(&got[0], &ex[0], sizeof ex[0]), "nach Neustart: Zusaetze gleich");
    CHECK(health_med_given_last(0) == at("2026-11-12", 6, 30) && next_is(0, at("2026-11-12", 8, 30), at("2026-11-12", 20, 0), true) &&
          next_is(3, 1774728000u, 1774764000u, false) && next_is(2, at("2026-11-15", 19, 0), at("2026-11-16", 0, 0), true),
          "nach Neustart: Plaene und letzte Gabe gleich");
    CHECK(next_is(1, at("2026-11-10", 20, 1), at("2026-11-11", 8, 0), false) && s_has_meds == 0xF, "nach Neustart: Plan-Merker neu gelesen");

    // ---------------------------------------------------------------- SD card: klo.jsonl (animal 4)
    g_card_in = true;
    CHECK(health_litter_visit(3, at("2026-11-20", 7, 0), 5100, 42, 1) && health_litter_visit(3, at("2026-11-20", 9, 0), 0, 30, 3) &&
          health_litter_visit(3, at("2026-11-21", 7, 0), 5050, 0, 0), "drei Besuche mit Karte");
    CHECK(klo_lines() == 3 && g_card_takes == 3 && g_card_held == 0, "klo.jsonl: drei Zeilen, Karte jedes Mal freigegeben");
    char p[256], line[160];
    snprintf(p, sizeof p, "%s/klo.jsonl", g_card);
    FILE *f = fopen(p, "r");
    unsigned long t1 = 0;
    int pet = -1;
    unsigned w = 0, sec = 0;
    char kind[16] = "";
    bool l1 = f && fgets(line, sizeof line, f) &&
              sscanf(line, "{\"t\":%lu,\"pet\":%d,\"weight_g\":%u,\"secs\":%u,\"kind\":%15[^}]}", &t1, &pet, &w, &sec, kind) == 5;
    CHECK(l1 && t1 == at("2026-11-20", 7, 0) && pet == 3 && w == 5100 && sec == 42 && !strcmp(kind, "\"urine\""),
          "Zeile 1: {t, pet, weight_g, secs, kind:\"urine\"}");
    bool l2 = fgets(line, sizeof line, f) && strstr(line, "\"kind\":\"both\"}") && fgets(line, sizeof line, f) &&
              strstr(line, "\"weight_g\":5050") && strstr(line, "\"kind\":null}\n");
    CHECK(l2, "Zeile 2 kind both, Zeile 3 Art unbekannt = null");
    if (f) fclose(f);
    CHECK(!health_litter_visit(3, at("2026-11-21", 8, 0), 0, 0, 7) && klo_lines() == 3, "ungueltiger Besuch: keine Zeile");
    g_card_in = false;
    CHECK(health_litter_visit(3, at("2026-11-21", 8, 0), 5000, 10, 2) && klo_lines() == 3 && visits(3, D("2026-11-21")) == 2 &&
          g_card_held == 0, "ohne Karte: Besuch gezaehlt, keine Zeile, kein Absturz");

    // ---------------------------------------------------------------- nvs2 not usable
    g_st_ready = false;
    CHECK(!health_litter_visit(3, at("2026-11-22", 8, 0), 5000, 10, 2) && !health_extras_set(3, ex, 1) && !health_meds_set(3, m, 1) &&
          health_extras_get(0, got) == 0, "nvs2 nicht bereit: Schreiben scheitert, kein Absturz");
    g_st_ready = true;
    CHECK(!find(3, D("2026-11-22")) && visits(3, D("2026-11-21")) == 2, "danach: nichts Halbes im Speicher, alte Tage da");

    // ---------------------------------------------------------------- animal deleted
    health_clear(0);
    CHECK(days(0) == 0 && health_extras_get(0, got) == 0 && health_meds_get(0, mg) == 0 && !health_med_given_last(0) &&
          next_is(0, at("2026-11-12", 8, 30), 0, false) && st_size("hl0") < 0 && st_size("hx0") < 0 && st_size("hm0") < 0 &&
          st_size("hg0") < 0, "Tier geloescht: alle Gesundheitsdaten weg");
    CHECK(days(1) == HEALTH_DAYS && health_extras_get(1, got) == 1, "andere Tiere unberuehrt");

    // ---------------------------------------------------------------- HTTP API (web_health.c)
    web_health_register(NULL);
    CHECK(g_nuris == 8, "web: 8 Adressen angemeldet (mit /api/meds/given)");
    cJSON *a = call(HTTP_GET, "/api/extras", "pet=1", NULL);
    CHECK(a && num(a, "pet") == 1 && num(a, "v") > 0 && count(a, "extras") == 1 && strlen(str(elem(a, "extras", 0), "name")) == 23 &&
          num(elem(a, "extras", 0), "amount") == 1.5 && !strcmp(str(elem(a, "extras", 0), "unit"), "g") &&
          !strcmp(str(elem(a, "extras", 0), "note"), "500 mg Glucosamin je g"), "web: GET /api/extras");
    const char *ex_body = "{\"extras\":[{\"name\":\"Pulver \\\"Gelenk\\\" \\\\ 1\",\"amount\":2,\"unit\":\"St\xc3\xbc" "ck\",\"note\":\"\"},"
                          "{\"name\":\"B12\",\"amount\":0.5,\"unit\":\"ug\",\"note\":\"x\"}]}";
    a = call(HTTP_POST, "/api/extras", "pet=0", ex_body);
    CHECK(a && count(a, "extras") == 2 && !strcmp(str(elem(a, "extras", 0), "name"), "Pulver \"Gelenk\" \\ 1") &&
          num(elem(a, "extras", 0), "amount") == 2 && !strcmp(str(elem(a, "extras", 0), "unit"), "St\xc3\xbc" "ck") &&
          num(elem(a, "extras", 1), "amount") == 0.5 && !strcmp(str(elem(a, "extras", 1), "unit"), "\xc2\xb5g"),
          "web: POST /api/extras, Anfuehrungszeichen/Backslash maskiert, ug -> \xc2\xb5g");
    CHECK(!call(HTTP_POST, "/api/extras", "pet=0", "{\"extras\":[{\"name\":\"a\",\"amount\":1,\"unit\":\"kg\"}]}") && refused("Einheit") &&
          !call(HTTP_POST, "/api/extras", "pet=0", "{\"extras\":[{\"name\":\"a\",\"amount\":-1,\"unit\":\"g\"}]}") && refused("Menge") &&
          !call(HTTP_POST, "/api/extras", "pet=0", "{\"extras\":[{\"name\":\"123456789012345678901234\",\"amount\":1,\"unit\":\"g\"}]}") && refused("Name") &&
          !call(HTTP_POST, "/api/extras", "pet=0", "{\"extras\":[{\"name\":\"a\",\"amount\":1,\"unit\":\"g\",\"note\":\"12345678901234567890123456789012\"}]}") && refused("Notiz") &&
          !call(HTTP_POST, "/api/extras", "pet=0", "{\"extras\":[{},{},{},{},{},{},{}]}") && refused("hoechstens 6") &&
          !call(HTTP_POST, "/api/extras", "pet=0", "{\"extras\":{}}") && refused("Liste") &&
          !call(HTTP_POST, "/api/extras", "pet=3", "{\"extras\":[]}") && refused("Tier unbekannt") &&
          !call(HTTP_POST, "/api/extras", "pet=0", "{") && refused("JSON"), "web: Zusaetze pruefen (Einheit, Menge, Name, Notiz, Anzahl, Tier, JSON)");
    CHECK((a = call(HTTP_GET, "/api/extras", "pet=0", NULL)) && count(a, "extras") == 2 && (a = call(HTTP_GET, "/api/extras", "pet=2", NULL)) &&
          count(a, "extras") == 0, "web: nach Ablehnungen unveraendert; leere Liste []");

    a = call(HTTP_POST, "/api/meds", "pet=0", "{\"meds\":[{\"name\":\"Prednisolon\",\"dose\":\"1/2 Tablette\",\"times\":[\"20:00\",\"8:00\"],"
                                             "\"every_days\":1,\"active\":true,\"start\":\"2026-11-10\",\"end\":null}]}");
    const cJSON *m0 = a ? elem(a, "meds", 0) : NULL;
    CHECK(m0 && !strcmp(str(m0, "name"), "Prednisolon") && !strcmp(str(m0, "dose"), "1/2 Tablette") && count(m0, "times") == 2 &&
          !strcmp(cJSON_GetArrayItem(cJSON_GetObjectItem(m0, "times"), 0)->valuestring, "08:00") &&
          !strcmp(cJSON_GetArrayItem(cJSON_GetObjectItem(m0, "times"), 1)->valuestring, "20:00") && num(m0, "every_days") == 1 &&
          cJSON_IsTrue(cJSON_GetObjectItem(m0, "active")) && !strcmp(str(m0, "start"), "2026-11-10") && cJSON_IsNull(cJSON_GetObjectItem(m0, "end")) &&
          cJSON_IsTrue(cJSON_GetObjectItem(a, "med_on")) && cJSON_IsBool(cJSON_GetObjectItem(a, "due")) && num(a, "next") > (double)time(NULL),
          "web: POST /api/meds: Zeiten sortiert, Datum, Ende null, med_on/next/due");
    char today[11];
    health_day_str(health_day_of((uint32_t)time(NULL)), today);
    g_med_on = false;
    a = call(HTTP_POST, "/api/meds", "pet=0", "{\"meds\":[{\"name\":\"Wurmkur\",\"times\":[\"18:30\"],\"every_days\":90,\"end\":\"\"}]}");
    m0 = a ? elem(a, "meds", 0) : NULL;
    CHECK(m0 && !strcmp(str(m0, "start"), today) && cJSON_IsNull(cJSON_GetObjectItem(m0, "end")) && num(m0, "every_days") == 90 &&
          !strcmp(str(m0, "dose"), "") && cJSON_IsTrue(cJSON_GetObjectItem(m0, "active")) && cJSON_IsFalse(cJSON_GetObjectItem(a, "med_on")),
          "web: ohne Beginn = heute, Ende \"\" = offen, active vorgegeben, med_on aus");
    g_med_on = true;
    const char *mt = "{\"meds\":[{\"name\":\"X\",\"times\":[%s],\"every_days\":%s,\"start\":\"%s\",\"end\":\"%s\",\"active\":%s}]}";
    CHECK(!call(HTTP_POST, "/api/meds", "pet=0", jf(mt, "\"24:00\"", "1", "2026-11-10", "", "true")) && refused("Uhrzeit") &&
          !call(HTTP_POST, "/api/meds", "pet=0", jf(mt, "\"8:60\"", "1", "2026-11-10", "", "true")) && refused("Uhrzeit") &&
          !call(HTTP_POST, "/api/meds", "pet=0", jf(mt, "", "1", "2026-11-10", "", "true")) && refused("1 bis 4") &&
          !call(HTTP_POST, "/api/meds", "pet=0", jf(mt, "\"1:00\",\"2:00\",\"3:00\",\"4:00\",\"5:00\"", "1", "2026-11-10", "", "true")) && refused("1 bis 4") &&
          !call(HTTP_POST, "/api/meds", "pet=0", jf(mt, "\"08:00\"", "1.5", "2026-11-10", "", "true")) && refused("every_days") &&
          !call(HTTP_POST, "/api/meds", "pet=0", jf(mt, "\"08:00\"", "0", "2026-11-10", "", "true")) && refused("every_days") &&
          !call(HTTP_POST, "/api/meds", "pet=0", jf(mt, "\"08:00\"", "1", "2026-02-30", "", "true")) && refused("Beginn") &&
          !call(HTTP_POST, "/api/meds", "pet=0", jf(mt, "\"08:00\"", "1", "2026-11-10", "2026-11-09", "true")) && refused("Ende vor Beginn") &&
          !call(HTTP_POST, "/api/meds", "pet=0", jf(mt, "\"08:00\"", "1", "2026-11-10", "11.12.2026", "true")) && refused("Ende") &&
          !call(HTTP_POST, "/api/meds", "pet=0", jf(mt, "\"08:00\"", "1", "2026-11-10", "", "\"ja\"")) && refused("active") &&
          !call(HTTP_POST, "/api/meds", "pet=0", "{\"meds\":[{\"times\":[\"08:00\"]}]}") && refused("Name") &&
          !call(HTTP_POST, "/api/meds", "pet=0", "{\"meds\":[{},{},{},{},{},{},{}]}") && refused("hoechstens 6"),
          "web: Plaene pruefen (Uhrzeit, Anzahl, every_days, Datum, Ende, active, Name)");
    g_synced = false;
    CHECK(!call(HTTP_POST, "/api/meds", "pet=0", "{\"meds\":[{\"name\":\"X\",\"times\":[\"08:00\"]}]}") && refused("Uhr nicht gestellt"),
          "web: Uhr nicht gestellt und kein Beginn: abgelehnt");
    g_synced = true;
    CHECK((a = call(HTTP_GET, "/api/meds", "pet=0", NULL)) && count(a, "meds") == 1 && !strcmp(str(elem(a, "meds", 0), "name"), "Wurmkur"),
          "web: nach Ablehnungen unveraendert");

    a = call(HTTP_GET, "/api/litter", "pet=1", NULL);
    const cJSON *d0 = a ? elem(a, "days", 0) : NULL, *dl = a ? elem(a, "days", HEALTH_DAYS - 1) : NULL;
    CHECK(a && count(a, "days") == HEALTH_DAYS && g_chunks > 10 && g_done && !strcmp(str(d0, "day"), "2026-08-28") &&
          !strcmp(str(dl, "day"), "2026-03-02") && num(d0, "weight_g") == 4000 && num(d0, "visits") == 1 && num(d0, "src") == 1 &&
          num(d0, "secs") == 1 && num(d0, "urine") == 0 && num(d0, "feces") == 0, "web: GET /api/litter: 180 Tage in Stuecken, neueste zuerst");
    a = call(HTTP_POST, "/api/litter", NULL, jf("{\"pet\":0,\"t\":%lu,\"weight_kg\":4.9,\"secs\":30,\"kind\":\"both\"}", (unsigned long)at("2026-11-20", 7, 0)));
    d0 = a ? elem(a, "days", 0) : NULL;
    CHECK(d0 && count(a, "days") == 1 && !strcmp(str(d0, "day"), "2026-11-20") && num(d0, "weight_g") == 4900 && num(d0, "urine") == 1 &&
          num(d0, "feces") == 1 && num(d0, "secs") == 30 && num(d0, "src") == 1, "web: POST /api/litter mit weight_kg und kind both");
    {   // since 1.12.0: with the access token on and no token sent, a change is refused (401), reading still works
        g_auth = false;
        const int before = g_401;
        const cJSON *r = call(HTTP_POST, "/api/litter", NULL, jf("{\"pet\":0,\"weight_g\":4000}"));
        const cJSON *g2 = call(HTTP_GET, "/api/litter", "pet=0", NULL);
        CHECK(!r && g_401 == before + 1 && g2, "Zugangsschutz: POST ohne Schluessel 401, GET geht");
        g_auth = true;
    }
    CHECK(g_scale_n == 0, "alter Klo-Besuch (2026-11-20): Gewicht geht nicht ins Profil");
    a = call(HTTP_POST, "/api/litter", NULL, jf("{\"pet\":2,\"t\":%lu,\"weight_g\":4600}", (unsigned long)time(NULL) - 60));
    CHECK(a && g_scale_n == 1 && g_scale_pet == 2 && g_scale_g == 4600, "frischer Klo-Besuch: 4600 g an das Profil von Tier 3 (1.9.0)");
    CHECK(health_weight_manual(2, (uint32_t)time(NULL) - 30, 4500), "Gewicht von Hand am selben Tag");
    a = call(HTTP_POST, "/api/litter", NULL, jf("{\"pet\":2,\"t\":%lu,\"weight_g\":4400}", (unsigned long)time(NULL) - 20));
    CHECK(a && g_scale_n == 2 && g_scale_g == 0, "Tag mit Gewicht von Hand: kein Klo-Gewicht fuers Profil (0)");
    {   // 1.10.3: a late weight ({"visit": false}) counts no visit
        const uint32_t tl = at("2026-11-21", 7, 0);
        a = call(HTTP_POST, "/api/litter", NULL, jf("{\"pet\":0,\"t\":%lu,\"weight_g\":5100}", (unsigned long)tl));
        const cJSON *d1 = a ? elem(a, "days", 0) : NULL;
        const int v1 = d1 ? (int)num(d1, "visits") : -1;
        a = call(HTTP_POST, "/api/litter", NULL, jf("{\"pet\":0,\"t\":%lu,\"weight_g\":4950,\"visit\":false}", (unsigned long)tl + 300));
        d1 = a ? elem(a, "days", 0) : NULL;
        CHECK(d1 && v1 == 1 && num(d1, "visits") == 1 && num(d1, "weight_g") == 4950 && !strcmp(str(d1, "day"), "2026-11-21"),
              "nur Gewicht: kein zweiter Besuch, leichteres Gewicht des Tages gilt");
        CHECK(!call(HTTP_POST, "/api/litter", NULL, jf("{\"pet\":0,\"t\":%lu,\"visit\":false}", (unsigned long)tl)) && refused("Gewicht") &&
              !call(HTTP_POST, "/api/litter", NULL, jf("{\"pet\":0,\"t\":%lu,\"weight_g\":4000,\"visit\":1}", (unsigned long)tl)) && refused("visit"),
              "nur Gewicht ohne Gewicht oder visit als Zahl: abgelehnt");
    }
    const uint32_t t20 = at("2026-11-20", 9, 0);
    CHECK(!call(HTTP_POST, "/api/litter", NULL, jf("{\"pet\":0,\"t\":%lu,\"kind\":\"pee\"}", (unsigned long)t20)) && refused("Art") &&
          !call(HTTP_POST, "/api/litter", NULL, jf("{\"pet\":0,\"t\":%lu000}", (unsigned long)t20)) && refused("Zeit") &&
          !call(HTTP_POST, "/api/litter", NULL, jf("{\"pet\":0,\"t\":%lu}", (unsigned long)time(NULL) + 3 * 86400)) && refused("Zeit") &&
          !call(HTTP_POST, "/api/litter", NULL, jf("{\"t\":%lu}", (unsigned long)t20)) && refused("Tier") &&
          !call(HTTP_POST, "/api/litter", NULL, jf("{\"pet\":3,\"t\":%lu}", (unsigned long)t20)) && refused("Tier") &&
          !call(HTTP_POST, "/api/litter", NULL, jf("{\"pet\":0,\"t\":%lu,\"secs\":-1}", (unsigned long)t20)) && refused("Dauer") &&
          !call(HTTP_POST, "/api/litter", NULL, jf("{\"pet\":0,\"t\":%lu,\"weight_g\":70000}", (unsigned long)t20)) && refused("Gewicht") &&
          (a = call(HTTP_GET, "/api/litter", "pet=0", NULL)) && num(elem(a, "days", 0), "visits") == 1,
          "web: Besuche pruefen (Art, Zeit in ms, Zukunft, Tier fehlt/unbekannt, Dauer, Gewicht); nichts gezaehlt");
    a = call(HTTP_POST, "/api/litter", "pet=2", "{\"pet\":0,\"kind\":2,\"weight_g\":0}");
    CHECK(a && !strcmp(str(elem(a, "days", 0), "day"), today) && num(elem(a, "days", 0), "feces") == 1 && num(a, "pet") == 0,
          "web: ohne t = jetzt, kind als Zahl, pet im Inhalt vor ?pet");
    g_synced = false;
    CHECK(!call(HTTP_POST, "/api/litter", NULL, "{\"pet\":0}") && refused("Uhr nicht gestellt"), "web: ohne t und ohne Uhr abgelehnt");
    g_synced = true;
    cJSON *hj = cJSON_Parse(jf("{\"t\":%lu,\"weight_kg\":4.25,\"kind\":3}", (unsigned long)at("2026-11-22", 9, 0)));
    const char *e1 = health_litter_json(2, hj), *e2 = health_litter_json(2, cJSON_GetObjectItem(hj, "t"));
    cJSON_Delete(hj);
    CHECK(!e1 && e2 && (d = find(2, D("2026-11-22"))) && d->weight_g == 4250 && d->urine == 2 && d->feces == 1,
          "health_litter_json (fuer MQTT): weight_kg, kind 3; kein Objekt -> Fehlertext");

    g_profile_sets = 0;
    a = call(HTTP_POST, "/api/weight", NULL, "{\"pet\":0,\"weight_g\":4800}");
    CHECK(a && g_pet[0].weight_g == 4800 && g_pet[0].factor_pct == 100 && g_profile_sets == 1 && !strcmp(str(elem(a, "days", 0), "day"), today) &&
          num(elem(a, "days", 0), "weight_g") == 4800 && ((int)num(elem(a, "days", 0), "src") & 2), "web: POST /api/weight heute: Tag und Profil");
    a = call(HTTP_POST, "/api/weight", NULL, jf("{\"pet\":0,\"weight_g\":4500,\"t\":%lu}", (unsigned long)at("2026-11-20", 8, 0)));
    CHECK(a && g_pet[0].weight_g == 4800 && g_profile_sets == 1 && (d = find(0, D("2026-11-20"))) && d->weight_g == 4500 && d->src == 3,
          "web: Gewicht fuer einen aelteren Tag: Tag ja, Profil bleibt");
    CHECK(call(HTTP_POST, "/api/weight", NULL, "{\"pet\":0,\"weight_kg\":5.1}") && g_pet[0].weight_g == 5100, "web: Gewicht in kg");
    CHECK(!call(HTTP_POST, "/api/weight", NULL, "{\"pet\":0,\"weight_g\":0}") && refused("Gewicht") &&
          !call(HTTP_POST, "/api/weight", NULL, "{\"pet\":0}") && refused("Gewicht fehlt") &&
          !call(HTTP_POST, "/api/weight", NULL, "{\"pet\":3,\"weight_g\":4000}") && refused("Tier") && g_pet[0].weight_g == 5100,
          "web: Gewicht pruefen (0, fehlt, Tier)");
    CHECK(!call(HTTP_GET, "/api/litter", "pet=3", NULL) && refused("Tier unbekannt") && !call(HTTP_GET, "/api/meds", "pet=9", NULL) &&
          refused("Tier unbekannt") && (a = call(HTTP_GET, "/api/litter", NULL, NULL)) && num(a, "pet") == 0, "web: GET ohne ?pet = erstes Tier");
    cJSON_Delete(g_ans);
    g_ans = NULL;
    CHECK(g_mw == 0, "web: Speicherwaechter bei jeder Anfrage begonnen und beendet");

    CHECK(host_sem == 0 && g_card_held == 0, "alle Sperren freigegeben");
    // a plan made at 14:00 with a dose at 08:00 owes nothing today; the evening dose counts; no clock -> nothing due
    {
        health_med_t m = med("Neu", D("2026-12-03"), -1, 1, HM(8, 0), HM(20, 0), NT, NT);
        m.start = at("2026-12-03", 14, 0);
        health_meds_set(3, &m, 1);
        bool due = true;
        const uint32_t n1 = health_med_next_at(3, at("2026-12-03", 14, 5), &due);
        CHECK(!due && n1 == at("2026-12-03", 20, 0), "neuer Plan um 14 Uhr: 08:00 nicht faellig, naechste Gabe 20:00");
        CHECK(next_is(3, at("2026-12-03", 20, 30), at("2026-12-04", 8, 0), true), "20:00 ohne Gabe: faellig");
        g_synced = false;
        due = true;
        CHECK(health_med_next(3, &due) == 0 && !due, "Uhr nicht gestellt: nichts faellig, keine naechste Gabe");
        g_synced = true;
        health_meds_set(3, NULL, 0);
    }
    // a plan "only when needed" (e.g. pain relief, not as a long-term therapy): never due, doses still noted
    {
        health_med_t m = med("Melosus", D("2026-12-01"), -1, 1, HM(8, 0), NT, NT, NT);
        m.flags = HEALTH_MED_ON_DEMAND;
        health_meds_set(3, &m, 1);
        CHECK(next_is(3, at("2026-12-03", 9, 0), 0, false), "Plan bei Bedarf: nie faellig, keine naechste Gabe");
        health_med_given(3, at("2026-12-03", 8, 5));
        CHECK(health_med_given_last(3) == at("2026-12-03", 8, 5), "Gabe bei Bedarf wird trotzdem vermerkt");
        cJSON *r = call(HTTP_POST, "/api/meds", "pet=0", "{\"meds\":[{\"name\":\"Melosus\",\"dose\":\"0,9 ml\",\"times\":[],\"on_demand\":true}]}");
        CHECK(r && cJSON_IsTrue(cJSON_GetObjectItem(elem(r, "meds", 0), "on_demand")) && !call(HTTP_POST, "/api/meds", "pet=0", "{\"meds\":[{\"name\":\"X\",\"times\":[]}]}"),
              "web: bei Bedarf ohne Uhrzeit erlaubt, fester Plan ohne Uhrzeit abgelehnt");
        health_meds_set(3, NULL, 0);
    }
    printf(fails ? "%d Fehler\n" : "alles ok\n", fails);
    return fails ? 1 : 0;
}
