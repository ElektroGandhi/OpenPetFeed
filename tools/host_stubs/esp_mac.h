#pragma once
#include <stdint.h>
typedef enum { ESP_MAC_WIFI_STA } esp_mac_type_t;
static inline int esp_read_mac(uint8_t *m, esp_mac_type_t t) { (void)t; for (int i = 0; i < 6; i++) m[i] = (uint8_t)(0x10 + i); return 0; }
