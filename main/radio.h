// IEEE 802.15.4 radio wrapper: RX queue + TX of the MAC frame formats used by
// Microchip MiWi on the MRF24J40 (as in mretallack/catfeeder).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define RADIO_MAX_PSDU 127

typedef struct {
    int64_t t_us;
    uint8_t channel;
    int8_t rssi;
    uint8_t lqi;
    uint8_t len;                  // MAC header + payload, FCS stripped
    uint8_t data[RADIO_MAX_PSDU];
} radio_frame_t;

typedef struct {
    uint8_t frame_type;           // 0 beacon, 1 data, 2 ack, 3 MAC command
    uint8_t seq;
    bool ack_req;
    bool pan_compress;
    uint8_t dst_mode, src_mode;   // 0 none, 2 short, 3 extended
    uint16_t dst_pan, src_pan;
    uint8_t dst[8], src[8];       // on-air (little-endian) order
    uint8_t hdr_len;
    bool ok;
} mac_hdr_t;

// promiscuous=true: passive sniffer (no ACKs, no address filter)
// promiscuous=false: PAN coordinator with short address 0x0000 and the given extended address
void radio_start(uint8_t channel, uint16_t pan, const uint8_t ext_addr[8], bool promiscuous);
void radio_set_channel(uint8_t channel);
uint8_t radio_get_channel(void);
uint16_t radio_get_pan(void);
const uint8_t *radio_get_ext_addr(void);

bool radio_next(radio_frame_t *out, uint32_t timeout_ms);
uint32_t radio_dropped(void);
void radio_stats(uint32_t *rx, uint32_t *tx, uint32_t *tx_fail);
mac_hdr_t mac_parse(const uint8_t *d, uint8_t len);

// Transmit (blocking until done or failed). Every TX is printed as "T <ms> <hex>".
bool radio_tx_data(const uint8_t dst_ext[8], const uint8_t *payload, uint8_t len);   // FCF 41 CC
bool radio_tx_cmd(const uint8_t dst_ext[8], const uint8_t *payload, uint8_t len);    // FCF 63 CC
bool radio_tx_beacon(const uint8_t *payload, uint8_t len);                           // FCF 00 C0
