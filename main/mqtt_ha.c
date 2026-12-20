#include "memwatch.h"
#include "mqtt_ha.h"
#include "lang.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "cJSON.h"
#include "catlog.h"
#include "catstats.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "catinfo.h"
#include "health.h"
#include "hub.h"
#include "kcal.h"
#include "net.h"
#include "pets.h"
#include "settings.h"
#include "mqtt_client.h"
#include "nvs.h"

static const char *TAG = "mqtt";

// The client is created, restarted and destroyed only by the mqtt_ha task (mqtt_ha_save() just
// asks for a restart), so no other task can use a client that is being torn down.
static esp_mqtt_client_handle_t s_cli;
static volatile bool s_conn;
static volatile bool s_restart;
static bool s_started;
static TaskHandle_t s_task;
static char s_id[20];         // opencatfeed_xxxxxx
static char s_base[40];       // opencatfeed/xxxxxx
static mqtt_cfg_t s_cfg;      // the client keeps pointers to these strings
static char s_lwt[64];

// publisher state (task), per unit: feeders 0..3, animals PET_UNIT+0..3
#define PET_UNIT 10
#define UNITS (PET_UNIT + PETS_MAX)
static uint32_t s_last_h[UNITS];   // hash of the last state sent (0 = none); was the whole JSON on the heap
static TickType_t s_last_full[UNITS];
static bool s_was_conn;
static uint32_t s_meal_seq;   // newest log entry already looked at (0 = none yet)
static uint32_t s_disco_key[UNITS];   // state the discovery was sent for (0 = none)

// Feeder 1 keeps the ids and topics of the single-feeder firmware; feeder N > 1 gets "_nN" / "/nN";
// animal N (since 1.5.0, own device) "_tierN" / "/tierN"
static void dev_id(int dev, char *out, size_t n)
{
    if (dev >= PET_UNIT) snprintf(out, n, "%s_tier%d", s_id, dev - PET_UNIT + 1);
    else if (dev == 0) snprintf(out, n, "%s", s_id);
    else snprintf(out, n, "%s_n%d", s_id, dev + 1);
}
static void dev_base(int dev, char *out, size_t n)
{
    if (dev >= PET_UNIT) snprintf(out, n, "%s/tier%d", s_base, dev - PET_UNIT + 1);
    else if (dev == 0) snprintf(out, n, "%s", s_base);
    else snprintf(out, n, "%s/n%d", s_base, dev + 1);
}

static bool kcal_on(void)
{
    settings_t st;
    settings_get(&st);
    return st.kcal_on;
}

// "Milow & Aayla": names of the animals of a bit mask
static void names_of(uint8_t mask, char *out, size_t n)
{
    out[0] = 0;
    for (int p = 0; p < PETS_MAX; p++) {
        if (!(mask >> p & 1)) continue;
        char nm[CATINFO_NAME_MAX];
        catinfo_get_name(p, nm, sizeof nm);
        size_t l = strlen(out), need = strlen(nm) + (l ? 3 : 0);
        if (l + need + 1 > n) break;   // no room: leave the name out rather than cut a character in half
        snprintf(out + l, n - l, "%s%s", l ? " & " : "", nm);
    }
}

// ---------------------------------------------------------------- config (NVS "mqtt")
static void get_str(nvs_handle_t h, const char *k, char *out, size_t n)
{
    size_t len = n;
    if (nvs_get_str(h, k, out, &len) != ESP_OK) out[0] = 0;
}

void mqtt_ha_load(mqtt_cfg_t *out)
{
    memset(out, 0, sizeof *out);
    nvs_handle_t h;
    if (nvs_open("mqtt", NVS_READONLY, &h) != ESP_OK) return;
    get_str(h, "uri", out->uri, sizeof out->uri);
    get_str(h, "user", out->user, sizeof out->user);
    get_str(h, "pass", out->pass, sizeof out->pass);
    nvs_close(h);
}

bool mqtt_ha_save(const mqtt_cfg_t *in)
{
    nvs_handle_t h;
    if (nvs_open("mqtt", NVS_READWRITE, &h) != ESP_OK) return false;
    bool ok = nvs_set_str(h, "uri", in->uri) == ESP_OK && nvs_set_str(h, "user", in->user) == ESP_OK &&
              nvs_set_str(h, "pass", in->pass) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    if (ok) {
        s_restart = true;   // picked up by the task within a second
        if (s_task) xTaskNotifyGive(s_task);
    }
    return ok;
}

bool mqtt_ha_connected(void) { return s_conn; }

// ---------------------------------------------------------------- publishing
static void pub_dev(esp_mqtt_client_handle_t c, int dev, const char *sub, const char *payload, bool retain)
{
    if (!c) return;
    char b[48], t[96];
    dev_base(dev, b, sizeof b);
    snprintf(t, sizeof t, "%s/%s", b, sub);
    // retained (resent at every reconnect): QoS 0. QoS 1 waits 30 s in the heap outbox - ~30 KB in a burst (1.13.6)
    esp_mqtt_client_publish(c, t, payload, 0, retain ? 0 : 1, retain);
}
static void pub(esp_mqtt_client_handle_t c, const char *sub, const char *payload, bool retain) { pub_dev(c, 0, sub, payload, retain); }

static double r1(float v) { return roundf(v * 10.0f) / 10.0; }

static void disco_(esp_mqtt_client_handle_t c, char *topic, size_t tsz, const char *id, int dev, const char *devname,
                   const char *comp, const char *obj, const char *name, const char *extra);
