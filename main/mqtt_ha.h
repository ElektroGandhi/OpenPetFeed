// MQTT for Home Assistant (auto discovery).
// Broker, user and password are entered on the board's own page http://opencatfeed.local/mqtt
// and stored in NVS "mqtt" - never in the code. Runs only in the home Wi-Fi (station mode).
//
// Topics (prefix opencatfeed/<id>):
//   .../status  online|offline (LWT, retained)      .../state  JSON (retained, on change)
//   .../meal    JSON per meal (cat closed the lid, >= 1 g eaten)
//   .../cmd/tare (PRESS), .../cmd/target_l, .../cmd/target_r (grams 0..MQTT_HA_TARGET_MAX)
//   .../tierN/state  JSON per animal (retained)  .../tierN/klo/set  one litter box visit from Home Assistant (since
//   1.7.0, JSON {t?, weight_g? | weight_kg?, secs?, kind?}; not retained, at most 512 bytes; limits in mqtt_ha.c)
#pragma once

#include <stdbool.h>
#include <stddef.h>

#define MQTT_HA_TARGET_MAX 500   // largest target weight in grams (same limit as the web API and the display)

typedef struct {
    char uri[96];    // e.g. mqtt://homeassistant.local:1883 (empty = MQTT off)
    char user[48];
    char pass[64];
} mqtt_cfg_t;

void mqtt_ha_load(mqtt_cfg_t *out);
bool mqtt_ha_save(const mqtt_cfg_t *in);   // the running client restarts with the new settings
void mqtt_ha_start(void);                  // call once the station got an IP (idempotent, any task)
bool mqtt_ha_connected(void);
