#include "radio.h"

#include <stdio.h>
#include <string.h>
#include "esp_attr.h"
#include "esp_ieee802154.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"

static const char *TAG = "radio";

static QueueHandle_t s_rxq;
static SemaphoreHandle_t s_tx_done;
static SemaphoreHandle_t s_tx_lock;
static volatile bool s_tx_ok;
static volatile uint32_t s_dropped;
static volatile uint32_t s_rx_count, s_tx_count, s_tx_fail;
static uint8_t s_channel;
static uint16_t s_pan;
static uint8_t s_ext[8];
static uint8_t s_mac_seq;
static uint8_t s_txbuf[RADIO_MAX_PSDU + 1];

// ---------------------------------------------------------------- ISR callbacks (weak overrides)
void IRAM_ATTR esp_ieee802154_receive_done(uint8_t *frame, esp_ieee802154_frame_info_t *info)
{
    static radio_frame_t f;
    uint8_t phr = frame[0];
    if (phr >= 2 && phr <= RADIO_MAX_PSDU && s_rxq) {
        s_rx_count++;
        f.t_us = esp_timer_get_time();
        f.channel = info->channel;
        f.rssi = info->rssi;
        f.lqi = info->lqi;
        f.len = phr - 2;
        memcpy(f.data, &frame[1], f.len);
        BaseType_t woken = pdFALSE;
        if (xQueueSendFromISR(s_rxq, &f, &woken) != pdTRUE) s_dropped++;
        portYIELD_FROM_ISR(woken);
    }
    esp_ieee802154_receive_handle_done(frame);
}

void IRAM_ATTR esp_ieee802154_transmit_done(const uint8_t *frame, const uint8_t *ack, esp_ieee802154_frame_info_t *ack_info)
{
    if (ack) esp_ieee802154_receive_handle_done(ack);
    s_tx_ok = true;
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(s_tx_done, &woken);
    portYIELD_FROM_ISR(woken);
}

void IRAM_ATTR esp_ieee802154_transmit_failed(const uint8_t *frame, esp_ieee802154_tx_error_t error)
{
    s_tx_ok = false;
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(s_tx_done, &woken);
    portYIELD_FROM_ISR(woken);
}

// ---------------------------------------------------------------- setup
void radio_start(uint8_t channel, uint16_t pan, const uint8_t ext_addr[8], bool promiscuous)
{
    // 144 bytes per frame: the hub filters on its address and sees only feeder traffic, 16 are plenty (4.6 KB less
    // than 48, since 1.13.6; "W dropped" on the console and radio_dropped in /api/storage tell if not)
    s_rxq = xQueueCreate(promiscuous ? 48 : 16, sizeof(radio_frame_t));
    s_tx_done = xSemaphoreCreateBinary();
    s_tx_lock = xSemaphoreCreateMutex();
    configASSERT(s_rxq && s_tx_done && s_tx_lock);
    s_pan = pan;
    memcpy(s_ext, ext_addr, 8);
    s_mac_seq = (uint8_t)esp_timer_get_time();

    ESP_ERROR_CHECK(esp_ieee802154_enable());
    ESP_ERROR_CHECK(esp_ieee802154_set_promiscuous(promiscuous));
    ESP_ERROR_CHECK(esp_ieee802154_set_panid(pan));
    ESP_ERROR_CHECK(esp_ieee802154_set_short_address(0x0000));
    ESP_ERROR_CHECK(esp_ieee802154_set_extended_address(s_ext));
    ESP_ERROR_CHECK(esp_ieee802154_set_coordinator(!promiscuous));
    // Ack to a MAC Data Request always carries "frame pending"; MiWi end devices then stay awake
    ESP_ERROR_CHECK(esp_ieee802154_set_pending_mode(ESP_IEEE802154_AUTO_PENDING_DISABLE));
    ESP_ERROR_CHECK(esp_ieee802154_set_txpower(10));
    ESP_ERROR_CHECK(esp_ieee802154_set_rx_when_idle(true));
    radio_set_channel(channel);
}

void radio_set_channel(uint8_t channel)
{
    if (channel < 11 || channel > 26) return;
    s_channel = channel;
    ESP_ERROR_CHECK(esp_ieee802154_set_channel(channel));
    ESP_ERROR_CHECK(esp_ieee802154_receive());
    ESP_LOGI(TAG, "channel %u", channel);
}

uint8_t radio_get_channel(void) { return s_channel; }
uint16_t radio_get_pan(void) { return s_pan; }
const uint8_t *radio_get_ext_addr(void) { return s_ext; }

