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
#include "hub.h"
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

// publisher state (task)
static char *s_last;
static TickType_t s_last_full;
static bool s_was_conn;
static uint32_t s_meal_seq;   // newest log entry already looked at (0 = none yet)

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
static void pub(esp_mqtt_client_handle_t c, const char *sub, const char *payload, bool retain)
{
    if (!c) return;
    char t[96];
    snprintf(t, sizeof t, "%s/%s", s_base, sub);
    esp_mqtt_client_publish(c, t, payload, 0, 1, retain);
}

static double r1(float v) { return roundf(v * 10.0f) / 10.0; }

// One discovery entity. extra: additional JSON members (without braces), may be "".
static void disco(esp_mqtt_client_handle_t c, const char *comp, const char *obj, const char *name, const char *extra)
{
    char topic[128], *p;
    snprintf(topic, sizeof topic, "homeassistant/%s/%s/%s/config", comp, s_id, obj);
    cJSON *j = cJSON_CreateObject();
    char uid[48];
    snprintf(uid, sizeof uid, "%s_%s", s_id, obj);
    cJSON_AddStringToObject(j, "name", name);
    cJSON_AddStringToObject(j, "unique_id", uid);
    char avt[64];
    snprintf(avt, sizeof avt, "%s/status", s_base);
    cJSON_AddStringToObject(j, "availability_topic", avt);
    cJSON *dev = cJSON_AddObjectToObject(j, "device");
    cJSON *ids = cJSON_AddArrayToObject(dev, "identifiers");
    cJSON_AddItemToArray(ids, cJSON_CreateString(s_id));
    cJSON_AddStringToObject(dev, "name", "OpenCatFeed");
    cJSON_AddStringToObject(dev, "manufacturer", "OpenCatFeed");
    cJSON_AddStringToObject(dev, "model", "Hub für Feeder Connect (ESP32-C6)");
    cJSON_AddStringToObject(dev, "configuration_url", "http://opencatfeed.local/");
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

static void publish_discovery(esp_mqtt_client_handle_t c)
{
    char st[64], x[420];
    snprintf(st, sizeof st, "%s/state", s_base);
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
    disco(c, "binary_sensor", "cat", "Katze am Napf",
          S("\"state_topic\":\"%s\",\"value_template\":\"{{ 'ON' if value_json.cat_present else 'OFF' }}\",\"device_class\":\"occupancy\",\"icon\":\"mdi:cat\"", st));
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
}

// Grams*10 eaten in a log entry, same rule as the statistics (catlog/catstats): net weights after the
// tara, never below 0, a big bowl counts as one bowl. *l10 / *r10: per bowl (big bowl: all on the left).
static int32_t entry_eaten10(const catlog_entry_t *e, int32_t *l10, int32_t *r10)
{
    hub_dev_info_t d;
    int32_t zl = 0, zr = 0;
    if (hub_get_dev(0, &d)) { zl = lroundf(d.zero_l * 10); zr = lroundf(d.zero_r * 10); }
    int32_t lf = lroundf(e->l_from * 10) - zl, lt = lroundf(e->l_to * 10) - zl;
    int32_t rf = lroundf(e->r_from * 10) - zr, rt = lroundf(e->r_to * 10) - zr;
    int32_t all = catstats_eaten10(e->big_bowl, lf, lt, rf, rt);
    *l10 = e->big_bowl ? all : catstats_eaten10(false, lf, lt, 0, 0);
    *r10 = e->big_bowl ? 0 : catstats_eaten10(false, 0, 0, rf, rt);
    return all;
}

// State as JSON; returns a malloc'ed string
static char *state_json(void)
{
    hub_dev_info_t d;
    bool have = hub_get_dev(0, &d);
    catlog_entry_t m;
    bool meal = catlog_last_meal(&m);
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
        static const uint8_t no_chip[7];
        if (memcmp(e[i].chip, no_chip, 7)) {   // the feeder reported the animal's microchip
            char hex[15];
            for (int k = 0; k < 7; k++) snprintf(hex + 2 * k, 3, "%02x", e[i].chip[k]);
            cJSON_AddStringToObject(j, "chip", hex);
        }
        char *s = cJSON_PrintUnformatted(j);
        cJSON_Delete(j);
        if (s) { pub(s_cli, "meal", s, false); free(s); }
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
    if (!c || strncmp(t, s_base, strlen(s_base))) return;
    c += 5;
    if (!strcmp(c, "tare")) {
        if (strcmp(v, "PRESS")) return;
        ESP_LOGI(TAG, "tara from Home Assistant: %s", hub_cmd_zero(-1, 3) ? "queued" : "failed");
    } else if (!strcmp(c, "target_l") || !strcmp(c, "target_r")) {
        char *end;
        float g = strtof(v, &end);
        while (*end == ' ') end++;
        if (end == v || *end || !isfinite(g) || g < 0 || g > MQTT_HA_TARGET_MAX) {
            ESP_LOGW(TAG, "target from Home Assistant ignored: '%s'", v);
            return;
        }
        hub_cmd_target(-1, c[7] == 'r' ? 1 : 0, g);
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
        publish_discovery(e->client);
        char t[64];
        snprintf(t, sizeof t, "%s/cmd/#", s_base);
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
    if (!s_was_conn) {   // (re)connected: everything again
        free(s_last);
        s_last = NULL;
        s_was_conn = true;
    }
    publish_meals();
    char *s = state_json();
    if (!s) return;
    TickType_t now = xTaskGetTickCount();
    if (!s_last || strcmp(s, s_last) || now - s_last_full > pdMS_TO_TICKS(300000)) {
        pub(s_cli, "state", s, true);
        free(s_last);
        s_last = s;
        s_last_full = now;
    } else {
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
    xTaskCreate(task, "mqtt_ha", 4096, NULL, 3, &s_task);
}
