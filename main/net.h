// Wi-Fi (station, setup network as access point - also as fallback), mDNS name "opencatfeed", SNTP time.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    NET_OFF,
    NET_SETUP,          // own access point "OpenCatFeed-Setup" is open for entering Wi-Fi data
    NET_CONNECTING,
    NET_CONNECTED,
} net_state_t;

void net_start(void);                       // after NVS init
net_state_t net_state(void);
const char *net_ip(void);                   // "" if none
const char *net_ssid(void);                 // configured / connected network
const char *net_setup_ssid(void);
const char *net_setup_pass(void);           // per-device password of the setup network (random, kept in NVS)
bool net_setup_active(void);                // the setup network is open (no Wi-Fi yet, or home Wi-Fi unreachable)
bool net_time_valid(void);
uint32_t net_setup_ip(void);                // IPv4 of the setup network (lwIP byte order), 0 when closed
int net_scan_results(char (*out)[33], int max);   // Wi-Fi names seen by the last scan, strongest first

// Store new station credentials (from the setup page) and restart into station mode
void net_save_and_restart(const char *ssid, const char *pass);
// Forget the stored Wi-Fi and restart into setup mode
void net_forget_and_restart(void);
