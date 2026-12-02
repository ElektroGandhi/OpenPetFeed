#include "mqtt_ha.h"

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
#include "hub.h"
#include "kcal.h"
#include "pets.h"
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

// publisher state (task), per feeder
static char *s_last[HUB_MAX_DEVS];
static TickType_t s_last_full[HUB_MAX_DEVS];
static bool s_was_conn;
static uint32_t s_meal_seq;   // newest log entry already looked at (0 = none yet)
static uint32_t s_disco_key[HUB_MAX_DEVS];   // name/species/paired state the discovery was sent for (0 = none)

// Feeder 1 keeps the ids and topics of the single-feeder firmware; feeder N > 1 gets "_nN" / "/nN"
static void dev_id(int dev, char *out, size_t n)
{
    if (dev == 0) snprintf(out, n, "%s", s_id);
    else snprintf(out, n, "%s_n%d", s_id, dev + 1);
}
static void dev_base(int dev, char *out, size_t n)
{
    if (dev == 0) snprintf(out, n, "%s", s_base);
    else snprintf(out, n, "%s/n%d", s_base, dev + 1);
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
    esp_mqtt_client_publish(c, t, payload, 0, 1, retain);
}
static void pub(esp_mqtt_client_handle_t c, const char *sub, const char *payload, bool retain) { pub_dev(c, 0, sub, payload, retain); }

static double r1(float v) { return roundf(v * 10.0f) / 10.0; }

// One discovery entity. extra: additional JSON members (without braces), may be "".
static void disco(esp_mqtt_client_handle_t c, int dev, const char *devname, const char *comp, const char *obj, const char *name,
                  const char *extra)
{
    char topic[128], *p, id[28];
    dev_id(dev, id, sizeof id);
    snprintf(topic, sizeof topic, "homeassistant/%s/%s/%s/config", comp, id, obj);
    if (!devname) {   // remove the entity (feeder forgotten)
        esp_mqtt_client_publish(c, topic, "", 0, 1, 1);
        return;
    }
    cJSON *j = cJSON_CreateObject();
    char uid[56];
    snprintf(uid, sizeof uid, "%s_%s", id, obj);
    cJSON_AddStringToObject(j, "name", name);
    cJSON_AddStringToObject(j, "unique_id", uid);
    char avt[64];
    snprintf(avt, sizeof avt, "%s/status", s_base);
    cJSON_AddStringToObject(j, "availability_topic", avt);
    cJSON *dv = cJSON_AddObjectToObject(j, "device");
    cJSON *ids = cJSON_AddArrayToObject(dv, "identifiers");
    cJSON_AddItemToArray(ids, cJSON_CreateString(id));
    cJSON_AddStringToObject(dv, "name", devname);
    cJSON_AddStringToObject(dv, "manufacturer", "OpenCatFeed");
    cJSON_AddStringToObject(dv, "model", "Hub für Feeder Connect (ESP32-C6)");
    cJSON_AddStringToObject(dv, "configuration_url", "http://opencatfeed.local/");
    p = cJSON_PrintUnformatted(j);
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
        esp_mqtt_client_publish(c, topic, full, 0, 1, 1);
        free(full);
    }
    free(p);
}

