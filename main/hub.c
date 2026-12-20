// Hub state machine, reconstructed from:
//  - mretallack/catfeeder CatFeeder.c (beacon/data/ack handling) and its MiWi.c (association, beacon)
//  - plambrechtsen/pethublocal WemosPetHub main.cpp (same exchanges, own frame building)
//  - catfeeder docs/Protocol.md captures of a real hub (hub->feeder DATA right after a beacon)
#include "hub.h"
#include "catstats.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include "surepet_proto.h"
#include "catlog.h"

static const char *TAG = "hub";

#define OUTBOX 8
#define BODY_MAX 40

typedef struct {
    hub_dev_info_t info;
    uint8_t out[OUTBOX][BODY_MAX];
    uint8_t out_len[OUTBOX];
    int out_head, out_count;
    bool awaiting_ack;            // we sent DATA, waiting for radio 02
    uint8_t awaiting_seq;
    int64_t awaiting_since;
    bool beacon_had_data;
    uint8_t beacon_ack_seq;
    bool assoc_pending;           // association response to repeat on MAC data request
    int key;                      // key index of the current feeder session (see surepet_proto.c)
    bool have_feed_ctr;           // feeder repeats a feed message when our ack got lost:
    uint16_t last_feed_ctr;       // same message counter = same event, store it only once
    // since 1.10.4: bowl readings after the last closing event (raw). A cat visit cannot start with more food than
    // was left after the previous event - only a refill by hand ("Hand zu") adds food. The feeder measures the
    // "from" weight while the cat already leans on the bowl: 09.12.2026 up to +3.7 g a visit and 2.2-2.5 g on an
    // empty bowl, counted as eaten (91 g instead of about 78 g).
    catstats_cont_t cont;
    int64_t info_req_us;          // last time we asked for DeviceInfo (hardware/firmware)
} hubdev_t;

static hubdev_t s_dev[HUB_MAX_DEVS];
static SemaphoreHandle_t s_lock;
static hub_event_cb_t s_cb;
static uint8_t s_seq;             // SurePet radio sequence (byte 1) for our frames
static uint16_t s_counter;        // message counter for our commands
static int64_t s_pair_until_us;
static volatile int64_t s_learn_until_us;   // "Chip anlernen" window (0 = off)
static hub_learn_cb_t s_learn_cb;
static uint8_t s_learned[7];
static bool s_have_learned;

#define FEEDLOG 24
#define FILL_MIN_G 2.0f      // rise between lid open and close that counts as a refill
static hub_feed_t s_feeds[FEEDLOG];
static int s_feed_head, s_feed_count;
static volatile uint32_t s_tare_acks;

// MiWi capability byte (catfeeder MiWi.c): Sleep=1, Role=PAN coordinator(2), ConnMode=all(0), CoordCap=1
#define MIWI_CAPACITY 0x45

#define LOG_LINES 16
#define LOG_LEN 96
static char s_log[LOG_LINES][LOG_LEN];
static uint32_t s_log_n;

