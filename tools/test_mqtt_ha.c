// Host test of main/mqtt_ha.c with stubbed ESP-IDF: prints every published message as
// "TOPIC<TAB>PAYLOAD<TAB>retain", the hub commands triggered by Home Assistant, the litter visits handed to the
// health module, the log ("LOG") and the client life cycle (CONFIG = client created, STOP = stopped and destroyed).
// tools/check_mqtt_ha.py checks it.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "hub.h"
#include "catlog.h"
#include "catinfo.h"
#include "health.h"
#include "pets.h"
#include "mqtt_client.h"
#include "esp_log.h"
#undef ESP_LOGI
#undef ESP_LOGW
#undef ESP_LOGE
#define ESP_LOGI(t, f, ...) printf("LOG\tI %s: " f "\n", t, ##__VA_ARGS__)   // into the checked output, in order
#define ESP_LOGW(t, f, ...) printf("LOG\tW %s: " f "\n", t, ##__VA_ARGS__)
#define ESP_LOGE ESP_LOGW
// the clock of the test: 2026-12-03 23:30 UTC = 00:30 on 2026-12-04 in Berlin (time zone set in main() like net.c)
static time_t g_now = 1796340600;
static time_t test_time(time_t *p) { if (p) *p = g_now; return g_now; }
#define time(p) test_time(p)
// Language (since 1.13.0): OCF_LANG=en renders/publishes the English texts
bool store2_get_u8(const char *k, uint8_t *v)
{
    if (strcmp(k, "lang")) return false;
    const char *e = getenv("OCF_LANG");
    *v = e && !strcmp(e, "en");
    return true;
}
bool store2_set_u8(const char *k, uint8_t v) { (void)k; (void)v; return true; }
#include "../main/lang.c"
#include "../main/lang_en.c"
#include "../main/mqtt_ha.c"   // include the source: the test drives the static tick()/state_json()
#undef time
void memwatch_begin(mw_act_t a, const char *d) { (void)a; (void)d; }   // memory watch: tested in test_memwatch.c
void memwatch_end(mw_act_t a) { (void)a; }

char g_nvs_uri[96] = "mqtt://192.0.2.10:1883", g_nvs_user[48] = "ha", g_nvs_pass[64] = "x";
static esp_event_handler_t g_h;
static struct esp_mqtt_client { int dummy; } g_cli;
esp_mqtt_client_handle_t esp_mqtt_client_init(const esp_mqtt_client_config_t *c) {
    printf("CONFIG\t%s\tclient=%s\tlwt=%s:%s\n", c->broker.address.uri, c->credentials.client_id, c->session.last_will.topic, c->session.last_will.msg);
    return &g_cli; }
int esp_mqtt_client_register_event(esp_mqtt_client_handle_t c, int id, esp_event_handler_t h, void *a) { (void)c; (void)id; (void)a; g_h = h; return 0; }
int esp_mqtt_client_start(esp_mqtt_client_handle_t c) { (void)c; return 0; }
int esp_mqtt_client_stop(esp_mqtt_client_handle_t c) { (void)c; printf("STOP\n"); return 0; }
int esp_mqtt_client_destroy(esp_mqtt_client_handle_t c) { (void)c; return 0; }
int esp_mqtt_client_publish(esp_mqtt_client_handle_t c, const char *t, const char *d, int l, int q, int r) { (void)l;
    if (c != &g_cli) printf("FEHLER\tpublish ohne gueltigen Client\n");
    printf("PUB\t%s\t%s\t%d\tq%d\n", t, d, r, q); return 0; }   // since 1.13.6 with QoS: retained must be 0
int esp_mqtt_client_subscribe(esp_mqtt_client_handle_t c, const char *t, int q) { (void)c; (void)q; printf("SUB\t%s\n", t); return 0; }
// hub stubs: two feeders - the cat Milow eats at 1, the dog Aayla at 2; 3 and 4 not paired; animals 3 and 4 do not exist
bool hub_get_dev(int i, hub_dev_info_t *d) { memset(d, 0, sizeof *d); if (i > 1) return false;
    d->used = d->online = d->decoded = true; d->left_g = 52.4f; d->zero_l = 10.0f;
    d->right_g = 8.0f; d->zero_r = 10.0f; d->target_l = 40; d->target_r = 35; d->battery_v = 5.62f; d->lid_open = true; d->lid_animal = true; return true; }
