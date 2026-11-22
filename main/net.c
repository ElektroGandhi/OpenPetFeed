// Wi-Fi: station in the home network, or the setup network "OpenCatFeed-Setup" for entering the
// Wi-Fi data. The setup network has a per-device password (random, kept in NVS, shown on the
// display's hub page and in the serial log). It opens
//   - when no Wi-Fi is stored (setup mode, access point only), and
//   - as a fallback when the stored home Wi-Fi cannot be reached (FALLBACK_AFTER failed attempts):
//     then the station keeps retrying in the background (every minute, not while someone is
//     connected to the setup network) and the setup network closes again once the home Wi-Fi is back.
// Also: mDNS name "opencatfeed", SNTP time, coexistence with the feeder radio.
#include "mqtt_ha.h"
#include "net.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include "esp_coexist.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mdns.h"
#include "nvs.h"

static const char *TAG = "net";

#define SETUP_SSID "OpenCatFeed-Setup"
#define HOSTNAME   "opencatfeed"
#define FALLBACK_AFTER 6          // failed connection attempts before the setup network opens
#define RETRY_FAST_MS 1000
#define RETRY_SLOW_MS 5000
#define RETRY_FALLBACK_MS 60000   // while the setup network is open (each attempt makes it hop channels)

#define EV_DISCONNECTED (1u << 0)
#define EV_GOT_IP       (1u << 1)
#define EV_AP_CLIENT    (1u << 2)

static volatile net_state_t s_state = NET_OFF;
static char s_ip[16];
static char s_ssid[33];
static char s_pass[65];
static char s_setup_pass[16];
static bool s_sntp_started;
static esp_netif_t *s_ap_netif;
static TaskHandle_t s_task;
static volatile bool s_ap_on;          // setup network is open
static volatile int s_ap_clients;
static int s_fail;                     // failed connection attempts in a row

// networks seen by the last scan (offered on the setup page)
#define NET_SCAN_MAX 16
static char s_scan[NET_SCAN_MAX][33];
static int s_scan_n;

net_state_t net_state(void) { return s_state; }
const char *net_ip(void) { return s_ip; }
const char *net_ssid(void) { return s_ssid; }
const char *net_setup_ssid(void) { return SETUP_SSID; }
const char *net_setup_pass(void) { return s_setup_pass; }
bool net_setup_active(void) { return s_ap_on; }
bool net_time_valid(void) { return time(NULL) > 1735689600; }   // after 2025-01-01

int net_scan_results(char (*out)[33], int max)
{
    int n = s_scan_n < max ? s_scan_n : max;
    for (int i = 0; i < n; i++) memcpy(out[i], s_scan[i], 33);
    return n;
}

uint32_t net_setup_ip(void)
{
    esp_netif_ip_info_t ip;
    if (!s_ap_on || !s_ap_netif || esp_netif_get_ip_info(s_ap_netif, &ip) != ESP_OK) return 0;
    return ip.ip.addr;
}

// ---------------------------------------------------------------- persistence
// Setup password: 10 random characters without look-alikes (no 0/o, 1/l/i), "xxxxx-xxxxx".
static void make_setup_pass(char *out)
{
    static const char abc[] = "abcdefghjkmnpqrstuvwxyz23456789";
    int o = 0;
    for (int i = 0; i < 10; i++) {
        if (i == 5) out[o++] = '-';
        out[o++] = abc[esp_random() % (sizeof abc - 1)];
    }
    out[o] = 0;
}

static void load_config(void)
{
    nvs_handle_t h;
    s_ssid[0] = s_pass[0] = s_setup_pass[0] = 0;
    if (nvs_open("net", NVS_READWRITE, &h) != ESP_OK) {
        make_setup_pass(s_setup_pass);   // NVS broken: at least a password for this boot
        return;
    }
    size_t n = sizeof s_ssid;
    if (nvs_get_str(h, "ssid", s_ssid, &n) != ESP_OK) s_ssid[0] = 0;
    n = sizeof s_pass;
    if (nvs_get_str(h, "pass", s_pass, &n) != ESP_OK) s_pass[0] = 0;
    n = sizeof s_setup_pass;
    if (nvs_get_str(h, "setup_pw", s_setup_pass, &n) != ESP_OK || strlen(s_setup_pass) < 8) {
        make_setup_pass(s_setup_pass);   // first start: stays the same from now on
        nvs_set_str(h, "setup_pw", s_setup_pass);
        nvs_commit(h);
    }
    nvs_close(h);
}

