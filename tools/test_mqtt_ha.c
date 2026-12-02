// Host test of main/mqtt_ha.c with stubbed ESP-IDF: prints every published message as
// "TOPIC<TAB>PAYLOAD<TAB>retain", the hub commands triggered by Home Assistant and the client
// life cycle (CONFIG = client created, STOP = stopped and destroyed). tools/check_mqtt_ha.py checks it.
#include <stdio.h>
#include <string.h>
#include "hub.h"
#include "catlog.h"
#include "catinfo.h"
#include "pets.h"
#include "mqtt_client.h"
#include "../main/mqtt_ha.c"   // include the source: the test drives the static tick()/state_json()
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
int esp_mqtt_client_publish(esp_mqtt_client_handle_t c, const char *t, const char *d, int l, int q, int r) { (void)l; (void)q;
    if (c != &g_cli) printf("FEHLER\tpublish ohne gueltigen Client\n");
    printf("PUB\t%s\t%s\t%d\n", t, d, r); return 0; }
int esp_mqtt_client_subscribe(esp_mqtt_client_handle_t c, const char *t, int q) { (void)c; (void)q; printf("SUB\t%s\n", t); return 0; }
// hub stubs: two feeders - the cat Milow eats at 1, the dog Aayla at 2; 3 and 4 not paired; animals 3 and 4 do not exist
bool hub_get_dev(int i, hub_dev_info_t *d) { memset(d, 0, sizeof *d); if (i > 1) return false;
    d->used = d->online = d->decoded = true; d->left_g = 52.4f; d->zero_l = 10.0f;
    d->right_g = 8.0f; d->zero_r = 10.0f; d->target_l = 40; d->target_r = 35; d->battery_v = 5.62f; d->lid_open = true; d->lid_animal = true; return true; }
void catinfo_get_name(int pet, char *out, size_t n) { snprintf(out, n, "%s", pet == 0 ? "Milow" : pet == 1 ? "Aayla" : ""); }
void pets_get(int pet, pet_t *out) { memset(out, 0, sizeof *out); out->species = pet == 1 ? PET_DOG : PET_CAT; out->factor_pct = 100; }
uint16_t pets_food_kcal10(int dev, int bowl, uint32_t t) { (void)t; return dev == 1 ? 0 : bowl ? 770 : 3750; }   // feeder 2: food unknown
uint32_t pets_goal(int pet) { return pet == 0 ? 250 : 0; }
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

static void event(int id, const char *topic, const char *data)
{
    struct { esp_mqtt_client_handle_t client; const char *topic; int topic_len; const char *data; int data_len; } ev = {&g_cli, topic,
        topic ? (int)strlen(topic) : 0, data, data ? (int)strlen(data) : 0};
    g_h(NULL, "MQTT", id, &ev);
}

int main(void) {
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
    // new broker settings: the task stops the old client (offline) and starts a new one
    mqtt_cfg_t c = {.uri = "mqtt://192.0.2.11:1883"};
    strcpy(g_nvs_uri, c.uri);
    mqtt_ha_save(&c);
    tick();
    printf("END\n");
    return 0;
}