void catinfo_get_name(int pet, char *out, size_t n) { snprintf(out, n, "%s", pet == 0 ? "Milow" : pet == 1 ? "Aayla" : ""); }
void pets_get(int pet, pet_t *out) { memset(out, 0, sizeof *out); out->species = pet == 1 ? PET_DOG : PET_CAT; out->factor_pct = 100; }
void pets_ext_get(int pet, pet_ext_t *o)   // Milow: details stored; Aayla: none
{ memset(o, 0, sizeof *o); if (pet == 0) { o->ext = 1; o->sex = 1; o->neutered = 1; o->activity = 0; o->outdoor = 1; o->bcs = 6; strcpy(o->cond, "Arthrose, Nierenschwäche"); } }
uint32_t health_med_given_last(int pet) { return pet == 0 ? 1796360400u : 0; }   // 2026-12-04 05:00 UTC
void pets_profile_of(int pet, kcal_profile_t *o)   // no details: ideal weight = weight
{ pet_t p; pets_get(pet, &p); memset(o, 0, sizeof *o); o->species = p.species; o->neutered = 2; o->activity = 1; o->age_m = -1; }
uint16_t pets_food_kcal10(int dev, int bowl, uint32_t t) { (void)t; return dev == 1 ? 0 : bowl ? 770 : 3750; }   // feeder 2: food unknown
uint32_t pets_goal(int pet) { return pet == 0 ? 250 : 0; }
bool pets_weight_from_scale(int pet, uint16_t g) { (void)pet; (void)g; return true; }
uint16_t health_scale_weight(int pet, uint32_t t) { (void)pet; (void)t; return 0; }
static bool g_kcal_on = true;
void settings_get(settings_t *out) { memset(out, 0, sizeof *out); out->kcal_on = g_kcal_on; }
static const uint8_t g_strange[7] = {9, 9, 9, 9, 9, 9, 9};   // chip of a strange cat (the own one is known)
int pets_meal_pet(const catlog_entry_t *e) { return !memcmp(e->chip, g_strange, 7) ? -1 : e->dev == 1 ? 1 : 0; }
void pets_summary(pets_summary_t *o) {
    memset(o, 0, sizeof *o);
    o->pets = 0x3;
    o->dev[0].pets = 0x1; o->dev[0].kcal10 = 123; o->dev[0].known = true; o->dev[0].g10 = 101; o->dev[0].meals = 3;
    o->dev[1].pets = 0x2; o->dev[1].known = false; o->dev[1].g10 = 300; o->dev[1].meals = 1;
    o->pet[0] = (pets_day_t){.kcal10 = 123, .g10 = 101, .meals = 3, .known = true, .last_t = 1795000000, .last_dev = 0};
    o->pet[1] = (pets_day_t){.kcal10 = 0, .g10 = 300, .meals = 1, .known = false, .last_t = 1795000420, .last_dev = 1};
    o->pet[2].last_dev = o->pet[3].last_dev = -1; }
// tara of the stub feeders: 10 g on both cells (catlog keeps it per feeder)
void catlog_eaten10(const catlog_entry_t *e, int32_t *l10, int32_t *r10) {
    int32_t lf = lroundf(e->l_from * 10) - 100, lt = lroundf(e->l_to * 10) - 100, rf = lroundf(e->r_from * 10) - 100, rt = lroundf(e->r_to * 10) - 100;
    int32_t all = catstats_eaten10(e->big_bowl, lf, lt, rf, rt);
    *l10 = e->big_bowl ? all : catstats_eaten10(false, lf, lt, 0, 0);
    *r10 = e->big_bowl ? 0 : catstats_eaten10(false, 0, 0, rf, rt); }