// One discovery entity. extra: additional JSON members (without braces), may be "".
static void disco(esp_mqtt_client_handle_t c, int dev, const char *devname, const char *comp, const char *obj, const char *name,
                  const char *extra)
{
    char topic[128], id[40];
    if (!s_conn) return;   // dropped during the burst: everything goes again after the reconnect
    dev_id(dev, id, sizeof id);
    memwatch_begin(MW_MQTT, NULL);
    disco_(c, topic, sizeof topic, id, dev, devname, comp, obj, name, extra);
    memwatch_end(MW_MQTT);
}
static void disco_(esp_mqtt_client_handle_t c, char *topic, size_t tsz, const char *id, int dev, const char *devname,
                   const char *comp, const char *obj, const char *name, const char *extra)
{
    snprintf(topic, tsz, "homeassistant/%s/%s/%s/config", comp, id, obj);
    if (!devname) {   // remove the entity (feeder forgotten)
        esp_mqtt_client_publish(c, topic, "", 0, 0, 1);
        return;
    }
    cJSON *j = cJSON_CreateObject();
    char uid[80];
    snprintf(uid, sizeof uid, "%s_%s", id, obj);
    cJSON_AddStringToObject(j, "name", T(name));   // names are marked N_() at the call sites
    cJSON_AddStringToObject(j, "unique_id", uid);
    char avt[64];
    snprintf(avt, sizeof avt, "%s/status", s_base);
    cJSON_AddStringToObject(j, "availability_topic", avt);
    cJSON *dv = cJSON_AddObjectToObject(j, "device");
    cJSON *ids = cJSON_AddArrayToObject(dv, "identifiers");
    cJSON_AddItemToArray(ids, cJSON_CreateString(id));
    cJSON_AddStringToObject(dv, "name", devname);
    cJSON_AddStringToObject(dv, "manufacturer", "OpenCatFeed");
    cJSON_AddStringToObject(dv, "model", dev >= PET_UNIT ? T("Tier (OpenCatFeed)") : T("Hub für Feeder Connect (ESP32-C6)"));
    cJSON_AddStringToObject(dv, "configuration_url", "http://opencatfeed.local/");
    char *p = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (!p) return;
    // splice the entity specific members in (state/command topics, units, classes)
    size_t n = strlen(p);
    char *full = malloc(n + strlen(extra) + 2);
    if (full) {
        memcpy(full, p, n - 1);   // without the closing brace
        full[n - 1] = 0;
        if (extra[0]) { strcat(full, ","); strcat(full, extra); }
        strcat(full, "}");
        esp_mqtt_client_publish(c, topic, full, 0, 0, 1);   // QoS 0: see pub_dev
        free(full);
    }
    free(p);
}

// Discovery of one feeder; gone = remove its entities
static void publish_discovery(esp_mqtt_client_handle_t c, int dev, bool gone)
{
    char st[80], x[420], b[48], dn[160], name[120];
    dev_base(dev, b, sizeof b);
    snprintf(st, sizeof st, "%s/state", b);
    pets_summary_t sum;
    pets_summary(&sum);
    const uint8_t mask = sum.dev[dev].pets & sum.pets;
    names_of(mask, name, sizeof name);
    bool dog = mask != 0;   // "Hund am Napf" when only dogs eat here
    for (int p = 0; p < PETS_MAX; p++)
        if (mask >> p & 1) { pet_t pt; pets_get(p, &pt); dog &= pt.species == PET_DOG; }
    const bool kon = kcal_on();
    if (dev == 0 && !name[0]) snprintf(dn, sizeof dn, "OpenCatFeed");
    else if (dev == 0) snprintf(dn, sizeof dn, "OpenCatFeed %s", name);
    else snprintf(dn, sizeof dn, T("OpenCatFeed Napf %d%s%s"), dev + 1, name[0] ? " " : "", name);
    const char *DN = gone ? NULL : dn;
    const char *s_base = b;   // the command topics below belong to this feeder
#define disco(c, comp, obj, nm, extra) disco(c, dev, DN, comp, obj, nm, extra)
#define S(fmt, ...) (snprintf(x, sizeof x, fmt, __VA_ARGS__), x)
    disco(c, "sensor", "weight_l", N_("Napf links"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.left_g }}\",\"unit_of_measurement\":\"g\","
            "\"device_class\":\"weight\",\"state_class\":\"measurement\",\"icon\":\"mdi:bowl\"", st));
    disco(c, "sensor", "weight_r", N_("Napf rechts"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.right_g }}\",\"unit_of_measurement\":\"g\","
            "\"device_class\":\"weight\",\"state_class\":\"measurement\",\"icon\":\"mdi:bowl\"", st));
    disco(c, "sensor", "battery", N_("Batterie"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.battery_v }}\",\"unit_of_measurement\":\"V\","
            "\"device_class\":\"voltage\",\"state_class\":\"measurement\",\"entity_category\":\"diagnostic\"", st));
    // the last_meal_* keys are missing until the first meal: then the entities are "unknown"
    disco(c, "sensor", "last_meal", N_("Letzte Mahlzeit"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.last_meal_g | default(none) }}\",\"unit_of_measurement\":\"g\","
            "\"device_class\":\"weight\",\"icon\":\"mdi:food-drumstick\"", st));
    disco(c, "sensor", "last_meal_secs", N_("Fressdauer"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.last_meal_secs | default(none) }}\",\"unit_of_measurement\":\"s\","
            "\"device_class\":\"duration\",\"icon\":\"mdi:timer-outline\"", st));
    disco(c, "sensor", "last_meal_time", N_("Zeit der letzten Mahlzeit"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.last_meal_iso | default(none) }}\",\"device_class\":\"timestamp\"", st));
    disco(c, "binary_sensor", "lid", N_("Klappe"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ 'ON' if value_json.lid_open else 'OFF' }}\",\"device_class\":\"opening\"", st));
    disco(c, "binary_sensor", "cat", dog ? N_("Hund am Napf") : N_("Katze am Napf"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ 'ON' if value_json.cat_present else 'OFF' }}\",\"device_class\":\"occupancy\",\"icon\":\"%s\"",
            st, dog ? "mdi:dog" : "mdi:cat"));
    // calories (only with calorie tracking on): all own animals at this feeder together; the goal is per animal
    {
        const char *KN = kon ? DN : NULL;
#undef disco
#define disco(c, comp, obj, nm, extra) disco(c, dev, KN, comp, obj, nm, extra)
        disco(c, "sensor", "kcal_today", N_("Kalorien heute"),
              S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.kcal_today | default(none) }}\",\"unit_of_measurement\":\"kcal\","
                "\"state_class\":\"measurement\",\"icon\":\"mdi:fire\"", st));
        disco(c, "sensor", "last_meal_kcal", N_("Kalorien letzte Mahlzeit"),
              S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.last_meal_kcal | default(none) }}\",\"unit_of_measurement\":\"kcal\","
                "\"icon\":\"mdi:food\"", st));