static void event(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void event(const char *fmt, ...)
{
    char line[96];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    printf("E %s\n", line);
    if (s_cb) s_cb(line);
    // small ring for /api/log (diagnosis over Wi-Fi)
    snprintf(s_log[s_log_n % LOG_LINES], LOG_LEN, "%lld %.80s", (long long)(esp_timer_get_time() / 1000000), line);
    s_log_n++;
}

int hub_log_get(int i, char *out, size_t len)   // i = 0 oldest of the kept lines; returns count kept
{
    const int kept = s_log_n < LOG_LINES ? (int)s_log_n : LOG_LINES;
    if (out && i >= 0 && i < kept) snprintf(out, len, "%s", s_log[(s_log_n - kept + i) % LOG_LINES]);
    return kept;
}

static const char *short_id(const uint8_t ext[8])
{
    static char buf[8];
    snprintf(buf, sizeof buf, "%02x%02x", ext[1], ext[0]);   // last two bytes of the MAC
    return buf;
}

// ---------------------------------------------------------------- persistence
// Only pairing data and settings are stored, in a fixed layout, so that growing
// hub_dev_info_t never invalidates an existing pairing.
typedef struct {
    uint8_t used;
    uint8_t ext[8];
    uint16_t short_addr;
    float target_l, target_r;
} dev_persist_t;

// Layout of hub_dev_info_t as stored by the first hub firmware (key "devs"), for migration
typedef struct {
    bool used;
    uint8_t ext[8];
    uint16_t short_addr;
    bool online;
    int64_t last_seen_us;
    float battery_v, left_g, right_g;
    uint8_t bowls;
    bool lid_open;
    float target_l, target_r;
    int64_t last_event_us;
} dev_info_v1_t;

static void save(void)
{
    nvs_handle_t h;
    if (nvs_open("hub", NVS_READWRITE, &h) != ESP_OK) return;
    dev_persist_t p[HUB_MAX_DEVS] = {0};
    for (int i = 0; i < HUB_MAX_DEVS; i++) {
        p[i].used = s_dev[i].info.used;
        memcpy(p[i].ext, s_dev[i].info.ext, 8);
        p[i].short_addr = s_dev[i].info.short_addr;
        p[i].target_l = s_dev[i].info.target_l;
        p[i].target_r = s_dev[i].info.target_r;
    }
    nvs_set_blob(h, "devs2", p, sizeof p);
    nvs_set_u16(h, "counter", s_counter);
    nvs_commit(h);
    nvs_close(h);
}

static void save_zero(void)
{
    nvs_handle_t h;
    if (nvs_open("hub", NVS_READWRITE, &h) != ESP_OK) return;
    float z[HUB_MAX_DEVS][2];
    for (int i = 0; i < HUB_MAX_DEVS; i++) {
        z[i][0] = s_dev[i].info.zero_l;
        z[i][1] = s_dev[i].info.zero_r;
    }
    nvs_set_blob(h, "zero", z, sizeof z);
    nvs_commit(h);
    nvs_close(h);
}

// Last known state per device, so the display shows real values right after a hub restart
typedef struct {
    uint8_t valid, key, bowls, lid_open;
    float left_g, right_g, battery_v;
} dev_last_t;

static void save_last(void)
{
    nvs_handle_t h;
    if (nvs_open("hub", NVS_READWRITE, &h) != ESP_OK) return;
    dev_last_t l[HUB_MAX_DEVS] = {0};
    for (int i = 0; i < HUB_MAX_DEVS; i++) {
        const hubdev_t *d = &s_dev[i];
        l[i].valid = d->info.decoded;
        l[i].key = (uint8_t)d->key;
        l[i].bowls = d->info.bowls;
        l[i].lid_open = d->info.lid_open;
        l[i].left_g = d->info.left_g;
        l[i].right_g = d->info.right_g;
        l[i].battery_v = d->info.battery_v;
    }
    nvs_set_blob(h, "last", l, sizeof l);
    nvs_commit(h);
    nvs_close(h);
}

static void load(void)
{
    nvs_handle_t h;
    if (nvs_open("hub", NVS_READWRITE, &h) != ESP_OK) return;
    dev_persist_t p[HUB_MAX_DEVS];
    size_t sz = sizeof p;
    bool ok = nvs_get_blob(h, "devs2", p, &sz) == ESP_OK && sz == sizeof p;
    if (!ok) {
        dev_info_v1_t v1[HUB_MAX_DEVS];
        sz = sizeof v1;
        if (nvs_get_blob(h, "devs", v1, &sz) == ESP_OK && sz == sizeof v1) {
            for (int i = 0; i < HUB_MAX_DEVS; i++) {
                p[i].used = v1[i].used;
                memcpy(p[i].ext, v1[i].ext, 8);
                p[i].short_addr = v1[i].short_addr;
                p[i].target_l = v1[i].target_l;
                p[i].target_r = v1[i].target_r;
            }
            ok = true;
            ESP_LOGI(TAG, "migrated pairing from old layout");
        }
    }
    if (ok) {
        for (int i = 0; i < HUB_MAX_DEVS; i++) {
            memset(&s_dev[i].info, 0, sizeof s_dev[i].info);
            s_dev[i].info.used = p[i].used;
            memcpy(s_dev[i].info.ext, p[i].ext, 8);
            s_dev[i].info.short_addr = p[i].short_addr;
            s_dev[i].info.target_l = p[i].target_l;
            s_dev[i].info.target_r = p[i].target_r;
        }
    }
    nvs_get_u16(h, "counter", &s_counter);
    dev_last_t last[HUB_MAX_DEVS];
    size_t ls = sizeof last;
    if (nvs_get_blob(h, "last", last, &ls) == ESP_OK && ls == sizeof last) {
        for (int i = 0; i < HUB_MAX_DEVS; i++) {
            if (!s_dev[i].info.used || !last[i].valid) continue;
            s_dev[i].key = last[i].key;
            s_dev[i].info.decoded = true;
            s_dev[i].info.bowls = last[i].bowls;
            s_dev[i].info.lid_open = last[i].lid_open;
            s_dev[i].info.left_g = last[i].left_g;
            s_dev[i].info.right_g = last[i].right_g;
            s_dev[i].info.battery_v = last[i].battery_v;
        }
    }
    float z[HUB_MAX_DEVS][2];
    size_t zs = sizeof z;
    if (nvs_get_blob(h, "zero", z, &zs) == ESP_OK && zs == sizeof z) {
        for (int i = 0; i < HUB_MAX_DEVS; i++) {
            s_dev[i].info.zero_l = z[i][0];
            s_dev[i].info.zero_r = z[i][1];
        }
    }
    uint16_t hf[HUB_MAX_DEVS][2];
    size_t hs = sizeof hf;
    if (nvs_get_blob(h, "hwfw", hf, &hs) == ESP_OK && hs == sizeof hf) {
        for (int i = 0; i < HUB_MAX_DEVS; i++) {
            s_dev[i].info.hw = hf[i][0];
            s_dev[i].info.fw = hf[i][1];
        }
    }
    nvs_close(h);
}

// Hardware/firmware come only in DeviceInfo, which the feeder sends after its own start
static void save_hwfw(void)
{
    nvs_handle_t h;
    if (nvs_open("hub", NVS_READWRITE, &h) != ESP_OK) return;
    uint16_t hf[HUB_MAX_DEVS][2];
    for (int i = 0; i < HUB_MAX_DEVS; i++) {
        hf[i][0] = s_dev[i].info.hw;
        hf[i][1] = s_dev[i].info.fw;
    }
    nvs_set_blob(h, "hwfw", hf, sizeof hf);
    nvs_commit(h);
    nvs_close(h);
}

static hubdev_t *find(const uint8_t ext[8])
{
    for (int i = 0; i < HUB_MAX_DEVS; i++)
        if (s_dev[i].info.used && memcmp(s_dev[i].info.ext, ext, 8) == 0) return &s_dev[i];
    return NULL;
}

static hubdev_t *pick(int idx)
{
    if (idx >= 0) return idx < HUB_MAX_DEVS && s_dev[idx].info.used ? &s_dev[idx] : NULL;
    for (int i = 0; i < HUB_MAX_DEVS; i++)
        if (s_dev[i].info.used) return &s_dev[i];
    return NULL;
}

// ---------------------------------------------------------------- outbox
static bool enqueue(hubdev_t *d, const uint8_t *body, size_t len)
{
    if (len > BODY_MAX || d->out_count >= OUTBOX) return false;
    int slot = (d->out_head + d->out_count) % OUTBOX;
    memcpy(d->out[slot], body, len);
    d->out_len[slot] = len;
    d->out_count++;
    return true;
}

static void queue_cmd(hubdev_t *d, uint8_t type, const uint8_t *data, size_t dlen)
{
    uint8_t body[BODY_MAX];
    size_t n = sp_body(body, type, s_counter++, data, dlen);
    enqueue(d, body, n);
}

static void queue_ack(hubdev_t *d, uint8_t acked_type, uint16_t counter)
{
    uint8_t data[3] = {acked_type, 0, 0};
    uint8_t body[BODY_MAX];
    size_t n = sp_body(body, SP_M_ACK, counter, data, sizeof data);   // ACK carries the device's counter
    enqueue(d, body, n);
}

// ---------------------------------------------------------------- radio helpers
static void send_short(hubdev_t *d, uint8_t type, uint8_t b2, uint8_t b3, int len)
{
    uint8_t p[4] = {type, s_seq++, b2, b3};
    radio_tx_data(d->info.ext, p, len);
}

static void send_next_data(hubdev_t *d)
{
    uint8_t raw[SP_KEY_LEN];
    size_t n = sp_build_data(raw, s_seq, SP_DIR_FROM_HUB, d->out[d->out_head], d->out_len[d->out_head], d->key);
    if (!n) {   // too long for the known key: drop it
        d->out_head = (d->out_head + 1) % OUTBOX;
        d->out_count--;
        return;
    }
    d->awaiting_seq = s_seq++;
    d->awaiting_ack = true;
    d->awaiting_since = esp_timer_get_time();
    radio_tx_data(d->info.ext, raw, n);
}

static void finish_exchange(hubdev_t *d)
{
    // catfeeder: 09 = "send me your data", 0a = "nothing more"
    uint8_t p[3] = {d->beacon_had_data ? SP_R_MORE : SP_R_END, s_seq++, d->beacon_ack_seq++};
    radio_tx_data(d->info.ext, p, sizeof p);
}

static void send_beacon(void)
{
    // MiWi SendBeacon(): superframe FF, capacity, GTS 00, pending 00, protocol 7E, version 02, 00
    const uint8_t pl[] = {0xFF, MIWI_CAPACITY, 0x00, 0x00, 0x7E, 0x02, 0x00};
    radio_tx_beacon(pl, sizeof pl);
}

static void send_assoc_response(hubdev_t *d)
{
    const uint8_t pl[4] = {0x02, d->info.short_addr & 0xFF, d->info.short_addr >> 8, 0x00};
    radio_tx_cmd(d->info.ext, pl, sizeof pl);
}

// After a restart the continuity reference (catstats_continuity) comes from the newest logged closing event of this
// feeder. Only the radio task logs events, so reading the log here does not race with an append.
static void cont_seed(hubdev_t *d)
{
    static catlog_entry_t e[8];   // RAM is tight: not on the stack
    const uint8_t dev = (uint8_t)(d - s_dev);
    for (uint32_t skip = 0; skip < 64;) {
        const int n = catlog_read(e, 8, skip);
        if (n <= 0) return;
        for (int i = 0; i < n; i++) {
            if (e[i].dev != dev || !(e[i].action == 1 || e[i].action == 2 || e[i].action == 5)) continue;
            d->cont.have = true;
            d->cont.l = e[i].l_to;
            d->cont.r = e[i].r_to;
            return;
        }
        skip += (uint32_t)n;
    }
}

// ---------------------------------------------------------------- message handling
static void handle_messages(hubdev_t *d, const uint8_t *plain, size_t len)
{
    sp_msg_t m[SP_MAX_MSGS];
    int n = sp_parse(plain, len, d->key, m, SP_MAX_MSGS);
    const char *id = short_id(d->info.ext);
    for (int i = 0; i < n; i++) {
        const uint8_t *v = m[i].data;
        switch (m[i].type) {
        case SP_M_FEED:
            if (d->have_feed_ctr && m[i].counter == d->last_feed_ctr) {
                event("%s Wiederholung %u ignoriert", id, m[i].counter);   // still acked below
                break;
            }
            d->have_feed_ctr = true;
            d->last_feed_ctr = m[i].counter;
            if (m[i].known >= 27) {
                static const char *act[] = {"Tier auf", "Tier zu", "Eindringling", "?", "Hand auf", "Hand zu", "Tara"};
                uint8_t a = v[7];
                float l0 = sp_i32(&v[11]) / 100.0f, l1 = sp_i32(&v[15]) / 100.0f;
                float r0 = sp_i32(&v[19]) / 100.0f, r1 = sp_i32(&v[23]) / 100.0f;
                bool closing = (a == 1 || a == 2 || a == 5);
                d->info.bowls = v[10];
                d->info.left_g = closing ? l1 : l0;
                d->info.right_g = closing ? r1 : r0;
                d->info.lid_open = (a == 0 || a == 4);
                d->info.lid_animal = (a == 0);
                d->info.last_event_us = esp_timer_get_time();
                if (a == 6) catstats_continuity(&d->cont, a, NULL, 0, NULL, 0);   // the feeder zeroed its scale
                if (closing) {
                    hub_feed_t *fe = &s_feeds[s_feed_head];
                    fe->t_us = d->info.last_event_us;
                    fe->dev = (uint8_t)(d - s_dev);
                    time_t now = time(NULL);
                    fe->unix_t = now > 1735689600 ? (int64_t)now : 0;
                    if (!d->cont.have) cont_seed(d);   // after a restart: the newest logged event of this feeder
                    catstats_continuity(&d->cont, a, &l0, l1, &r0, r1);   // a visit starts with at most what was left
                    uint8_t refill = 0;   // food added by hand while the cat held the lid open (since 1.10.4)
                    if ((a == 1 || a == 2) && d->info.bowls != 1) {
                        const uint8_t ml = catstats_refill(&l0, l1, d->info.target_l > 0 ? d->info.target_l + d->info.zero_l : 0);
                        const uint8_t mr = catstats_refill(&r0, r1, d->info.target_r > 0 ? d->info.target_r + d->info.zero_r : 0);
                        refill = (uint8_t)((ml ? 1 : 0) | (mr ? 2 : 0) | (ml == 2 ? 4 : 0) | (mr == 2 ? 8 : 0));
                        if (refill) event("%s nachgelegt bei offener Klappe (%s)", id, refill & 12 ? "geschaetzt" : "Menge unbekannt");
                    }
                    fe->l_from = l0; fe->l_to = l1; fe->r_from = r0; fe->r_to = r1;
                    fe->action = a;
                    fe->secs = v[8] | (v[9] << 8);
                    fe->eaten_l = l0 - l1;
                    fe->eaten_r = r0 - r1;
                    s_feed_head = (s_feed_head + 1) % FEEDLOG;
                    if (s_feed_count < FEEDLOG) s_feed_count++;
                    // persistent history (survives restarts)
                    const bool big = d->info.bowls == 1;   // one big bowl on both load cells
                    catlog_entry_t ce = {.unix_t = fe->unix_t, .action = a, .secs = fe->secs, .big_bowl = big,
                                               .l_from = l0, .l_to = l1, .r_from = r0, .r_to = r1, .refill = refill};
                    memcpy(ce.chip, v, sizeof ce.chip);   // the cat's microchip (first 7 data bytes)
                    ce.dev = (uint8_t)(d - s_dev);
                    catlog_append(&ce);
                    // a clear rise while a person had the lid open = the bowl was refilled.
                    // Only "Hand zu": during a cat visit the reading can rise by a few grams
                    // (chin on the bowl, noise), which made a near-empty bowl look full.
                    if (a != 5) {
                    } else if (big) {
                        if ((l1 + r1) - (l0 + r0) > FILL_MIN_G) d->info.fill_l = l1 + r1;   // raw sum of both cells
                    } else {
                        if (l1 - l0 > FILL_MIN_G) d->info.fill_l = l1;
                        if (r1 - r0 > FILL_MIN_G) d->info.fill_r = r1;
                    }
                }
                if (closing)
                    event("%s %s %us L%.1f>%.1f R%.1f>%.1f", id, a < 7 ? act[a] : "?",
                          v[8] | (v[9] << 8), l0, l1, r0, r1);
                else
                    event("%s %s L%.1f R%.1f", id, a < 7 ? act[a] : "?", l0, r0);
                event("%s Chip %02x%02x%02x%02x%02x%02x%02x", id, v[0], v[1], v[2], v[3], v[4], v[5], v[6]);
                // "Chip anlernen": an animal at the feeder (lid opened, meal, or a chip the feeder refused)
                if (s_learn_until_us && esp_timer_get_time() < s_learn_until_us && (a == 0 || a == 1 || a == 2) &&
                    (v[0] | v[1] | v[2] | v[3] | v[4] | v[5] | v[6])) {
                    s_learn_until_us = 0;
                    memcpy(s_learned, v, sizeof s_learned);
                    s_have_learned = true;
                    if (s_learn_cb) s_learn_cb(s_learned);
                    event("%s Chip angelernt", id);
                }
            }
            break;
        case SP_M_INFO:
            if (m[i].known >= 8) {
                d->info.hw = (uint16_t)sp_i32(&v[0]);
                const uint16_t fw = (uint16_t)sp_i32(&v[4]);
                const bool changed = fw != d->info.fw;
                d->info.fw = fw;
                if (changed) save_hwfw();
                event("%s Hardware %u Firmware %u", id, d->info.hw, d->info.fw);
            }
            break;
        case SP_M_BATTERY:
            if (m[i].known >= 4) {
                d->info.battery_v = sp_i32(v) / 1000.0f;
                event("%s Akku %.2f V", id, d->info.battery_v);
            }
            break;
        case SP_M_ACK:
            if (m[i].known >= 1 && v[0] == SP_M_ZERO) {
                // The feeder confirms the tara but keeps reporting the same raw values, so the
                // hub applies it: the last reported (empty) readings become the zero point.
                d->info.zero_l = d->info.left_g;
                d->info.zero_r = d->info.right_g;
                save_zero();
                catlog_set_zero((int)(d - s_dev), d->info.zero_l, d->info.zero_r);   // statistics use the new tara
                s_tare_acks++;
            }
            event("%s bestaetigt Befehl %02x", id, m[i].known ? v[0] : 0xff);
            break;
        case SP_M_CONFIG:
            if (m[i].known >= 5) {
                int32_t val = sp_i32(&v[1]);
                if (v[0] == 0x0a) d->info.target_l = val / 100.0f;
                if (v[0] == 0x0b) d->info.target_r = val / 100.0f;
                if (v[0] == 0x0c) d->info.bowls = (uint8_t)val;
                if (v[0] == 0x0d) d->info.close_delay_ms = (uint16_t)val;
                if (v[0] == 0x0a || v[0] == 0x0b || v[0] == 0x17 || v[0] == 0x18)
                    event("%s Config %02x = %.2f g", id, v[0], val / 100.0f);
                else
                    event("%s Config %02x = %ld", id, v[0], (long)val);
            }
            break;
        default:
        {
            char hex[64] = "";
            const int k = m[i].known < 24 ? m[i].known : 24;   // only the decrypted part
            for (int b = 0; b < k; b++) snprintf(hex + 2 * b, 3, "%02x", v[b]);
            event("%s Nachricht %02x (%u B) %s", id, m[i].type, m[i].data_len, hex);
        }
            break;
        }
        if (m[i].type != SP_M_ACK) queue_ack(d, m[i].type, m[i].counter);
    }
}

// ---------------------------------------------------------------- public
void hub_init(hub_event_cb_t cb)
{
    s_cb = cb;
    s_lock = xSemaphoreCreateMutex();
    s_seq = (uint8_t)(esp_timer_get_time() >> 4);
    load();
    for (int i = 0; i < HUB_MAX_DEVS; i++) s_dev[i].info.close_delay_ms = 0xffff;   // unknown until reported
    for (int i = 0; i < HUB_MAX_DEVS; i++) catlog_set_zero(i, s_dev[i].info.zero_l, s_dev[i].info.zero_r);   // statistics are net weights

    // refill the on-screen history from the persistent log (oldest first into the ring); one buffer for both passes
    catlog_entry_t *const hist = malloc((FEEDLOG > 64 ? FEEDLOG : 64) * sizeof *hist), *const scan = hist;   // was 4.9 KB static
    int nh = hist ? catlog_read(hist, FEEDLOG, 0) : 0;
    int64_t now_us = esp_timer_get_time();
    time_t now = time(NULL);
    for (int k = nh - 1; k >= 0; k--) {
        hub_feed_t *fe = &s_feeds[s_feed_head];
        memset(fe, 0, sizeof *fe);
        fe->unix_t = hist[k].unix_t;
        fe->dev = hist[k].dev;
        fe->t_us = now_us - (int64_t)(now - (time_t)hist[k].unix_t) * 1000000;
        fe->action = hist[k].action;
        fe->secs = hist[k].secs;
        fe->l_from = hist[k].l_from; fe->l_to = hist[k].l_to;
        fe->r_from = hist[k].r_from; fe->r_to = hist[k].r_to;
        fe->eaten_l = hist[k].l_from - hist[k].l_to;
        fe->eaten_r = hist[k].r_from - hist[k].r_to;
        s_feed_head = (s_feed_head + 1) % FEEDLOG;
        if (s_feed_count < FEEDLOG) s_feed_count++;
    }
    // last refill per bowl and feeder from the persistent log (newest first)
    bool got_l[HUB_MAX_DEVS] = {0}, got_r[HUB_MAX_DEVS] = {0};
    for (int i = 0; i < HUB_MAX_DEVS; i++) if (!s_dev[i].info.used) got_l[i] = got_r[i] = true;
    for (uint32_t skip = 0; scan && skip < 2048;) {
        bool all = true;
        for (int i = 0; i < HUB_MAX_DEVS; i++) all = all && got_l[i] && got_r[i];
        if (all) break;
        int ns = catlog_read(scan, 64, skip);
        if (ns <= 0) break;
        for (int k = 0; k < ns; k++) {
            const catlog_entry_t *c = &scan[k];
            const int di = c->dev < HUB_MAX_DEVS ? c->dev : 0;
            hub_dev_info_t *inf = &s_dev[di].info;
            if (c->action != 5) continue;   // only refills by hand (see the live path)
            if (c->big_bowl) {   // big bowl: refill of the sum, stored as fill_l
                if (!got_l[di] && (c->l_to + c->r_to) - (c->l_from + c->r_from) > FILL_MIN_G) { inf->fill_l = c->l_to + c->r_to; got_l[di] = true; }
                got_r[di] = true;
                continue;
            }
            if (!got_l[di] && c->l_to - c->l_from > FILL_MIN_G) { inf->fill_l = c->l_to; got_l[di] = true; }
            if (!got_r[di] && c->r_to - c->r_from > FILL_MIN_G) { inf->fill_r = c->r_to; got_r[di] = true; }
        }
        skip += ns;
    }
    free(hist);
    bool any = false;
    for (int i = 0; i < HUB_MAX_DEVS; i++) {
        if (s_dev[i].info.used) {
            any = true;
            event("bekannt: %s", short_id(s_dev[i].info.ext));
        }
    }
    if (!any) hub_pairing_open(300);   // fresh hub: open pairing for 5 minutes
}

void hub_pairing_open(uint32_t seconds)
{
    s_pair_until_us = esp_timer_get_time() + (int64_t)seconds * 1000000;
    event("Koppeln offen %lus - Connect am Napf druecken", (unsigned long)seconds);
}

uint32_t hub_pairing_remaining(void)
{
    int64_t r = s_pair_until_us - esp_timer_get_time();
    return r > 0 ? (uint32_t)(r / 1000000) : 0;
}

static void handle_command(const radio_frame_t *f, const mac_hdr_t *h, const uint8_t *pl, uint8_t n)
{
    bool pairing = hub_pairing_remaining() > 0;
    switch (pl[0]) {
    case 0x07:   // beacon request (broadcast, no source address)
        if (pairing || pick(-1)) send_beacon();
        break;
    case 0x01: { // association request
        if (h->src_mode != 3) break;
        hubdev_t *d = find(h->src);
        if (!d) {
            if (!pairing) {
                event("Koppelanfrage %s ignoriert (Koppeln aus)", short_id(h->src));
                break;
            }
            for (int i = 0; i < HUB_MAX_DEVS && !d; i++) {
                if (!s_dev[i].info.used) {
                    d = &s_dev[i];
                    memset(d, 0, sizeof *d);
                    d->info.used = true;
                    memcpy(d->info.ext, h->src, 8);
                    // catfeeder MiWi: short = handle+1, bit 7 set for devices that sleep (cap bit0 = 0)
                    uint8_t cap = n > 1 ? pl[1] : 0;
                    d->info.short_addr = (uint16_t)(i + 1) | ((cap & 0x01) ? 0 : 0x80);
                    d->info.close_delay_ms = 0xffff;
                }
            }
            if (!d) {
                event("Geraeteliste voll");
                break;
            }
            save();
            event("Gekoppelt: %s (short %04x)", short_id(d->info.ext), d->info.short_addr);
        }
        d->assoc_pending = true;
        send_assoc_response(d);
        break;
    }
    case 0x04: { // MAC data request: device polls for pending data (e.g. association response)
        hubdev_t *d = h->src_mode == 3 ? find(h->src) : NULL;
        if (d && d->assoc_pending) send_assoc_response(d);
        break;
    }
    default:
        break;
    }
}

void hub_handle_frame(const radio_frame_t *f, const mac_hdr_t *h)
{
    if (!h->ok || h->hdr_len >= f->len) return;
    const uint8_t *pl = &f->data[h->hdr_len];
    uint8_t n = f->len - h->hdr_len;

    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (h->frame_type == 3) {
        handle_command(f, h, pl, n);
        xSemaphoreGive(s_lock);
        return;
    }
    if (h->frame_type != 1 || h->src_mode != 3) {
        xSemaphoreGive(s_lock);
        return;
    }
    hubdev_t *d = find(h->src);
    if (!d) {
        if (pl[0] == SP_R_BEACON || pl[0] == SP_R_DATA || pl[0] == SP_R_START)
            event("unbekanntes Geraet %s (Typ %02x)", short_id(h->src), pl[0]);
        xSemaphoreGive(s_lock);
        return;
    }
    bool was_online = d->info.online;
    d->info.online = true;
    d->info.last_seen_us = f->t_us;
    d->info.rssi = f->rssi;
    d->assoc_pending = false;
    if (!was_online) event("%s online", short_id(d->info.ext));

    switch (pl[0]) {
    case SP_R_START:         // device (re)started -> 14 seq <their seq> 00
        send_short(d, SP_R_START_ACK, n > 1 ? pl[1] : 0, 0x00, 4);
        d->awaiting_ack = false;
        break;

    case SP_R_BEACON:
        d->info.beacons++;
        d->beacon_had_data = n > 2 && pl[2] != 0;
        // unknown firmware: ask for DeviceInfo (at most every 10 min; it comes back as DATA)
        if (d->info.decoded && d->info.fw == 0 && d->out_count < OUTBOX &&
            (!d->info_req_us || f->t_us - d->info_req_us > 600LL * 1000000)) {
            const uint8_t q = SP_M_INFO;
            d->info_req_us = f->t_us;
            queue_cmd(d, SP_M_GET, &q, 1);
            event("%s frage Firmware ab", short_id(d->info.ext));
        }
        if (d->out_count > 0 && !d->awaiting_ack) send_next_data(d);
        else if (!d->awaiting_ack) finish_exchange(d);
        break;

    case SP_R_DATA: {
        uint8_t plain[SP_KEY_LEN];
        d->info.data_rx++;
        d->info.last_activity_us = f->t_us;
        int key = n <= SP_KEY_LEN ? sp_decrypt(pl, n, plain) : -1;
        if (key >= 0) {
            d->key = key;
            d->info.right_approx = (key == 1);
            d->info.decoded = true;
            d->info.need_restart = false;
            handle_messages(d, plain, n);
            save_last();

        } else {
            d->info.data_undecoded++;
            // the key depends on the feeder's start handshake; after a fresh start (batteries
            // out/in) the feeder uses a key we know
            if (!d->info.need_restart) event("%s Daten unlesbar - Napf neu starten", short_id(d->info.ext));
            d->info.need_restart = true;
        }
        send_short(d, SP_R_ACK, n > 1 ? pl[1] : 0, 0x00, 4);   // 02 seq <their seq> 00
        break;
    }

    case SP_R_ACK:           // device acknowledged our DATA
        if (d->awaiting_ack && n > 2 && pl[2] == d->awaiting_seq) {
            d->awaiting_ack = false;
            d->out_head = (d->out_head + 1) % OUTBOX;
            d->out_count--;
            if (d->out_count > 0) send_next_data(d);
            else finish_exchange(d);
        }
        break;

    case SP_R_END:
    default:
        break;
    }
    xSemaphoreGive(s_lock);
}

void hub_tick(void)
{
    static int64_t last_save;
    int64_t now = esp_timer_get_time();
    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (int i = 0; i < HUB_MAX_DEVS; i++) {
        hubdev_t *d = &s_dev[i];
        if (!d->info.used) continue;
        if (d->awaiting_ack && now - d->awaiting_since > 300000) d->awaiting_ack = false;   // retry at next beacon
        if (d->info.online && now - d->info.last_seen_us > 60LL * 1000000) {
            d->info.online = false;
            event("%s offline", short_id(d->info.ext));
        }
    }
    xSemaphoreGive(s_lock);
    if (now - last_save > 600LL * 1000000) {   // counter persistence every 10 min
        last_save = now;
        save();
    }
}

bool hub_cmd_zero(int idx, uint8_t which)
{
    // PetHubLocal generate.py ZEROSCALE: 0d .. 00 19 00 00 00 03 00 00 00 00 01 SS
    const uint8_t data[] = {0x00, 0x19, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00, 0x01, which};
    xSemaphoreTake(s_lock, portMAX_DELAY);
    hubdev_t *d = pick(idx);
    if (d) queue_cmd(d, SP_M_ZERO, data, sizeof data);
    xSemaphoreGive(s_lock);
    if (d) event("Tara gesendet, wartet auf Napf");
    return d != NULL;
}

bool hub_cmd_target(int idx, uint8_t bowl, float grams)
{
    int32_t v = (int32_t)(grams * 100.0f + 0.5f);
    const uint8_t data[] = {bowl ? 0x0b : 0x0a, v & 0xFF, (v >> 8) & 0xFF, (v >> 16) & 0xFF, (v >> 24) & 0xFF};
    xSemaphoreTake(s_lock, portMAX_DELAY);
    hubdev_t *d = pick(idx);
    if (d) {
        queue_cmd(d, SP_M_CONFIG, data, sizeof data);
        if (bowl) d->info.target_r = grams; else d->info.target_l = grams;
        save();
    }
    xSemaphoreGive(s_lock);
    if (d) event("Ziel %s %.0f g gesendet", bowl ? "rechts" : "links", grams);
    return d != NULL;
}

bool hub_cmd_close_delay(int idx, uint16_t ms)
{
    // PetHubLocal SETCLOSEDELAY: 09 .. 0d LL LL LL LL
    const uint8_t data[] = {0x0d, ms & 0xFF, ms >> 8, 0x00, 0x00};
    xSemaphoreTake(s_lock, portMAX_DELAY);
    hubdev_t *d = pick(idx);
    if (d) {
        queue_cmd(d, SP_M_CONFIG, data, sizeof data);
        d->info.close_delay_ms = ms;
    }
    xSemaphoreGive(s_lock);
    if (d) event("Schliessen %u ms gesendet", ms);
    return d != NULL;
}

uint32_t hub_tare_acks(void) { return s_tare_acks; }

bool hub_cmd_bowls(int idx, uint8_t bowls)
{
    // PetHubLocal SETBOWLCOUNT: 09 .. 0c NN 00 00 00 (1 = one big bowl on both load cells, 2 = two bowls)
    if (bowls != 1 && bowls != 2) return false;
    const uint8_t data[] = {0x0c, bowls, 0x00, 0x00, 0x00};
    xSemaphoreTake(s_lock, portMAX_DELAY);
    hubdev_t *d = pick(idx);
    if (d) {
        queue_cmd(d, SP_M_CONFIG, data, sizeof data);
        d->info.bowls = bowls;
        d->info.fill_l = d->info.fill_r = 0;   // the old refill levels mean nothing in the other mode
        save_last();
    }
    xSemaphoreGive(s_lock);
    if (d) event("Schalen: %u gesendet", bowls);
    return d != NULL;
}

bool hub_cmd_get(int idx, uint8_t msg_type)
{
    return hub_cmd_get_sub(idx, msg_type, (msg_type == SP_M_CONFIG || msg_type == SP_M_TAG) ? 0xff : -1);
}

bool hub_cmd_get_sub(int idx, uint8_t msg_type, int sub)   // sub < 0: no second byte
{
    uint8_t data[2] = {msg_type, (uint8_t)sub};
    size_t dl = sub >= 0 ? 2 : 1;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    hubdev_t *d = pick(idx);
    if (d) queue_cmd(d, SP_M_GET, data, dl);
    xSemaphoreGive(s_lock);
    return d != NULL;
}

void hub_set_learn_cb(hub_learn_cb_t cb) { s_learn_cb = cb; }
void hub_learn_start(int seconds) { s_learn_until_us = seconds > 0 ? esp_timer_get_time() + (int64_t)seconds * 1000000 : 0; }
int hub_learn_remaining(void)
{
    int64_t u = s_learn_until_us, now = esp_timer_get_time();
    return u && now < u ? (int)((u - now + 999999) / 1000000) : 0;
}
bool hub_learn_last(uint8_t chip[7])
{
    if (s_have_learned) memcpy(chip, s_learned, 7);
    return s_have_learned;
}

bool hub_get_dev(int idx, hub_dev_info_t *out)
{
    if (idx < 0 || idx >= HUB_MAX_DEVS) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_dev[idx].info;
    xSemaphoreGive(s_lock);
    return out->used;
}

void hub_forget(int idx)
{
    if (idx < 0 || idx >= HUB_MAX_DEVS) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool was = s_dev[idx].info.used;
    char id[8];
    snprintf(id, sizeof id, "%s", short_id(s_dev[idx].info.ext));
    memset(&s_dev[idx], 0, sizeof s_dev[idx]);
    s_dev[idx].info.close_delay_ms = 0xffff;
    save();
    save_last();
    xSemaphoreGive(s_lock);
    if (was) event("Napf %d (%s) vergessen", idx + 1, id);
}

int hub_dev_count(void)
{
    int n = 0;
    for (int i = 0; i < HUB_MAX_DEVS; i++) n += s_dev[i].info.used;
    return n;
}

int hub_dev_next(int idx, int step)
{
    for (int k = 1; k <= HUB_MAX_DEVS; k++) {
        int i = ((idx + step * k) % HUB_MAX_DEVS + HUB_MAX_DEVS) % HUB_MAX_DEVS;
        if (s_dev[i].info.used) return i;
    }
    return -1;
}

void hub_forget_all(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memset(s_dev, 0, sizeof s_dev);
    save();
    save_last();
    xSemaphoreGive(s_lock);
    event("alle Geraete vergessen");
}

int hub_get_feeds(hub_feed_t *out, int max)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int n = s_feed_count < max ? s_feed_count : max;
    for (int i = 0; i < n; i++) out[i] = s_feeds[(s_feed_head - 1 - i + FEEDLOG) % FEEDLOG];
    xSemaphoreGive(s_lock);
    return n;
}

void hub_totals(int dev, float *eaten_g, int *meals)
{
    uint32_t m = 0;
    catlog_totals(dev, eaten_g, &m, NULL);     // lifetime, from the persistent log
    *meals = (int)m;
}
