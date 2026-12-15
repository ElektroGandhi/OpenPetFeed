// Wi-Fi: station in the home network, or the setup network in a setup window at boot (feeder radio
// paused meanwhile, see net.c), mDNS name "opencatfeed", SNTP time.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    NET_OFF,
    NET_SETUP,          // setup window: own access point "OpenCatFeed-Setup" for entering Wi-Fi data
    NET_CONNECTING,
    NET_CONNECTED,
} net_state_t;

// After NVS init. Without stored Wi-Fi (or when a setup was requested) this opens the setup window:
// Wi-Fi only, because the C6 cannot accept clients on its access point while the 802.15.4 radio
// listens continuously. The caller must not start the feeder radio until net_setup_wait() returns.
void net_start(void);
// since 1.12.0: Wi-Fi link for /api/storage (diagnosis of a slow web app): signal of the access point, its channel,
// lost connections since boot. false = not connected.
bool net_wifi_link(int8_t *rssi, uint8_t *channel);
uint16_t net_wifi_drops(void);
void net_mdns_announce(void);   // since 1.12.0: switch mDNS on and announce - not called yet (net.c)
void net_setup_wait(void);                  // blocks while the setup window is open
uint32_t net_setup_remaining(void);         // seconds left in the setup window (0 = closed)
void net_setup_end(void);                   // end the window now (no Wi-Fi stored: remember "without Wi-Fi")
void net_open_setup_and_restart(void);
// "App" switch (since 1.7.0, display hub page): off = no Wi-Fi at all (no web app, no Home Assistant), the board
// works with feeder and display only. Factory default off; a board with stored Wi-Fi keeps it on.
bool net_app_on(void);
void net_app_set_and_restart(bool on);     // on without stored Wi-Fi: restarts into the setup window      // keep stored Wi-Fi, restart into a setup window
net_state_t net_state(void);
const char *net_ip(void);                   // "" if none
const char *net_ssid(void);                 // configured / connected network
const char *net_setup_ssid(void);
const char *net_setup_pass(void);           // per-device password of the setup network (random, kept in NVS)
bool net_setup_active(void);                // the setup window is open
uint8_t net_failed_attempts(void);          // failed connects to the home Wi-Fi in a row
bool net_time_valid(void);
bool net_time_synced(void);                 // the clock came from NTP (not just the build time)
uint32_t net_setup_ip(void);                // IPv4 of the setup network (lwIP byte order), 0 when closed
int net_scan_results(char (*out)[33], int max);   // Wi-Fi names seen at the start of the setup window

// Store new station credentials (from the setup page) and restart into station mode
void net_save_and_restart(const char *ssid, const char *pass);
// Forget the stored Wi-Fi and restart into the setup window
void net_forget_and_restart(void);