#undef disco
#define disco(c, comp, obj, nm, extra) disco(c, dev, DN, comp, obj, nm, extra)
    }
#undef disco
    disco(c, dev, NULL, "sensor", "kcal_goal_pct", "", "");   // 1.4.x: goal per feeder, now per animal
#define disco(c, comp, obj, nm, extra) disco(c, dev, DN, comp, obj, nm, extra)
    disco(c, "binary_sensor", "online", N_("Napf verbunden"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ 'ON' if value_json.online else 'OFF' }}\",\"device_class\":\"connectivity\","
            "\"entity_category\":\"diagnostic\"", st));
    disco(c, "button", "tare", N_("Tara"),
          S("\"command_topic\":\"%s/cmd/tare\",\"payload_press\":\"PRESS\",\"icon\":\"mdi:scale-balance\"", s_base));
    disco(c, "number", "target_l", N_("Zielgewicht links"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.target_l }}\",\"command_topic\":\"%s/cmd/target_l\","
            "\"min\":0,\"max\":%d,\"step\":1,\"mode\":\"box\",\"unit_of_measurement\":\"g\"", st, s_base, MQTT_HA_TARGET_MAX));
    disco(c, "number", "target_r", N_("Zielgewicht rechts"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.target_r }}\",\"command_topic\":\"%s/cmd/target_r\","
            "\"min\":0,\"max\":%d,\"step\":1,\"mode\":\"box\",\"unit_of_measurement\":\"g\"", st, s_base, MQTT_HA_TARGET_MAX));
#undef S
#undef disco
}

// Discovery of one animal (own device named like the animal); gone = remove its entities
static void publish_discovery_pet(esp_mqtt_client_handle_t c, int pet, bool gone)
{
    char st[80], x[420], b[48], name[CATINFO_NAME_MAX];
    const int u = PET_UNIT + pet;
    dev_base(u, b, sizeof b);
    snprintf(st, sizeof st, "%s/state", b);
    catinfo_get_name(pet, name, sizeof name);
    pet_t pt;
    pets_get(pet, &pt);
    const bool dog = pt.species == PET_DOG;
    const char *DN = gone ? NULL : name, *KN = gone || !kcal_on() ? NULL : name, *MN = gone || !settings_med_on() ? NULL : name;
#define S(fmt, ...) (snprintf(x, sizeof x, fmt, __VA_ARGS__), x)
    disco(c, u, DN, "sensor", "g_today", N_("Gefressen heute"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.g_today }}\",\"unit_of_measurement\":\"g\","
            "\"device_class\":\"weight\",\"state_class\":\"measurement\",\"icon\":\"%s\"", st, dog ? "mdi:dog" : "mdi:cat"));
    disco(c, u, DN, "sensor", "meals_today", N_("Mahlzeiten heute"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.meals_today }}\",\"state_class\":\"measurement\","
            "\"icon\":\"mdi:counter\"", st));
    disco(c, u, DN, "sensor", "last_meal_time", N_("Letzte Mahlzeit"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.last_meal_iso | default(none) }}\",\"device_class\":\"timestamp\"", st));
    disco(c, u, DN, "sensor", "last_feeder", N_("Letzter Napf"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.last_feeder | default(none) }}\",\"icon\":\"mdi:bowl\"", st));
    disco(c, u, KN, "sensor", "kcal_today", N_("Kalorien heute"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.kcal_today | default(none) }}\",\"unit_of_measurement\":\"kcal\","
            "\"state_class\":\"measurement\",\"icon\":\"mdi:fire\"", st));
    disco(c, u, KN, "sensor", "kcal_goal", N_("Tagesziel"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.kcal_goal | default(none) }}\",\"unit_of_measurement\":\"kcal\","
            "\"icon\":\"mdi:target\"", st));
    disco(c, u, KN, "sensor", "kcal_goal_pct", N_("Kalorienziel erreicht"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.kcal_goal_pct | default(none) }}\",\"unit_of_measurement\":\"%%\","
            "\"state_class\":\"measurement\",\"icon\":\"mdi:target\"", st));
    // health (since 1.7.0): medication only with the medication switch on, litter box always
    disco(c, u, MN, "binary_sensor", "med_due", N_("Medikament fällig"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ 'ON' if value_json.med_due else 'OFF' }}\",\"device_class\":\"problem\","
            "\"icon\":\"mdi:pill\"", st));
    disco(c, u, MN, "sensor", "med_next", N_("Nächste Gabe"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.med_next_iso | default(none) }}\",\"device_class\":\"timestamp\","
            "\"icon\":\"mdi:pill\"", st));
    disco(c, u, DN, "sensor", "litter_weight", N_("Gewicht (Klo)"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.litter_weight_g | default(none) }}\",\"unit_of_measurement\":\"g\","
            "\"device_class\":\"weight\",\"state_class\":\"measurement\",\"icon\":\"mdi:scale-bathroom\"", st));
    // since 1.8.0: body weight (profile) and the ideal weight (body condition score or feline BMI)
    disco(c, u, DN, "sensor", "weight", N_("Gewicht"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.weight_g | default(none) }}\",\"unit_of_measurement\":\"g\","
            "\"device_class\":\"weight\",\"state_class\":\"measurement\",\"icon\":\"mdi:weight\"", st));
    disco(c, u, DN, "sensor", "ideal_weight", N_("Idealgewicht"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.ideal_g | default(none) }}\",\"unit_of_measurement\":\"g\","
            "\"device_class\":\"weight\",\"state_class\":\"measurement\",\"icon\":\"mdi:target\"", st));
    // profile, conditions, age, body condition, body fat (1.8.0)
    disco(c, u, DN, "sensor", "profile", N_("Profil"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.profile | default(none) }}\",\"icon\":\"mdi:card-account-details\"", st));
    disco(c, u, DN, "sensor", "conditions", N_("Erkrankungen"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.conditions | default(none) }}\",\"icon\":\"mdi:medical-bag\"", st));
    disco(c, u, DN, "sensor", "age", N_("Alter"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.age_y | default(none) }}\",\"unit_of_measurement\":\"%s\","
            "\"icon\":\"mdi:cake-variant\"", st, T("Jahre")));
    disco(c, u, DN, "sensor", "bcs", N_("Körperzustand"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.bcs | default(none) }}\",\"state_class\":\"measurement\","
            "\"icon\":\"mdi:human-handsdown\"", st));
    disco(c, u, DN, "sensor", "body_fat", N_("Körperfett"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.fat_pct | default(none) }}\",\"unit_of_measurement\":\"%%\","
            "\"state_class\":\"measurement\",\"icon\":\"mdi:scale-balance\"", st));
    disco(c, u, MN, "sensor", "med_last", N_("Letzte Gabe"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.med_last_iso | default(none) }}\",\"device_class\":\"timestamp\","
            "\"icon\":\"mdi:needle\"", st));
    disco(c, u, DN, "sensor", "litter_visits_today", N_("Klo-Besuche heute"),
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.litter_visits_today | default(none) }}\",\"state_class\":\"measurement\","
            "\"icon\":\"mdi:toilet\"", st));
