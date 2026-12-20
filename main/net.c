// Wi-Fi: station in the home network, or the setup network "OpenCatFeed-Setup" for entering the
// Wi-Fi data. The setup network has a per-device password (random, kept in NVS, shown on the
// display's hub page and in the serial log).
//
// The C6 cannot accept clients on its own access point while the 802.15.4 receiver listens all the
// time (ESP-IDF coexistence table: SoftAP + Thread/Zigbee router = not supported; seen on the real
// board: phones did not get in). So the setup network only exists in a *setup window* of
// SETUP_WINDOW_S at boot, and the feeder radio waits until it is over (main.c: net_setup_wait()).
// The window opens
//   - when no Wi-Fi is stored (unless the user chose "without Wi-Fi" on the display), and
//   - after a long press on the Wi-Fi text of the display's hub page (restart into the window).
// A long press during the window ends it early. Without new Wi-Fi data the board then restarts
// into the stored home Wi-Fi, or stays without Wi-Fi.
//
// Station: back-off between attempts (each one scans and takes airtime from the feeder radio,
// which shares the antenna) and a watchdog for attempts that hang without any event.
// Also: mDNS name "opencatfeed", SNTP time, coexistence with the feeder radio.
#include "mqtt_ha.h"
#include "net.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp_coexist.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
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
#define SETUP_WINDOW_S 600     // setup network stays open 10 min, then the feeder radio starts
#define WATCH_S 45             // a connect attempt without any event for this long is restarted

static volatile net_state_t s_state = NET_OFF;
static char s_ip[16];
static char s_ssid[33];
static char s_pass[65];
static char s_setup_pass[16];
static bool s_sntp_started;
static esp_netif_t *s_ap_netif;
static volatile int64_t s_setup_until;  // esp_timer time when the setup window closes (0 = none)
static volatile bool s_setup_ended;     // ended early on the display
static uint8_t s_retry;                 // failed station connects in a row (back-off)
static esp_timer_handle_t s_retry_timer;
static volatile int64_t s_attempt_us;   // start of the current connect attempt (0 = none running)

// networks seen by the scan at the start of the setup window (offered on the setup page)
#define NET_SCAN_MAX 16
static char s_scan[NET_SCAN_MAX][33];
static int s_scan_n;

net_state_t net_state(void) { return s_state; }
const char *net_ip(void) { return s_ip; }
const char *net_ssid(void) { return s_ssid; }
const char *net_setup_ssid(void) { return SETUP_SSID; }
const char *net_setup_pass(void) { return s_setup_pass; }
bool net_setup_active(void) { return s_state == NET_SETUP; }
uint8_t net_failed_attempts(void) { return s_retry; }
bool net_time_valid(void) { return time(NULL) > 1735689600; }   // after 2025-01-01

static volatile bool s_time_synced;
static void on_time_sync(struct timeval *tv) { (void)tv; s_time_synced = true; }
bool net_time_synced(void) { return s_time_synced; }

int net_scan_results(char (*out)[33], int max)
{
    int n = s_scan_n < max ? s_scan_n : max;
    for (int i = 0; i < n; i++) memcpy(out[i], s_scan[i], 33);
    return n;
}

uint32_t net_setup_ip(void)
{
    esp_netif_ip_info_t ip;
    if (s_state != NET_SETUP || !s_ap_netif || esp_netif_get_ip_info(s_ap_netif, &ip) != ESP_OK) return 0;
    return ip.ip.addr;
}