bool hub_cmd_zero(int dev, uint8_t which) { printf("CMD\tzero dev=%d which=%u\n", dev, which); return true; }
bool hub_cmd_target(int dev, uint8_t bowl, float g) { printf("CMD\ttarget dev=%d bowl=%u grams=%.1f\n", dev, bowl, g); return true; }
// log stubs: a small history, newest first
static catlog_entry_t g_log[8];
static int g_log_n;
static bool g_have_meal = true;
static void log_add(uint8_t action, uint16_t secs, float lf, float lt, float rf, float rt) {
    memmove(&g_log[1], &g_log[0], sizeof g_log[0] * 7);
    g_log[0] = (catlog_entry_t){.seq = (uint32_t)(100 + g_log_n), .unix_t = 1795000000 + g_log_n * 60, .action = action, .secs = secs,
                                .l_from = lf, .l_to = lt, .r_from = rf, .r_to = rt};
    if (g_log_n < 8) g_log_n++;
}
bool catlog_chip_own(const uint8_t chip[7]) { return memcmp(chip, g_strange, 7) != 0; }
int catlog_read(catlog_entry_t *out, int max, uint32_t skip) { (void)skip; int n = g_log_n < max ? g_log_n : max; memcpy(out, g_log, n * sizeof *out); return n; }
bool catlog_last_meal(int dev, catlog_entry_t *out) {
    if (!g_have_meal || dev != 0) return false;
    *out = (catlog_entry_t){.seq = 100, .unix_t = 1795000000, .action = 1, .secs = 74, .l_from = 20.0f, .l_to = 13.7f, .r_from = 9.0f, .r_to = 9.4f};
    return true; }

// health stubs (main/health.h): Milow has litter days and a medication plan, Aayla one old visit and no plan
#define TODAY 2529   // local day of g_now: 2026-12-04 = days since 2020-01-01 (Python: date(2026,12,4) - date(2020,1,1))
static bool g_med_on = true, g_synced = true;
bool settings_med_on(void) { return g_med_on; }
bool net_time_synced(void) { return g_synced; }
bool catinfo_pet_exists(int pet) { return pet == 0 || pet == 1; }
static uint32_t g_med_ver = 7, g_litter_ver = 3;
static uint32_t g_med_next[PETS_MAX] = {1796367600};   // Milow: 2026-12-04 07:00 UTC
static bool g_med_due[PETS_MAX] = {true};
uint32_t health_med_next(int pet, bool *due) { *due = g_med_due[pet]; return g_med_next[pet]; }
uint32_t health_med_version(void) { return g_med_ver; }
uint32_t health_litter_version(void) { return g_litter_ver; }
static health_day_t g_days[PETS_MAX][3] = {   // newest first
    {{.day = TODAY, .weight_g = 0, .visits = 3, .urine = 2, .feces = 1, .secs = 140},   // today: visits, not weighed yet
     {.day = TODAY - 1, .weight_g = 4210, .visits = 5, .src = 1, .secs = 300},          // yesterday: the newest weight
     {.day = TODAY - 3, .weight_g = 4300, .visits = 4, .src = 2}},                     // older and heavier
    {{.day = TODAY - 1, .weight_g = 0, .visits = 2}}};                                  // Aayla: yesterday, never weighed
static const int g_days_n[PETS_MAX] = {3, 1};
int health_days(int pet, health_day_t *out, int max) {
    int n = g_days_n[pet] < max ? g_days_n[pet] : max;
    memcpy(out, g_days[pet], n * sizeof *out);
    return n; }
uint16_t health_last_weight(int pet, uint16_t *day) {   // since 1.14.0: the newest weight that counts (not discarded)
    for (int i = 0; i < g_days_n[pet]; i++)
        if (g_days[pet][i].weight_g && !(g_days[pet][i].src & HEALTH_SRC_OFF)) { if (day) *day = g_days[pet][i].day; return g_days[pet][i].weight_g; }
    return 0; }
bool health_litter_visit(int pet, uint32_t t, uint16_t w, uint16_t s, uint8_t k) {
    printf("LITTER\tpet=%d t=%u g=%u secs=%u kind=%u\n", pet, (unsigned)t, w, s, k); return true; }
bool health_litter_weight(int pet, uint32_t t, uint16_t w) { printf("WEIGHT\tpet=%d t=%u g=%u\n", pet, (unsigned)t, w); return true; }