#undef S
}

static uint32_t hash_str(uint32_t h, const char *s)
{
    for (; *s; s++) h = (h ^ (uint8_t)*s) * 16777619u;
    return h;
}

// Discovery for every feeder and animal whose state changed (also removes forgotten feeders and deleted animals)
static void sync_discovery(esp_mqtt_client_handle_t c, bool all)
{
    pets_summary_t sum;
    pets_summary(&sum);
    const bool kon = kcal_on(), mon = settings_med_on();
    for (int d = 0; d < HUB_MAX_DEVS; d++) {
        hub_dev_info_t x;
        bool used = hub_get_dev(d, &x);
        uint32_t key = 0;
        if (used) {
            const uint8_t mask = sum.dev[d].pets & sum.pets;
            char name[120];
            names_of(mask, name, sizeof name);
            key = 2166136261u ^ mask ^ (kon ? 0x100u : 0);
            for (int p = 0; p < PETS_MAX; p++) if (mask >> p & 1) { pet_t pt; pets_get(p, &pt); key = (key ^ pt.species) * 16777619u; }
            key = hash_str(key, name) | 1;
        }
        if (!all && key == s_disco_key[d]) continue;
        if (used) publish_discovery(c, d, false);
        else if (s_disco_key[d] || all) { if (d) publish_discovery(c, d, true); }   // feeder 1 keeps its entities
        s_disco_key[d] = key;
    }
    for (int p = 0; p < PETS_MAX; p++) {
        const int u = PET_UNIT + p;
        uint32_t key = 0;
        if (sum.pets >> p & 1) {
            char name[CATINFO_NAME_MAX];
            catinfo_get_name(p, name, sizeof name);
            pet_t pt;
            pets_get(p, &pt);
            key = hash_str((2166136261u ^ pt.species ^ (kon ? 0x100u : 0) ^ (mon ? 0x200u : 0)) * 16777619u, name) | 1;
        }
        if (!all && key == s_disco_key[u]) continue;
        if (key) publish_discovery_pet(c, p, false);
        else if (s_disco_key[u] || all) publish_discovery_pet(c, p, true);
        s_disco_key[u] = key;
    }
}

// Grams*10 eaten in a log entry, same rule as the statistics (catlog/catstats): net weights after the
// tara, never below 0, a big bowl counts as one bowl. *l10 / *r10: per bowl (big bowl: all on the left).
static int32_t entry_eaten10(const catlog_entry_t *e, int32_t *l10, int32_t *r10)
{
    catlog_eaten10(e, l10, r10);   // tara of the entry's feeder
    return *l10 + *r10;
}

static int32_t entry_kcal10(const catlog_entry_t *e, int32_t l10, int32_t r10, bool *known)
{
    uint16_t kl = pets_food_kcal10(e->dev, 0, (uint32_t)e->unix_t), kr = pets_food_kcal10(e->dev, 1, (uint32_t)e->unix_t);
    *known = !((l10 && !kl) || (r10 && !kr));
    return kcal_meal10(l10, r10, kl, kr);
}

// State as JSON; returns a malloc'ed string
static void add_iso(cJSON *j, const char *k, int64_t t)
{
    if (t <= 1600000000) return;
    char iso[32];
    time_t tt = (time_t)t;
    struct tm tm;
    gmtime_r(&tt, &tm);
    strftime(iso, sizeof iso, "%Y-%m-%dT%H:%M:%S+00:00", &tm);
    cJSON_AddStringToObject(j, k, iso);
}