// Discovery of one feeder; gone = remove its entities
static void publish_discovery(esp_mqtt_client_handle_t c, int dev, bool gone)
{
    char st[80], x[420], b[48], dn[80], name[CATINFO_NAME_MAX];
    dev_base(dev, b, sizeof b);
    snprintf(st, sizeof st, "%s/state", b);
    catinfo_get_name(dev, name, sizeof name);
    pet_t pt;
    pets_get(dev, &pt);
    const bool dog = pt.species == PET_DOG;
    if (dev == 0 && !name[0]) snprintf(dn, sizeof dn, "OpenCatFeed");
    else if (dev == 0) snprintf(dn, sizeof dn, "OpenCatFeed %s", name);
    else snprintf(dn, sizeof dn, "OpenCatFeed Napf %d%s%s", dev + 1, name[0] ? " " : "", name);
    const char *DN = gone ? NULL : dn;
    const char *s_base = b;   // the command topics below belong to this feeder
#define disco(c, comp, obj, nm, extra) disco(c, dev, DN, comp, obj, nm, extra)
#define S(fmt, ...) (snprintf(x, sizeof x, fmt, __VA_ARGS__), x)
    disco(c, "sensor", "weight_l", "Napf links",
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.left_g }}\",\"unit_of_measurement\":\"g\","
            "\"device_class\":\"weight\",\"state_class\":\"measurement\",\"icon\":\"mdi:bowl\"", st));
    disco(c, "sensor", "weight_r", "Napf rechts",
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.right_g }}\",\"unit_of_measurement\":\"g\","
            "\"device_class\":\"weight\",\"state_class\":\"measurement\",\"icon\":\"mdi:bowl\"", st));
    disco(c, "sensor", "battery", "Batterie",
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.battery_v }}\",\"unit_of_measurement\":\"V\","
            "\"device_class\":\"voltage\",\"state_class\":\"measurement\",\"entity_category\":\"diagnostic\"", st));
    // the last_meal_* keys are missing until the first meal: then the entities are "unknown"
    disco(c, "sensor", "last_meal", "Letzte Mahlzeit",
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.last_meal_g | default(none) }}\",\"unit_of_measurement\":\"g\","
            "\"device_class\":\"weight\",\"icon\":\"mdi:food-drumstick\"", st));
    disco(c, "sensor", "last_meal_secs", "Fressdauer",
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.last_meal_secs | default(none) }}\",\"unit_of_measurement\":\"s\","
            "\"device_class\":\"duration\",\"icon\":\"mdi:timer-outline\"", st));
    disco(c, "sensor", "last_meal_time", "Zeit der letzten Mahlzeit",
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.last_meal_iso | default(none) }}\",\"device_class\":\"timestamp\"", st));
    disco(c, "binary_sensor", "lid", "Klappe",
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ 'ON' if value_json.lid_open else 'OFF' }}\",\"device_class\":\"opening\"", st));
    disco(c, "binary_sensor", "cat", dog ? "Hund am Napf" : "Katze am Napf",
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ 'ON' if value_json.cat_present else 'OFF' }}\",\"device_class\":\"occupancy\",\"icon\":\"%s\"",
            st, dog ? "mdi:dog" : "mdi:cat"));
    disco(c, "sensor", "kcal_today", "Kalorien heute",
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.kcal_today | default(none) }}\",\"unit_of_measurement\":\"kcal\","
            "\"state_class\":\"measurement\",\"icon\":\"mdi:fire\"", st));
    disco(c, "sensor", "kcal_goal_pct", "Kalorienziel erreicht",
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.kcal_goal_pct | default(none) }}\",\"unit_of_measurement\":\"%%\","
            "\"state_class\":\"measurement\",\"icon\":\"mdi:target\"", st));
    disco(c, "sensor", "last_meal_kcal", "Kalorien letzte Mahlzeit",
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.last_meal_kcal | default(none) }}\",\"unit_of_measurement\":\"kcal\","
            "\"icon\":\"mdi:food\"", st));
    disco(c, "binary_sensor", "online", "Napf verbunden",
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ 'ON' if value_json.online else 'OFF' }}\",\"device_class\":\"connectivity\","
            "\"entity_category\":\"diagnostic\"", st));
    disco(c, "button", "tare", "Tara",
          S("\"command_topic\":\"%s/cmd/tare\",\"payload_press\":\"PRESS\",\"icon\":\"mdi:scale-balance\"", s_base));
    disco(c, "number", "target_l", "Zielgewicht links",
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.target_l }}\",\"command_topic\":\"%s/cmd/target_l\","
            "\"min\":0,\"max\":%d,\"step\":1,\"mode\":\"box\",\"unit_of_measurement\":\"g\"", st, s_base, MQTT_HA_TARGET_MAX));
    disco(c, "number", "target_r", "Zielgewicht rechts",
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.target_r }}\",\"command_topic\":\"%s/cmd/target_r\","
            "\"min\":0,\"max\":%d,\"step\":1,\"mode\":\"box\",\"unit_of_measurement\":\"g\"", st, s_base, MQTT_HA_TARGET_MAX));
#undef S
#undef disco
}