// total: length of the whole message when only a first part arrives (0 = complete)
static void event_x(int id, const char *topic, const char *data, int total, bool retain)
{
    const int n = data ? (int)strlen(data) : 0;
    esp_mqtt_event_t ev = {.client = &g_cli, .topic = topic, .topic_len = topic ? (int)strlen(topic) : 0, .data = data, .data_len = n,
                           .total_data_len = total ? total : n, .retain = retain};
    g_h(NULL, "MQTT", id, &ev);
}
static void event(int id, const char *topic, const char *data) { event_x(id, topic, data, 0, false); }

// Litter box visits from Home Assistant: "KLO<TAB>name", then what came of it (LITTER and LOG lines)
static void klo_cases(void)
{
    #define K "opencatfeed/131415/tier1/klo/set"
    static char longp[700], hugep[5000], deep[512];
    snprintf(longp, sizeof longp, "{\"weight_g\":4200,\"note\":\"%0590d\"}", 0);   // valid JSON, 600+ bytes
    memset(hugep, ' ', sizeof hugep - 1);
    memcpy(hugep, "{\"weight_g\":4200}", 17);
    int n = snprintf(deep, sizeof deep, "{\"a\":");   // 200 nested arrays in 420 bytes
    for (int i = 0; i < 200; i++) deep[n++] = '[';
    for (int i = 0; i < 200; i++) deep[n++] = ']';
    snprintf(deep + n, sizeof deep - n, ",\"weight_g\":1}");
    struct klo { const char *name, *topic, *payload; int total; bool retain, noclock; };
    #define C(name, topic, ...) C_(name, topic, __VA_ARGS__, 0, false, false)   // payload [, total, retained, no clock]
    #define C_(name, topic, payload, total, retain, noclock, ...) {name, topic, payload, total, retain, noclock}
    const struct klo c[] = {
        C("ok_full", K, "{\"t\":1796000000,\"weight_g\":4200,\"secs\":95,\"kind\":\"urine\"}"),
        C("ok_weight_only", K, "{\"t\":1796000000,\"weight_kg\":7.8,\"visit\":false}"),
        C("bad_weight_only_empty", K, "{\"visit\":false}"),
        C("bad_visit_text", K, "{\"weight_g\":4200,\"visit\":\"nein\"}"),
        C("ok_kg", "opencatfeed/131415/tier2/klo/set", "{\"weight_kg\":4.2504,\"kind\":\"feces\"}"),
        C("ok_round", K, "{\"kind\":\"both\",\"secs\":30.4,\"weight_g\":4200.6}"),
        C("ok_empty", K, "{}"),
        C("ok_null", K, "{\"t\":null,\"weight_g\":null,\"secs\":null,\"kind\":null,\"pet\":3,\"src\":\"neakasa\"}"),
        C("ok_max", K, " {\"weight_g\":30000,\"secs\":3600}\n"),
        C("ok_g_wins", K, "{\"weight_g\":4200,\"weight_kg\":9}"),
        C("ok_soon", K, "{\"t\":1796344000}"),
        C("ok_braces_in_text", K, "{\"note\":\"{{[[\\\"}}\",\"weight_g\":50}"),
        C("ok_nested_once", K, "{\"extra\":{\"a\":[1]},\"weight_g\":60}"),
        C("bad_json", K, "{weight_g:4200}"),
        C("bad_trailing", K, "{\"weight_g\":4200}x"),
        C("bad_two", K, "{\"weight_g\":1}{\"weight_g\":2}"),
        C("bad_array", K, "[1,2]"),
        C("bad_number", K, "4200"),
        C("bad_empty", K, ""),
        C("bad_neg", K, "{\"weight_g\":-5}"),
        C("bad_heavy", K, "{\"weight_g\":30001}"),
        C("bad_heavy_kg", K, "{\"weight_kg\":30.5}"),
        C("bad_g_text", K, "{\"weight_g\":\"4200\"}"),
        C("bad_inf", K, "{\"weight_g\":1e999}"),
        C("bad_secs", K, "{\"secs\":3601}"),
        C("bad_secs_neg", K, "{\"secs\":-1}"),
        C("bad_kind", K, "{\"kind\":\"pee\"}"),
        C("bad_kind_num", K, "{\"kind\":1}"),
        C("bad_t_text", K, "{\"t\":\"heute\"}"),
        C("bad_t_neg", K, "{\"t\":-5}"),
        C("bad_t_old", K, "{\"t\":1500000000}"),
        C("bad_t_future", K, "{\"t\":1796350000}"),
        C("bad_pet3", "opencatfeed/131415/tier3/klo/set", "{}"),
        C("bad_pet5", "opencatfeed/131415/tier5/klo/set", "{}"),
        C("bad_pet0", "opencatfeed/131415/tier0/klo/set", "{}"),
        C("bad_pet11", "opencatfeed/131415/tier11/klo/set", "{}"),
        C("bad_feeder", "opencatfeed/131415/n2/klo/set", "{}"),
        C("bad_suffix", "opencatfeed/131415/tier1/klo/sett", "{}"),
        C("bad_suffix2", "opencatfeed/131415/tier1/klo/set/x", "{}"),
        C("bad_base", "opencatfeed/999999/tier1/klo/set", "{}"),
        C("bad_long", K, longp),
        C("bad_huge", K, hugep),
        C("bad_deep", K, deep),
        C("bad_retained", K, "{\"weight_g\":4200}", 0, true),
        C("bad_parts", K, "{\"weight_g\":4200}", 3000),
        C("bad_noclock", K, "{\"weight_g\":10}", 0, false, true),
        C("ok_noclock_t", K, "{\"t\":1796000000,\"weight_g\":11}", 0, false, true),
    };
    #undef K
    #undef C
    #undef C_
    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
        printf("KLO\t%s\n", c[i].name);
        g_synced = !c[i].noclock;
        event_x(MQTT_EVENT_DATA, c[i].topic, c[i].payload, c[i].total, c[i].retain);
    }
    g_synced = true;
    printf("KLO_END\n");
}