// Unix time now, 0 while the clock did not come from NTP (before that it is the build time: no "today")
static uint32_t clock_now(void)
{
    time_t now = time(NULL);
    return now >= 1735689600 && net_time_synced() ? (uint32_t)now : 0;
}

// Local day like the health module counts them: days since 2020-01-01 (t from 2020 on; valid until 2099)
static int local_day(uint32_t t)
{
    time_t tt = (time_t)t;
    struct tm tm;
    localtime_r(&tt, &tm);
    const int y = tm.tm_year + 1900;
    return (y - 2020) * 365 + (y - 2017) / 4 + tm.tm_yday;   // + one day for each leap year 2020 .. y-1
}

// Health values of the animals for their state (mqtt task only). Cached: health_days() reads the flash. The litter
// values are read again when health_litter_version() or the day changes; the medication when health_med_version()
// changes, once a minute (a planned time passes without any change) and as soon as the planned time is reached.
typedef struct {
    bool lok, mok, due;
    uint16_t weight_g;      // newest day with a weight (0 = none)
    int16_t day;            // local day the visits belong to (-1 = clock not set: no "today")
    uint8_t visits;         // visits on that day
    uint32_t lver, mver, at, next;   // versions read, time of the medication values, next planned dose
} health_cache_t;
static health_cache_t s_hc[PETS_MAX];

static void health_state(cJSON *j, int pet)
{
    health_cache_t *h = &s_hc[pet];
    const uint32_t now = (uint32_t)time(NULL), today_t = clock_now();
    const int today = today_t ? local_day(today_t) : -1;
    const uint32_t lver = health_litter_version();
    if (!h->lok || h->lver != lver || h->day != today) {
        health_day_t *d = malloc(HEALTH_DAYS * sizeof *d);   // 1.8 KB, only while reading
        if (d) {
            const int n = health_days(pet, d, HEALTH_DAYS);
            int wday = -1;
            h->weight_g = 0;
            h->visits = 0;
            for (int i = 0; i < n; i++) {
                if (d[i].weight_g && d[i].day > wday) { wday = d[i].day; h->weight_g = d[i].weight_g; }
                if (d[i].day == today) h->visits = d[i].visits;
            }
            free(d);
            h->lver = lver;
            h->day = (int16_t)today;
            h->lok = true;
        }
    }
    if (h->lok) {
        if (h->weight_g) cJSON_AddNumberToObject(j, "litter_weight_g", h->weight_g);
        if (h->day >= 0) cJSON_AddNumberToObject(j, "litter_visits_today", h->visits);
    }
    if (!settings_med_on()) { h->mok = false; return; }
    const uint32_t mver = health_med_version();
    if (!h->mok || h->mver != mver || now < h->at || now - h->at >= 60 || (h->next > h->at && now >= h->next)) {
        bool due = false;
        h->next = health_med_next(pet, &due);
        h->due = due;
        h->mver = mver;
        h->at = now;
        h->mok = true;
    }
    cJSON_AddBoolToObject(j, "med_due", h->due);
    add_iso(j, "med_next_iso", h->next);
}

// State of an animal: today, its last meal and its health
static char *pet_state_json(int pet)
{
    pets_summary_t sum;
    pets_summary(&sum);
    const pets_day_t *pd = &sum.pet[pet];
    cJSON *j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "g_today", pd->g10 / 10.0);
    cJSON_AddNumberToObject(j, "meals_today", pd->meals);
    {   // since 1.8.0: weight and ideal weight
        pet_t pp;
        pets_get(pet, &pp);
        if (pp.weight_g) {
            kcal_profile_t k;
            pets_profile_of(pet, &k);
            cJSON_AddNumberToObject(j, "weight_g", pp.weight_g);
            cJSON_AddNumberToObject(j, "ideal_g", kcal_ideal_g(pp.weight_g, &k));
        }
        pet_ext_t x;
        pets_ext_get(pet, &x);
        if (x.ext) {   // "Kater, kastriert, träge, Freigänger"
            const bool dog = pp.species == PET_DOG;
            char pr[96];
            snprintf(pr, sizeof pr, "%s%s%s%s%s",
                     x.sex == 1 ? (dog ? T("Rüde") : T("Kater")) : x.sex == 2 ? (dog ? T("Hündin") : T("Katze")) : (dog ? T("Hund") : T("Katze")),
                     x.neutered == 1 ? T(", kastriert") : x.neutered == 0 ? T(", nicht kastriert") : "",
                     x.activity == 0 ? T(", träge") : x.activity == 2 ? T(", aktiv") : "", x.outdoor ? T(", Freigänger") : "", "");
            cJSON_AddStringToObject(j, "profile", pr);
            kcal_profile_t k;
            pets_profile_of(pet, &k);
            if (k.age_m >= 0) cJSON_AddNumberToObject(j, "age_y", lroundf(k.age_m * 10.0f / 12.0f) / 10.0);
            if (x.bcs) cJSON_AddNumberToObject(j, "bcs", x.bcs);
            const int f10 = pp.species == PET_CAT ? kcal_fat10(x.rib_mm, x.leg_mm) : -1;
            if (f10 >= 0) cJSON_AddNumberToObject(j, "fat_pct", f10 / 10.0);
        }
        cJSON_AddStringToObject(j, "conditions", x.cond[0] ? x.cond : T("keine"));
        if (settings_med_on()) add_iso(j, "med_last_iso", health_med_given_last(pet));
    }
    add_iso(j, "last_meal_iso", pd->last_t);
    if (pd->last_t && pd->last_dev >= 0) cJSON_AddNumberToObject(j, "last_feeder", pd->last_dev + 1);
    if (kcal_on()) {
        const uint32_t goal = pets_goal(pet);
        if (goal) cJSON_AddNumberToObject(j, "kcal_goal", goal);
        if (pd->known) {
            cJSON_AddNumberToObject(j, "kcal_today", pd->kcal10 / 10.0);
            if (goal) cJSON_AddNumberToObject(j, "kcal_goal_pct", (double)lroundf(pd->kcal10 / 10.0f * 100.0f / goal));
        }
    }
    health_state(j, pet);
    char *s = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    return s;
}