// Discovery for every feeder whose pairing, name or species changed (also removes forgotten ones)
static void sync_discovery(esp_mqtt_client_handle_t c, bool all)
{
    for (int d = 0; d < HUB_MAX_DEVS; d++) {
        hub_dev_info_t x;
        bool used = hub_get_dev(d, &x);
        char name[CATINFO_NAME_MAX];
        catinfo_get_name(d, name, sizeof name);
        pet_t p;
        pets_get(d, &p);
        uint32_t key = 0;
        if (used) {
            key = 2166136261u ^ p.species;
            for (const char *s = name; *s; s++) key = (key ^ (uint8_t)*s) * 16777619u;
            key |= 1;
        }
        if (!all && key == s_disco_key[d]) continue;
        if (used) publish_discovery(c, d, false);
        else if (s_disco_key[d] || all) { if (d) publish_discovery(c, d, true); }   // feeder 1 keeps its entities
        s_disco_key[d] = key;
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
    pet_t p;
    pets_get(e->dev, &p);
    uint16_t kl = pets_kcal10_at(&p, 0, (uint32_t)e->unix_t), kr = pets_kcal10_at(&p, 1, (uint32_t)e->unix_t);
    *known = !((l10 && !kl) || (r10 && !kr));
    return kcal_meal10(l10, r10, kl, kr);
}

// State as JSON; returns a malloc'ed string
static char *state_json(int dev)
{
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
        if (kk) cJSON_AddNumberToObject(j, "last_meal_kcal", k10 / 10.0);
        cJSON_AddNumberToObject(j, "last_meal_secs", m.secs);
        if (m.unix_t > 1600000000) {
            char iso[32];
            time_t t = (time_t)m.unix_t;
            struct tm tm;
            gmtime_r(&t, &tm);
            strftime(iso, sizeof iso, "%Y-%m-%dT%H:%M:%S+00:00", &tm);
            cJSON_AddStringToObject(j, "last_meal_iso", iso);
        }
    }
    bool known;
    int32_t today10 = pets_kcal_today10(dev, &known);
    uint32_t goal = pets_goal(dev);
    if (known) {
        cJSON_AddNumberToObject(j, "kcal_today", today10 / 10.0);
        if (goal) cJSON_AddNumberToObject(j, "kcal_goal_pct", (double)lroundf(today10 / 10.0f * 100.0f / goal));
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
        if (kk) cJSON_AddNumberToObject(j, "kcal", k10 / 10.0);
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
static void on_cmd(const char *topic, int tlen, const char *data, int dlen)
{
    char t[96], v[16];
    if (tlen <= 0 || dlen < 0 || tlen >= (int)sizeof t || dlen >= (int)sizeof v) return;   // nothing we send is that long
    snprintf(t, sizeof t, "%.*s", tlen, topic);
    snprintf(v, sizeof v, "%.*s", dlen, data);
    const char *c = strstr(t, "/cmd/");
    const size_t bl = strlen(s_base);
    if (!c || strncmp(t, s_base, bl)) return;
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
        s_conn = true;
        if (s_task) xTaskNotifyGive(s_task);   // state right away
        break;
    }
    case MQTT_EVENT_DISCONNECTED:
        s_conn = false;
        break;
    case MQTT_EVENT_DATA:
        on_cmd(e->topic, e->topic_len, e->data, e->data_len);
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
        for (int d = 0; d < HUB_MAX_DEVS; d++) { free(s_last[d]); s_last[d] = NULL; }
        s_was_conn = true;
    }
    sync_discovery(s_cli, fresh);
    publish_meals();
    TickType_t now = xTaskGetTickCount();
    for (int d = 0; d < HUB_MAX_DEVS; d++) {
        hub_dev_info_t x;
        if (d && !hub_get_dev(d, &x)) continue;   // feeder 1 always (as before), the others when paired
        char *s = state_json(d);
        if (!s) continue;
        if (!s_last[d] || strcmp(s, s_last[d]) || now - s_last_full[d] > pdMS_TO_TICKS(300000)) {
            pub_dev(s_cli, d, "state", s, true);
            free(s_last[d]);
            s_last[d] = s;
            s_last_full[d] = now;
        } else {
            free(s);
        }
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
    xTaskCreate(task, "mqtt_ha", 4096, NULL, 3, &s_task);
}