bool radio_next(radio_frame_t *out, uint32_t timeout_ms)
{
    return xQueueReceive(s_rxq, out, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}

uint32_t radio_dropped(void) { return s_dropped; }

void radio_stats(uint32_t *rx, uint32_t *tx, uint32_t *tx_fail)
{
    *rx = s_rx_count;
    *tx = s_tx_count;
    *tx_fail = s_tx_fail;
}

// ---------------------------------------------------------------- MAC header parse
static uint8_t addr_len(uint8_t mode) { return mode == 2 ? 2 : mode == 3 ? 8 : 0; }

mac_hdr_t mac_parse(const uint8_t *d, uint8_t len)
{
    mac_hdr_t h = {0};
    if (len < 3) return h;
    uint16_t fcf = d[0] | (d[1] << 8);
    h.frame_type = fcf & 0x7;
    h.ack_req = (fcf >> 5) & 1;
    h.pan_compress = (fcf >> 6) & 1;
    h.dst_mode = (fcf >> 10) & 3;
    h.src_mode = (fcf >> 14) & 3;
    h.seq = d[2];
    uint8_t p = 3;
    if (h.dst_mode) {
        if (p + 2 + addr_len(h.dst_mode) > len) return h;
        h.dst_pan = d[p] | (d[p + 1] << 8);
        p += 2;
        memcpy(h.dst, &d[p], addr_len(h.dst_mode));
        p += addr_len(h.dst_mode);
    }
    if (h.src_mode) {
        if (!(h.pan_compress && h.dst_mode)) {
            if (p + 2 > len) return h;
            h.src_pan = d[p] | (d[p + 1] << 8);
            p += 2;
        } else {
            h.src_pan = h.dst_pan;
        }
        if (p + addr_len(h.src_mode) > len) return h;
        memcpy(h.src, &d[p], addr_len(h.src_mode));
        p += addr_len(h.src_mode);
    }
    h.hdr_len = p;
    h.ok = true;
    return h;
}

// ---------------------------------------------------------------- TX
static bool transmit(uint8_t mhr_len, const uint8_t *payload, uint8_t len)
{
    // s_txbuf[1..mhr_len] already holds the MAC header
    if (mhr_len + len + 2 > RADIO_MAX_PSDU) return false;
    memcpy(&s_txbuf[1 + mhr_len], payload, len);
    s_txbuf[0] = mhr_len + len + 2;   // PHR incl. FCS (filled in by hardware)

    printf("T %lld ", esp_timer_get_time() / 1000);
    for (int i = 0; i < mhr_len + len; i++) printf("%02x", s_txbuf[1 + i]);
    printf("\n");

    for (int attempt = 0; attempt < 4; attempt++) {
        xSemaphoreTake(s_tx_done, 0);   // clear stale give
        if (esp_ieee802154_transmit(s_txbuf, true) != ESP_OK) {
            vTaskDelay(1);
            continue;
        }
        if (xSemaphoreTake(s_tx_done, pdMS_TO_TICKS(50)) == pdTRUE && s_tx_ok) {
            s_tx_count++;
            return true;
        }
        vTaskDelay(pdMS_TO_TICKS(2 + attempt * 3));   // crude CSMA backoff
    }
    s_tx_fail++;
    printf("W tx failed\n");
    return false;
}

static uint8_t put_long_long(uint8_t fcf0, const uint8_t dst[8])
{
    uint8_t *h = &s_txbuf[1];
    uint8_t p = 0;
    h[p++] = fcf0;
    h[p++] = 0xCC;                // dst long, src long, frame version 0
    h[p++] = s_mac_seq++;
    h[p++] = s_pan & 0xFF;
    h[p++] = s_pan >> 8;
    memcpy(&h[p], dst, 8); p += 8;
    memcpy(&h[p], s_ext, 8); p += 8;   // PAN id compressed (intra-PAN)
    return p;
}

bool radio_tx_data(const uint8_t dst_ext[8], const uint8_t *payload, uint8_t len)
{
    xSemaphoreTake(s_tx_lock, portMAX_DELAY);
    bool ok = transmit(put_long_long(0x41, dst_ext), payload, len);   // data, intra-PAN, no ack request
    xSemaphoreGive(s_tx_lock);
    return ok;
}

bool radio_tx_cmd(const uint8_t dst_ext[8], const uint8_t *payload, uint8_t len)
{
    xSemaphoreTake(s_tx_lock, portMAX_DELAY);
    bool ok = transmit(put_long_long(0x63, dst_ext), payload, len);   // command, ack request, intra-PAN
    xSemaphoreGive(s_tx_lock);
    return ok;
}

bool radio_tx_beacon(const uint8_t *payload, uint8_t len)
{
    xSemaphoreTake(s_tx_lock, portMAX_DELAY);
    uint8_t *h = &s_txbuf[1];
    uint8_t p = 0;
    h[p++] = 0x00;                // beacon
    h[p++] = 0xC0;                // src long, no dst
    h[p++] = s_mac_seq++;
    h[p++] = s_pan & 0xFF;
    h[p++] = s_pan >> 8;
    memcpy(&h[p], s_ext, 8); p += 8;
    bool ok = transmit(p, payload, len);
    xSemaphoreGive(s_tx_lock);
    return ok;
}