static char *state_json(int dev)
{
    if (dev >= PET_UNIT) return pet_state_json(dev - PET_UNIT);
    hub_dev_info_t d;
    bool have = hub_get_dev(dev, &d);
    catlog_entry_t m;
    bool meal = catlog_last_meal(dev, &m);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "online", have && d.online);
    cJSON_AddNumberToObject(j, "left_g", have ? r1(fmaxf(0, d.left_g - d.zero_l)) : 0);
    cJSON_AddNumberToObject(j, "right_g", have ? r1(fmaxf(0, d.right_g - d.zero_r)) : 0);
    cJSON_AddNumberToObject(j, "target_l", have ? d.target_l : 0);
    cJSON_AddNumberToObject(j, "target_r", have ? d.target_r : 0);
    cJSON_AddNumberToObject(j, "battery_v", have ? r1(d.battery_v) : 0);
    cJSON_AddBoolToObject(j, "lid_open", have && d.lid_open);
    cJSON_AddBoolToObject(j, "cat_present", have && d.lid_open && d.lid_animal);
    if (meal) {   // newest lid cycle of the cat with >= 1 g eaten (refills by hand do not count)
        int32_t l10, r10;
        cJSON_AddNumberToObject(j, "last_meal_g", entry_eaten10(&m, &l10, &r10) / 10.0);
        bool kk;
        int32_t k10 = entry_kcal10(&m, l10, r10, &kk);
        if (kk && kcal_on()) cJSON_AddNumberToObject(j, "last_meal_kcal", k10 / 10.0);
        cJSON_AddNumberToObject(j, "last_meal_secs", m.secs);
        add_iso(j, "last_meal_iso", m.unix_t);
    }
    if (kcal_on()) {   // all own animals at this feeder together
        pets_summary_t sum;
        pets_summary(&sum);
        if (sum.dev[dev].known) cJSON_AddNumberToObject(j, "kcal_today", sum.dev[dev].kcal10 / 10.0);
    }
    char *s = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    return s;
}

// .../meal: one message per meal of the own cat (same rule as the statistics: cat closed the lid, >= 1 g
// eaten, no strange cat - see catlog_chip_own)
static void publish_meals(void)
{
    catlog_entry_t e[8];
    int n = catlog_read(e, 8, 0);   // newest first
    if (n <= 0) return;
    if (!s_meal_seq) { s_meal_seq = e[0].seq; return; }   // after the start: only what comes from now on
    for (int i = n - 1; i >= 0; i--) {
        if (e[i].seq <= s_meal_seq) continue;
        s_meal_seq = e[i].seq;
        int32_t l10, r10, eaten10 = entry_eaten10(&e[i], &l10, &r10);
        if (!catstats_is_meal(e[i].action, eaten10) || !catlog_chip_own(e[i].chip)) continue;
        cJSON *j = cJSON_CreateObject();
        cJSON_AddNumberToObject(j, "t", (double)e[i].unix_t);
        cJSON_AddNumberToObject(j, "secs", e[i].secs);
        cJSON_AddNumberToObject(j, "eaten_g", eaten10 / 10.0);
        cJSON_AddNumberToObject(j, "eaten_l", l10 / 10.0);
        cJSON_AddNumberToObject(j, "eaten_r", r10 / 10.0);
        bool kk;
        int32_t k10 = entry_kcal10(&e[i], l10, r10, &kk);
        if (kk && kcal_on()) cJSON_AddNumberToObject(j, "kcal", k10 / 10.0);
        const int pet = pets_meal_pet(&e[i]);
        if (pet >= 0) {   // the animal of the meal (by its chip)
            char nm[CATINFO_NAME_MAX];
            catinfo_get_name(pet, nm, sizeof nm);
            cJSON_AddNumberToObject(j, "pet", pet + 1);
            cJSON_AddStringToObject(j, "pet_name", nm);
        }
        static const uint8_t no_chip[7];
        if (memcmp(e[i].chip, no_chip, 7)) {   // the feeder reported the animal's microchip
            char hex[15];
            for (int k = 0; k < 7; k++) snprintf(hex + 2 * k, 3, "%02x", e[i].chip[k]);
            cJSON_AddStringToObject(j, "chip", hex);
        }
        char *s = cJSON_PrintUnformatted(j);
        cJSON_Delete(j);
        if (s) { pub_dev(s_cli, e[i].dev, "meal", s, false); free(s); }
    }
}

// ---------------------------------------------------------------- commands from Home Assistant
#define LITTER_JSON_MAX 512     // longest .../klo/set message taken (a visit needs < 100 bytes)
#define LITTER_G_MAX 30000      // heaviest body weight taken (g)
#define LITTER_SECS_MAX 3600    // longest visit taken (s)

// Optional number member: missing or null leaves *out as it is; anything but a number within lo..hi = false
static bool opt_num(const cJSON *j, const char *k, double lo, double hi, double *out)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, k);
    if (!v || cJSON_IsNull(v)) return true;
    if (!cJSON_IsNumber(v) || !isfinite(v->valuedouble) || v->valuedouble < lo || v->valuedouble > hi) return false;
    *out = v->valuedouble;
    return true;
}

// cJSON parses recursively: deep nesting (hundreds of levels fit into LITTER_JSON_MAX) would overflow the stack of
// the MQTT task. A visit is one flat object; a few levels of extra members are let through (and ignored).
static bool json_shallow(const char *s, int n)
{
    int depth = 0;
    bool str = false;
    for (int i = 0; i < n; i++) {
        if (str) {
            if (s[i] == '\\') i++;
            else if (s[i] == '"') str = false;
        } else if (s[i] == '"') str = true;
        else if (s[i] == '{' || s[i] == '[') { if (++depth > 8) return false; }
        else if (s[i] == '}' || s[i] == ']') depth--;
    }
    return true;
}