void net_save_and_restart(const char *ssid, const char *pass)
{
    nvs_handle_t h;
    if (nvs_open("net", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_str(h, "ssid", ssid);
        nvs_set_str(h, "pass", pass);
        nvs_commit(h);
        nvs_close(h);
    }
    ESP_LOGI(TAG, "Wi-Fi saved, restarting");
    vTaskDelay(pdMS_TO_TICKS(1500));   // let the HTTP response go out
    esp_restart();
}

void net_forget_and_restart(void)
{
    nvs_handle_t h;
    if (nvs_open("net", NVS_READWRITE, &h) == ESP_OK) {
        nvs_erase_key(h, "ssid");
        nvs_erase_key(h, "pass");
        nvs_commit(h);
        nvs_close(h);
    }
    vTaskDelay(pdMS_TO_TICKS(1500));
    esp_restart();
}

// ---------------------------------------------------------------- services
static void start_services_once(void)
{
    static bool done;
    if (done) return;
    done = true;
    // Wi-Fi and the feeder radio share the 2.4 GHz front end: let the coexistence arbiter
    // time-slice them (same call as Espressif's Thread border router example)
#if CONFIG_ESP_COEX_SW_COEXIST_ENABLE
    esp_coex_wifi_i154_enable();
#endif
    mdns_init();
    mdns_hostname_set(HOSTNAME);
    mdns_instance_name_set("OpenCatFeed");
    mdns_service_add(NULL, "_http", "_tcp", 80, NULL, 0);
}

// Scan once (station interface must be up), strongest networks first, no duplicates
static void scan_networks(void)
{
    wifi_scan_config_t sc = {.show_hidden = false};
    if (esp_wifi_scan_start(&sc, true) != ESP_OK) return;
    uint16_t n = 20;
    static wifi_ap_record_t rec[20];
    if (esp_wifi_scan_get_ap_records(&n, rec) != ESP_OK) return;
    s_scan_n = 0;
    for (int i = 0; i < n && s_scan_n < NET_SCAN_MAX; i++) {   // the driver sorts by signal strength
        const char *ss = (const char *)rec[i].ssid;
        if (!ss[0]) continue;
        bool dup = false;
        for (int k = 0; k < s_scan_n && !dup; k++) dup = !strcmp(s_scan[k], ss);
        if (!dup) snprintf(s_scan[s_scan_n++], 33, "%s", ss);
    }
    ESP_LOGI(TAG, "scan: %d networks", s_scan_n);
}

static void ap_config(void)
{
    wifi_config_t ac = {0};
    strcpy((char *)ac.ap.ssid, SETUP_SSID);
    ac.ap.ssid_len = strlen(SETUP_SSID);
    strcpy((char *)ac.ap.password, s_setup_pass);
    ac.ap.authmode = WIFI_AUTH_WPA2_PSK;
    ac.ap.max_connection = 2;
    ac.ap.channel = 6;
    esp_wifi_set_config(WIFI_IF_AP, &ac);
}

static void fallback_ap(bool on)
{
    if (on == s_ap_on) return;
    if (on) {
        scan_networks();
        esp_wifi_set_mode(WIFI_MODE_APSTA);
        ap_config();
        s_ap_on = true;
        ESP_LOGW(TAG, "home Wi-Fi %s unreachable: setup network %s open, password %s, http://192.168.4.1",
                 s_ssid, SETUP_SSID, s_setup_pass);
    } else {
        esp_wifi_set_mode(WIFI_MODE_STA);
        s_ap_on = false;
        s_ap_clients = 0;
        ESP_LOGI(TAG, "home Wi-Fi back, setup network closed");
    }
}

// Station connection attempts (paced) and the fallback setup network
static void net_task(void *arg)
{
    (void)arg;
    int64_t retry_at = esp_timer_get_time();   // first attempt right away
    for (;;) {
        uint32_t ev = 0;
        xTaskNotifyWait(0, UINT32_MAX, &ev, pdMS_TO_TICKS(500));
        int64_t now = esp_timer_get_time();
        if (ev & EV_GOT_IP) {
            s_fail = 0;
            retry_at = 0;
        }
        if (ev & EV_DISCONNECTED) {
            s_fail++;
            if (s_fail >= FALLBACK_AFTER) fallback_ap(true);
            int ms = s_ap_on ? RETRY_FALLBACK_MS : s_fail < 5 ? RETRY_FAST_MS : RETRY_SLOW_MS;
            retry_at = now + (int64_t)ms * 1000;
        }
        if (retry_at && now >= retry_at) {
            if (s_ap_clients > 0) {
                retry_at = now + 30000000;   // someone is on the setup page: do not hop channels now
            } else {
                retry_at = 0;
                if (esp_wifi_connect() != ESP_OK) retry_at = now + (int64_t)RETRY_FAST_MS * 1000;   // not ready yet
            }
        }
        if (s_ap_on && s_state == NET_CONNECTED && s_ap_clients == 0) fallback_ap(false);
    }
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *d = data;
        if (s_state == NET_CONNECTED) ESP_LOGW(TAG, "Wi-Fi lost (reason %d), reconnecting", d->reason);
        else ESP_LOGI(TAG, "connect to %s failed (reason %d)", s_ssid, d->reason);
        s_state = NET_CONNECTING;
        s_ip[0] = 0;
        if (s_task) xTaskNotify(s_task, EV_DISCONNECTED, eSetBits);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *e = data;
        snprintf(s_ip, sizeof s_ip, IPSTR, IP2STR(&e->ip_info.ip));
        s_state = NET_CONNECTED;
        ESP_LOGI(TAG, "connected to %s, IP %s", s_ssid, s_ip);
        start_services_once();
        mqtt_ha_start();   // Home Assistant (only if a broker is configured on /mqtt)
        if (!s_sntp_started) {
            s_sntp_started = true;
            esp_sntp_config_t c = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
            esp_netif_sntp_init(&c);
        }
        if (s_task) xTaskNotify(s_task, EV_GOT_IP, eSetBits);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_START) {
        start_services_once();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STACONNECTED) {
        s_ap_clients++;
        if (s_task) xTaskNotify(s_task, EV_AP_CLIENT, eSetBits);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STADISCONNECTED) {
        if (s_ap_clients > 0) s_ap_clients--;
        if (s_task) xTaskNotify(s_task, EV_AP_CLIENT, eSetBits);
    }
}