// Health of the animals over time: "H<TAB>step", then tick()
static void health_step(const char *name)
{
    printf("H\t%s\n", name);
    tick();
}

int main(void) {
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);   // like net.c: day boundaries in Berlin
    tzset();
    log_add(1, 60, 30.0f, 20.0f, 10.0f, 10.0f);   // already in the log before the start: no meal message
    mqtt_ha_start();
    client_start();                                // what the task does first
    event(MQTT_EVENT_CONNECTED, NULL, NULL);
    const char *cmds[][2] = {{"opencatfeed/131415/cmd/tare", "PRESS"}, {"opencatfeed/131415/cmd/tare", "nein"},
                             {"opencatfeed/131415/cmd/target_l", "45"}, {"opencatfeed/131415/cmd/target_r", "30.5"},
                             {"opencatfeed/131415/cmd/target_r", "9999"}, {"opencatfeed/131415/cmd/target_r", "-1"},
                             {"opencatfeed/131415/cmd/target_r", "12abc"}, {"opencatfeed/131415/cmd/target_r", "nan"},
                             {"opencatfeed/131415/cmd/target_r", ""}, {"opencatfeed/999999/cmd/tare", "PRESS"},
                             {"opencatfeed/131415/cmd/target_l", "0123456789012345678901234567890"},
                             {"opencatfeed/131415/n2/cmd/tare", "PRESS"}, {"opencatfeed/131415/n9/cmd/tare", "PRESS"},
                             {"opencatfeed/131415/xx/cmd/tare", "PRESS"}, {"opencatfeed/131415/n2/cmd/target_r", "20"}};
    for (unsigned i = 0; i < sizeof cmds / sizeof cmds[0]; i++) event(MQTT_EVENT_DATA, cmds[i][0], cmds[i][1]);
    event_x(MQTT_EVENT_DATA, "opencatfeed/131415/cmd/tare", "PRESS", 0, true);   // retained: would tare at every reconnect
    klo_cases();
    tick();                                        // state; the old log entry is not a new meal
    log_add(5, 30, 10.0f, 40.0f, 10.0f, 10.0f);    // refill by hand: no meal
    log_add(1, 12, 40.0f, 39.6f, 10.0f, 10.0f);    // only sniffed (0.4 g): no meal
    log_add(1, 95, 39.6f, 31.0f, 25.0f, 23.5f);    // meal: 8.6 + 1.5 = 10.1 g (right bowl above its tara of 10 g)
    memcpy(g_log[0].chip, "\x01\x02\x03\x04\x05\x06\x0f", 7);   // with the cat's microchip
    log_add(2, 40, 31.0f, 30.0f, 10.0f, 8.0f);     // right bowl below its tara (drift, no food): a meal of 1.0 g
    log_add(1, 50, 30.0f, 25.0f, 12.0f, 11.0f);    // one big bowl: (20 + 2) - (15 + 1) = 6.0 g, all "left"
    g_log[0].big_bowl = true;
    log_add(1, 70, 25.0f, 15.0f, 12.0f, 12.0f);    // a strange cat ate 10 g: not the own cat's meal
    memcpy(g_log[0].chip, g_strange, 7);
    log_add(1, 30, 50.0f, 20.0f, 10.0f, 10.0f);    // the dog at feeder 2: 30 g (tara 10 g), its food is not set (no kcal)
    g_log[0].dev = 1;
    tick();
    char *st = state_json(0);
    printf("STATE\t%s\n", st);
    free(st);
    st = state_json(1);
    printf("STATE2\t%s\n", st);
    free(st);
    st = state_json(PET_UNIT + 0);
    printf("TIER1\t%s\n", st);
    free(st);
    st = state_json(PET_UNIT + 1);
    printf("TIER2\t%s\n", st);
    free(st);
    g_have_meal = false;
    st = state_json(0);
    printf("STATE_NO_MEAL\t%s\n", st);
    free(st);
    // calorie tracking switched off: the kcal entities go, the states carry no kcal
    g_kcal_on = false;
    printf("KCAL_OFF\n");
    tick();
    g_have_meal = true;
    st = state_json(0);
    printf("STATE_OFF\t%s\n", st);
    free(st);
    st = state_json(PET_UNIT + 0);
    printf("TIER1_OFF\t%s\n", st);
    free(st);
    g_kcal_on = true;
    printf("KCAL_ON\n");
    tick();
    // medication switched off: its entities go, the states carry no medication; switched on: back
    printf("MED_OFF\n");
    g_med_on = false;
    tick();
    printf("MED_ON\n");
    g_med_on = true;
    tick();
    // the state follows the health module: versions, the planned time, once a minute, the local day, the clock
    printf("HEALTH\n");
    g_med_due[0] = false; g_med_next[0] = (uint32_t)g_now + 10; g_med_ver++;   // a dose noted, next one in 10 s
    health_step("dose");
    g_now += 10; g_med_due[0] = true; g_med_next[0] = (uint32_t)g_now + 43200;  // the planned time is reached
    health_step("planned");
    g_now += 5; g_med_due[0] = false;                                            // no version, no minute, no planned time
    health_step("quiet");
    g_now += 60;                                                                 // a minute later: read again
    health_step("minute");
    g_days[0][0].visits = 4; g_litter_ver++;                                     // one more visit today
    health_step("litter");
    g_now = 1796425199;                                                          // 2026-12-04 23:59:59 in Berlin
    health_step("before_midnight");
    g_now = 1796425201;                                                          // 2026-12-05 00:00:01: a new day
    health_step("midnight");
    g_synced = false;                                                            // clock not from NTP: no "today"
    health_step("noclock");
    g_synced = true;
    g_days[0][1].src |= HEALTH_SRC_OFF; g_litter_ver++;                         // since 1.14.0: yesterday discarded
    health_step("discarded");
    printf("HEALTH_END\n");
    // new broker settings: the task stops the old client (offline) and starts a new one
    mqtt_cfg_t c = {.uri = "mqtt://192.0.2.11:1883"};
    strcpy(g_nvs_uri, c.uri);
    mqtt_ha_save(&c);
    tick();
    printf("END\n");
    return 0;
}