// The message is exactly one JSON value (whitespace around it is fine, anything else is not)
static cJSON *parse_exact(const char *s, int n)
{
    const char *end = NULL;
    cJSON *j = cJSON_ParseWithLengthOpts(s, (size_t)n, &end, false);
    if (!j) return NULL;
    while (end < s + n && (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n')) end++;
    if (end == s + n) return j;
    cJSON_Delete(j);
    return NULL;
}

// .../tierN/klo/set: one litter box visit {t?, weight_g? | weight_kg?, secs?, kind?} (like POST /api/litter without pet)
static void on_litter(int pet, const char *data, int dlen, bool retain)
{
    const char *why = NULL;
    cJSON *j = NULL;
    double t = -1, g = -1, kg = -1, secs = 0;
    uint8_t kind = 0;
    bool weight_only = false;
    const uint32_t now = clock_now();
    if (!catinfo_pet_exists(pet)) why = "no such animal";
    else if (retain) why = "retained: it would count again after every reconnect";
    else if (dlen <= 0 || dlen > LITTER_JSON_MAX) why = "length";
    else if (!json_shallow(data, dlen)) why = "nesting";
    else if (!(j = parse_exact(data, dlen)) || !cJSON_IsObject(j)) why = "no JSON object";
    else if (!opt_num(j, "t", 1577836800.0, now ? now + 3600.0 : 4102444800.0, &t)) why = "t";   // 2020 .. now (+1 h)
    else if (t < 0 && !now) why = "no t and the clock is not set";
    else if (!opt_num(j, "weight_g", 0, LITTER_G_MAX, &g) || !opt_num(j, "weight_kg", 0, LITTER_G_MAX / 1000.0, &kg))
        why = "weight";
    else if (!opt_num(j, "secs", 0, LITTER_SECS_MAX, &secs)) why = "secs";
    else if (cJSON_GetObjectItemCaseSensitive(j, "visit") && !cJSON_IsBool(cJSON_GetObjectItemCaseSensitive(j, "visit"))) why = "visit";
    else {
        weight_only = cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(j, "visit"));   // since 1.10.3: a late weight, no visit
        const cJSON *k = cJSON_GetObjectItemCaseSensitive(j, "kind");
        static const char *const kinds[] = {"urine", "feces", "both"};
        if (k && !cJSON_IsNull(k)) {
            for (int i = 0; i < 3 && !kind; i++) if (cJSON_IsString(k) && !strcmp(k->valuestring, kinds[i])) kind = (uint8_t)(i + 1);
            if (!kind) why = "kind";
        }
    }
    cJSON_Delete(j);
    if (why) {
        ESP_LOGW(TAG, "litter visit ignored (%s): %.*s", why, dlen > 80 ? 80 : dlen, data);
        return;
    }
    const uint32_t at = t >= 0 ? (uint32_t)t : now;
    const uint16_t grams = (uint16_t)lround(g >= 0 ? g : kg >= 0 ? kg * 1000.0 : 0), s = (uint16_t)lround(secs);
    if (weight_only && !grams) { ESP_LOGW(TAG, "litter weight ignored (no weight): %.*s", dlen > 80 ? 80 : dlen, data); return; }
    const bool ok = weight_only ? health_litter_weight(pet, at, grams) : health_litter_visit(pet, at, grams, s, kind);
    if (ok && grams >= 500 && at + 86400 >= now) pets_weight_from_scale(pet, health_scale_weight(pet, at));   // since 1.9.0: recent, not by hand
    ESP_LOGI(TAG, "litter visit: animal %d, t %lu, %u g, %u s, kind %u: %s", pet + 1, (unsigned long)at, grams, s, kind,
             ok ? "saved" : "failed");
    if (ok && s_task) xTaskNotifyGive(s_task);   // new state right away
}

static void on_cmd(const char *topic, int tlen, const char *data, int dlen, bool retain)
{
    char t[96], v[16];
    if (tlen <= 0 || dlen < 0 || tlen >= (int)sizeof t) return;   // nothing we send is that long
    snprintf(t, sizeof t, "%.*s", tlen, topic);
    const size_t bl = strlen(s_base);
    if (strncmp(t, s_base, bl) || t[bl] != '/') return;
    const char *r = t + bl + 1;   // s_base/tierN/klo/set = animal N
    if (!strncmp(r, "tier", 4) && r[4] >= '1' && r[4] <= '0' + PETS_MAX && !strcmp(r + 5, "/klo/set")) {
        on_litter(r[4] - '1', data, dlen, retain);
        return;
    }
    if (retain || dlen >= (int)sizeof v) return;   // a retained tare would run again at every reconnect
    snprintf(v, sizeof v, "%.*s", dlen, data);
    const char *c = strstr(t, "/cmd/");
    if (!c) return;
    int dev = 0;   // s_base/cmd/... = feeder 1, s_base/nN/cmd/... = feeder N
    if (t[bl] == '/' && t[bl + 1] == 'n' && t[bl + 2] >= '2' && t[bl + 2] <= '0' + HUB_MAX_DEVS && t[bl + 3] == '/')
        dev = t[bl + 2] - '1';
    else if (c != t + bl) return;
    c += 5;
    if (!strcmp(c, "tare")) {
        if (strcmp(v, "PRESS")) return;
        ESP_LOGI(TAG, "tara from Home Assistant: %s", hub_cmd_zero(dev, 3) ? "queued" : "failed");
    } else if (!strcmp(c, "target_l") || !strcmp(c, "target_r")) {
        char *end;
        float g = strtof(v, &end);
        while (*end == ' ') end++;
        if (end == v || *end || !isfinite(g) || g < 0 || g > MQTT_HA_TARGET_MAX) {
            ESP_LOGW(TAG, "target from Home Assistant ignored: '%s'", v);
            return;
        }
        hub_cmd_target(dev, c[7] == 'r' ? 1 : 0, g);
    }
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)base;
    esp_mqtt_event_handle_t e = data;
    switch ((esp_mqtt_event_id_t)id) {
    case MQTT_EVENT_CONNECTED: {
        ESP_LOGI(TAG, "connected");
        pub(e->client, "status", "online", true);
        memset(s_disco_key, 0, sizeof s_disco_key);   // the task publishes the discovery of all feeders
        char t[64];
        snprintf(t, sizeof t, "%s/cmd/#", s_base);
        esp_mqtt_client_subscribe(e->client, t, 1);
        snprintf(t, sizeof t, "%s/+/cmd/#", s_base);
        esp_mqtt_client_subscribe(e->client, t, 1);
        snprintf(t, sizeof t, "%s/+/klo/set", s_base);   // litter box visits per animal (tierN)
        esp_mqtt_client_subscribe(e->client, t, 1);
        s_conn = true;
        if (s_task) xTaskNotifyGive(s_task);   // state right away
        break;
    }
    case MQTT_EVENT_DISCONNECTED:
        s_conn = false;
        break;
    case MQTT_EVENT_DATA:
        // a message longer than the buffer comes in parts: no command is that long
        if (e->current_data_offset || e->data_len != e->total_data_len) break;
        on_cmd(e->topic, e->topic_len, e->data, e->data_len, e->retain);
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------- client (task only)
static void client_start(void)
{
    mqtt_ha_load(&s_cfg);
    if (!s_cfg.uri[0]) {
        ESP_LOGI(TAG, "no broker configured (http://opencatfeed.local/mqtt)");
        return;
    }
    if (strncmp(s_cfg.uri, "mqtt://", 7)) {
        ESP_LOGW(TAG, "broker %s: only mqtt:// is supported", s_cfg.uri);
        return;
    }
    snprintf(s_lwt, sizeof s_lwt, "%s/status", s_base);
    esp_mqtt_client_config_t mc = {
        .broker.address.uri = s_cfg.uri,
        .credentials.username = s_cfg.user[0] ? s_cfg.user : NULL,
        .credentials.client_id = s_id,
        .credentials.authentication.password = s_cfg.pass[0] ? s_cfg.pass : NULL,
        .session.last_will = {.topic = s_lwt, .msg = "offline", .qos = 1, .retain = 1},
        .session.keepalive = 60,
        .task.stack_size = 5120,
        .buffer.size = 1024,
        .outbox.limit = 8 * 1024,   // only meals (QoS 1) wait there; never the whole heap
    };
    s_cli = esp_mqtt_client_init(&mc);
    if (!s_cli) { ESP_LOGE(TAG, "client init failed"); return; }
    esp_mqtt_client_register_event(s_cli, ESP_EVENT_ANY_ID, on_event, NULL);
    esp_mqtt_client_start(s_cli);
    ESP_LOGI(TAG, "connecting to %s as %s", s_cfg.uri, s_id);
}

static void client_stop(void)
{
    if (!s_cli) return;
    if (s_conn) pub(s_cli, "status", "offline", true);
    esp_mqtt_client_stop(s_cli);
    esp_mqtt_client_destroy(s_cli);
    s_cli = NULL;
    s_conn = false;
}

// One round of the task: restart on request, then publish meals and the state (on change, every 5 min)
static void tick(void)
{
    if (s_restart) {
        s_restart = false;
        client_stop();
        client_start();
    }
    if (!s_cli || !s_conn) { s_was_conn = false; return; }
    bool fresh = !s_was_conn;
    if (fresh) {   // (re)connected: everything again
        memset(s_last_h, 0, sizeof s_last_h);
        s_was_conn = true;
    }
    sync_discovery(s_cli, fresh);
    publish_meals();
    TickType_t now = xTaskGetTickCount();
    pets_summary_t sum;
    pets_summary(&sum);
    for (int d = 0; d < UNITS; d++) {
        hub_dev_info_t x;
        if (d >= HUB_MAX_DEVS && d < PET_UNIT) continue;
        if (d >= PET_UNIT && !(sum.pets >> (d - PET_UNIT) & 1)) continue;
        if (d > 0 && d < HUB_MAX_DEVS && !hub_get_dev(d, &x)) continue;   // feeder 1 always (as before), the others when paired
        char *s = state_json(d);
        if (!s) continue;
        const uint32_t h = hash_str(2166136261u, s) | 1;
        if (h != s_last_h[d] || now - s_last_full[d] > pdMS_TO_TICKS(300000)) {
            pub_dev(s_cli, d, "state", s, true);
            s_last_h[d] = h; s_last_full[d] = now;
        }
        free(s);
    }
}

static void task(void *arg)
{
    (void)arg;
    client_start();
    ESP_LOGI(TAG, "free heap after MQTT start: %u (min %u)", (unsigned)esp_get_free_heap_size(),
             (unsigned)esp_get_minimum_free_heap_size());
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
        tick();
    }
}

void mqtt_ha_start(void)
{
    if (s_started) return;
    s_started = true;
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(s_id, sizeof s_id, "opencatfeed_%02x%02x%02x", mac[3], mac[4], mac[5]);
    snprintf(s_base, sizeof s_base, "opencatfeed/%02x%02x%02x", mac[3], mac[4], mac[5]);
    s_restart = false;   // the task starts the client itself
    xTaskCreate(task, "mqtt_ha", 5120, NULL, 3, &s_task);   // 4096 left 284 B (stack_free, 1.13.6)
}