// ---------------------------------------------------------------- start
void net_start(void)
{
    load_config();
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);   // Europe/Berlin, for day boundaries
    tzset();

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_t *sta = esp_netif_create_default_wifi_sta();
    esp_netif_set_hostname(sta, HOSTNAME);
    s_ap_netif = esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));

    if (s_ssid[0]) {
        wifi_config_t wc = {0};
        strncpy((char *)wc.sta.ssid, s_ssid, sizeof wc.sta.ssid);
        strncpy((char *)wc.sta.password, s_pass, sizeof wc.sta.password);
        wc.sta.threshold.authmode = s_pass[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
        wc.sta.pmf_cfg.capable = true;
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wc));
        s_state = NET_CONNECTING;
        ESP_ERROR_CHECK(esp_wifi_start());
        ESP_LOGI(TAG, "connecting to %s (setup network password, if needed later: %s)", s_ssid, s_setup_pass);
        xTaskCreate(net_task, "net", 4096, NULL, 3, &s_task);   // scan + Wi-Fi API calls: keep some headroom
    } else {
        // setup mode: look for networks first (offered on the setup page), then open the access point
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
        ESP_ERROR_CHECK(esp_wifi_start());
        scan_networks();
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
        ap_config();
        s_ap_on = true;
        s_state = NET_SETUP;
        snprintf(s_ip, sizeof s_ip, "192.168.4.1");
        ESP_LOGI(TAG, "setup network %s open, password %s, then http://192.168.4.1", SETUP_SSID, s_setup_pass);
    }
}