uint32_t net_setup_remaining(void)
{
    if (s_state != NET_SETUP || !s_setup_until) return 0;
    int64_t left = s_setup_until - esp_timer_get_time();
    return left > 0 ? (uint32_t)((left + 999999) / 1000000) : 0;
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

// NVS flags: "setup" = open the setup window at the next start (one-shot),
// "offline" = no Wi-Fi wanted, do not open the window by itself
static void set_flag(const char *key, uint8_t v)
{
    nvs_handle_t h;
    if (nvs_open("net", NVS_READWRITE, &h) != ESP_OK) return;
    if (v) nvs_set_u8(h, key, v);
    else nvs_erase_key(h, key);
    nvs_commit(h);
    nvs_close(h);
}

static bool take_flag(const char *key, bool erase)
{
    nvs_handle_t h;
    uint8_t f = 0;
    if (nvs_open("net", NVS_READWRITE, &h) != ESP_OK) return false;
    if (nvs_get_u8(h, key, &f) == ESP_OK && f && erase) {
        nvs_erase_key(h, key);
        nvs_commit(h);
    }
    nvs_close(h);
    return f != 0;
}

void net_save_and_restart(const char *ssid, const char *pass)
{
    nvs_handle_t h;
    if (nvs_open("net", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_str(h, "ssid", ssid);
        nvs_set_str(h, "pass", pass);
        nvs_erase_key(h, "offline");
        nvs_set_u8(h, "app", 1);   // Wi-Fi entered (setup page, USB console): the app is wanted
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
        nvs_erase_key(h, "offline");
        nvs_commit(h);
        nvs_close(h);
    }
    vTaskDelay(pdMS_TO_TICKS(1500));
    esp_restart();
}

// NVS "net"/"app": 1 = app (Wi-Fi) on, 0 = off; missing = on when a Wi-Fi network is stored (boards before 1.7.0)
static int8_t s_app = -1;
bool net_app_on(void)
{
    if (s_app < 0) {
        nvs_handle_t h;
        uint8_t v = 0;
        bool have = false;
        if (nvs_open("net", NVS_READONLY, &h) == ESP_OK) {
            have = nvs_get_u8(h, "app", &v) == ESP_OK;
            if (!have) { size_t n = sizeof s_ssid; char ss[33]; v = nvs_get_str(h, "ssid", ss, &n) == ESP_OK && ss[0]; }
            nvs_close(h);
        }
        s_app = v ? 1 : 0;
    }
    return s_app == 1;
}

void net_app_set_and_restart(bool on)
{
    nvs_handle_t h;
    if (nvs_open("net", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u8(h, "app", on ? 1 : 0);
        if (on) nvs_erase_key(h, "offline");
        nvs_commit(h);
        nvs_close(h);
    }
    load_config();
    if (on && !s_ssid[0]) set_flag("setup", 1);   // no network yet: open the setup window
    ESP_LOGI(TAG, "app %s, restarting", on ? "on" : "off");
    vTaskDelay(pdMS_TO_TICKS(800));                // let an HTTP response or the display go out
    esp_restart();
}

void net_open_setup_and_restart(void)
{
    set_flag("setup", 1);
    ESP_LOGI(TAG, "setup window requested, restarting");
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();
}

void net_setup_end(void)
{
    if (s_state != NET_SETUP) return;
    if (!s_ssid[0]) set_flag("offline", 1);   // the user wants no Wi-Fi: no setup window at the next start
    s_setup_ended = true;
}

void net_setup_wait(void)
{
    while (s_state == NET_SETUP && !s_setup_ended && net_setup_remaining() > 0) vTaskDelay(pdMS_TO_TICKS(500));
    if (s_state != NET_SETUP) return;
    // window over without new Wi-Fi data
    s_setup_until = 0;
    if (s_ssid[0]) {             // a network is stored: back to normal station mode
        ESP_LOGI(TAG, "setup window closed, restarting into station mode");
        esp_restart();
    }
    ESP_LOGI(TAG, "setup window closed, Wi-Fi off, feeder radio starts");
    esp_wifi_stop();
    s_ip[0] = 0;
    s_state = NET_OFF;
}

// ---------------------------------------------------------------- services
#ifndef OCF_MDNS_VARIANT
#define OCF_MDNS_VARIANT "milow"   // the light builds set "light-c5" / "light-c6"
#endif
// mDNS starts after the station got its IP: it missed that event and stays silent on the interface (15.12.2026,
// "opencatfeed.local" is answered by the router only). This switches it on - not called yet (see start_services_once).
void net_mdns_announce(void)
{
    static const char *const ifk[] = {"WIFI_STA_DEF", "WIFI_AP_DEF"};
    for (int i = 0; i < 2; i++) {
        esp_netif_t *n = esp_netif_get_handle_from_ifkey(ifk[i]);
        esp_netif_ip_info_t ip;
        if (n && esp_netif_get_ip_info(n, &ip) == ESP_OK && ip.ip.addr)
            mdns_netif_action(n, MDNS_EVENT_ENABLE_IP4 | MDNS_EVENT_ANNOUNCE_IP4);
    }
}

static void start_services_once(void)
{
    static bool done;
    if (done) return;
    done = true;
    mdns_init();
    mdns_hostname_set(HOSTNAME);
    mdns_instance_name_set("OpenCatFeed");
    mdns_service_add(NULL, "_http", "_tcp", 80, NULL, 0);
    // no own mDNS service yet (15.12.2026): mDNS answers no queries here, Home Assistant finds the hub by DHCP
    // mDNS starts after the station got its IP (or the AP started): it missed those events and would stay silent on
    // that interface (found 15.12.2026 - "opencatfeed.local" was answered by the router only). Tell it now.
    // not net_mdns_announce() yet: switched on (15.12.2026) the hub announced itself but answered no queries; whether it
    // costs Wi-Fi time is not settled (the slow link measured then was the same with 1.11.0). Light retests it.
}

// Scan once (station interface must be up), strongest networks first, no duplicates
static void scan_networks(void)
{
    wifi_scan_config_t sc = {.show_hidden = false};
    if (esp_wifi_scan_start(&sc, true) != ESP_OK) return;
    uint16_t n = 20;
    wifi_ap_record_t *rec = malloc(n * sizeof *rec);   // 1.9 KB only while the setup window scans (was static)
    if (!rec || esp_wifi_scan_get_ap_records(&n, rec) != ESP_OK) { free(rec); return; }
    s_scan_n = 0;
    for (int i = 0; i < n && s_scan_n < NET_SCAN_MAX; i++) {   // the driver sorts by signal strength
        const char *ss = (const char *)rec[i].ssid;
        if (!ss[0]) continue;
        bool dup = false;
        for (int k = 0; k < s_scan_n && !dup; k++) dup = !strcmp(s_scan[k], ss);
        if (!dup) snprintf(s_scan[s_scan_n++], 33, "%s", ss);
    }
    free(rec);
    ESP_LOGI(TAG, "scan: %d networks", s_scan_n);
}

static uint16_t s_drops;   // since 1.12.0: lost connections since boot
uint16_t net_wifi_drops(void) { return s_drops; }
bool net_wifi_link(int8_t *rssi, uint8_t *channel)
{
    wifi_ap_record_t ap;
    if (s_state != NET_CONNECTED || esp_wifi_sta_get_ap_info(&ap) != ESP_OK) return false;
    *rssi = ap.rssi;
    *channel = ap.primary;
    return true;
}

// ---------------------------------------------------------------- station: back-off and watchdog
static void connect_now(void)
{
    s_attempt_us = esp_timer_get_time();
    esp_wifi_connect();
}

static void retry_cb(void *arg) { connect_now(); }

// An attempt can hang between "auth" and "assoc" without any event (seen on the real board after an
// update). Without a DISCONNECTED event the back-off retry never starts, so an attempt that runs
// longer than WATCH_S is cancelled; the resulting DISCONNECTED event schedules the retry.
static void watch_cb(void *arg)
{
    if (s_state == NET_CONNECTING && s_attempt_us && esp_timer_get_time() - s_attempt_us > WATCH_S * 1000000LL) {
        ESP_LOGW(TAG, "Wi-Fi connect hangs, starting over");
        s_attempt_us = 0;
        esp_wifi_disconnect();
    }
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (s_state == NET_CONNECTING) connect_now();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_state == NET_CONNECTED && s_drops < 65535) s_drops++;   // since 1.12.0: for /api/storage
        if (s_state == NET_SETUP || s_state == NET_OFF) return;
        const wifi_event_sta_disconnected_t *d = data;
        if (s_state == NET_CONNECTED) ESP_LOGW(TAG, "Wi-Fi lost, reconnecting");
        s_state = NET_CONNECTING;
        s_ip[0] = 0;
        s_attempt_us = 0;
        // back off: every attempt scans and takes airtime from the feeder radio (shared antenna)
        static const uint16_t wait_s[] = {2, 5, 10, 30, 60, 120, 300};
        uint32_t w = wait_s[s_retry < 6 ? s_retry : 6];
        if (s_retry < 255) s_retry++;
        ESP_LOGW(TAG, "Wi-Fi %s not connected (reason %d), next try in %lu s", s_ssid, d->reason, (unsigned long)w);
        esp_timer_start_once(s_retry_timer, (uint64_t)w * 1000000);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *e = data;
        snprintf(s_ip, sizeof s_ip, IPSTR, IP2STR(&e->ip_info.ip));
        s_state = NET_CONNECTED;
        s_retry = 0;
        s_attempt_us = 0;
        ESP_LOGI(TAG, "connected to %s, IP %s", s_ssid, s_ip);
        start_services_once();
        mqtt_ha_start();   // Home Assistant (only if a broker is configured on /mqtt)
        if (!s_sntp_started) {
            s_sntp_started = true;
            esp_sntp_config_t c = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
            c.sync_cb = on_time_sync;
            esp_netif_sntp_init(&c);
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_START) {
        start_services_once();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STACONNECTED) {
        const wifi_event_ap_staconnected_t *e = data;
        ESP_LOGI(TAG, "setup: phone " MACSTR " connected", MAC2STR(e->mac));
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STADISCONNECTED) {
        const wifi_event_ap_stadisconnected_t *e = data;
        ESP_LOGI(TAG, "setup: phone " MACSTR " left, reason %d", MAC2STR(e->mac), e->reason);
    } else if (base == IP_EVENT && id == IP_EVENT_AP_STAIPASSIGNED) {
        const ip_event_ap_staipassigned_t *e = data;
        ESP_LOGI(TAG, "setup: phone got " IPSTR, IP2STR(&e->ip));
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
    if (!net_app_on()) {   // app switched off on the display: no Wi-Fi at all (no driver, saves RAM and airtime)
        take_flag("setup", true);
        ESP_LOGI(TAG, "app off: no Wi-Fi (display hub page: App on)");
        return;
    }
    esp_netif_t *sta = esp_netif_create_default_wifi_sta();
    esp_netif_set_hostname(sta, HOSTNAME);
    s_ap_netif = esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_AP_STAIPASSIGNED, on_event, NULL));

    bool requested = take_flag("setup", true);           // long press on the display (one-shot)
    bool offline = !s_ssid[0] && take_flag("offline", false);
    if (s_ssid[0] && !requested) {
        const esp_timer_create_args_t ta = {.callback = retry_cb, .name = "wifi_retry"};
        ESP_ERROR_CHECK(esp_timer_create(&ta, &s_retry_timer));
        static esp_timer_handle_t watch;
        const esp_timer_create_args_t wa = {.callback = watch_cb, .name = "wifi_watch"};
        if (esp_timer_create(&wa, &watch) == ESP_OK) esp_timer_start_periodic(watch, 10 * 1000000);
        wifi_config_t wc = {0};
        strncpy((char *)wc.sta.ssid, s_ssid, sizeof wc.sta.ssid);
        strncpy((char *)wc.sta.password, s_pass, sizeof wc.sta.password);
        wc.sta.threshold.authmode = s_pass[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
        wc.sta.pmf_cfg.capable = true;
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
        if (esp_wifi_set_config(WIFI_IF_STA, &wc) != ESP_OK) { set_flag("setup", 1); esp_restart(); }   // no boot loop
        s_state = NET_CONNECTING;
#if CONFIG_ESP_COEX_SW_COEXIST_ENABLE
        // Wi-Fi and the feeder radio share the 2.4 GHz front end. The arbiter must run before the first
        // connect, otherwise the always-listening 802.15.4 receiver leaves Wi-Fi no time to hear any
        // access point (connect fails with reason 201).
        esp_coex_wifi_i154_enable();
#endif
        ESP_ERROR_CHECK(esp_wifi_start());   // STA_START event -> first attempt
        ESP_LOGI(TAG, "connecting to %s (setup network password, if needed later: %s)", s_ssid, s_setup_pass);
    } else if (offline) {
        ESP_LOGI(TAG, "no Wi-Fi (chosen on the display); long press on the hub page opens the setup network");
    } else {
        // setup window: look for networks first (offered on the setup page), then open the access point
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
        ESP_ERROR_CHECK(esp_wifi_start());
        scan_networks();
        wifi_config_t ac = {0};
        strcpy((char *)ac.ap.ssid, SETUP_SSID);
        ac.ap.ssid_len = strlen(SETUP_SSID);
        strcpy((char *)ac.ap.password, s_setup_pass);
        ac.ap.authmode = WIFI_AUTH_WPA2_PSK;
        ac.ap.max_connection = 2;
        ac.ap.channel = 6;
        ac.ap.pmf_cfg.required = false;
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ac));
        // plain 802.11 b/g/n: some phones fail to associate with the C6's Wi-Fi 6 (11ax) access point
        ESP_ERROR_CHECK(esp_wifi_set_protocol(WIFI_IF_AP, WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N));
        s_setup_until = esp_timer_get_time() + (int64_t)SETUP_WINDOW_S * 1000000;
        s_state = NET_SETUP;
        snprintf(s_ip, sizeof s_ip, "192.168.4.1");
        ESP_LOGI(TAG, "setup network %s open for %d min, password %s, then http://192.168.4.1",
                 SETUP_SSID, SETUP_WINDOW_S / 60, s_setup_pass);
    }
}
