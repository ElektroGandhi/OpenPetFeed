#include "surepet_proto.h"

#include <string.h>
#include <time.h>
#include "esp_timer.h"

// Peter Lambrechtsen's key (PetHubLocal zigsniff), byte 4 corrected to 0x9e (catfeeder)
// Key 0: older feeder firmware (Peter Lambrechtsen's key, byte 4 corrected to 0x9e)
static const uint8_t KEY_V1[SP_KEY_LEN] = {
    0x00, 0x00, 0x00, 0x00, 0x9e, 0x12, 0x5a, 0x71, 0xba, 0x96, 0x33, 0xf8, 0xc7, 0xfc, 0x4e, 0xaf,
    0xce, 0x9e, 0xe2, 0x03, 0xc3, 0xa8, 0x9e, 0xe4, 0x98, 0x82, 0x2b, 0xa0, 0x0d, 0x9b, 0xc7, 0xbd,
    0xe0, 0x54, 0xd5, 0xdd, 0x4a, 0xb0, 0x2b, 0xa6, 0x1a, 0x01, 0xfa, 0x47, 0x7a, 0xec, 0x12, 0x48,
    0x11, 0x27, 0x3f, 0x59, 0xee, 0x84, 0x8b, 0x93, 0x03, 0x90, 0x3b, 0x3a, 0xcd, 0x74, 0x67, 0x8f,
    0x83, 0x05, 0xd5, 0xef, 0x33, 0xdf, 0x79, 0xd5, 0xd5, 0x6e, 0x00,
};

// Key 1: firmware 406 after a fresh feeder start (START seq 0). Based on mretallack/catfeeder
// NEW_KEY, completed from own captures (2026-11-20). Only bytes 0..41 are known; 34 and 38 uncertain.
static const uint8_t KEY_S0[SP_KEY_LEN] = {
    0x00, 0x00, 0xea, 0xd4, 0x81, 0x1c, 0xe8, 0x39, 0xbf, 0x78, 0x26, 0xf4, 0x81, 0x72, 0xdf, 0x04,
    0xf1, 0xbf, 0xc0, 0x9d, 0x40, 0x6e, 0xfe, 0x75, 0xf4, 0x91, 0x7f, 0x7b, 0x82, 0x6a, 0xa9, 0x63,
    0xd3, 0x8b, 0x00, 0x44, 0x43, 0x8e, 0xac, 0x64, 0x1a, 0x63, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t *const KEYS[SP_NUM_KEYS] = {KEY_V1, KEY_S0};
static const uint8_t KEY_KNOWN[SP_NUM_KEYS] = {SP_KEY_LEN, 42};
#define PARITY_CONST 0xB2
#define PROTO_ID     0x7E

static int64_t s_unix_at_boot = 1763600000;   // overwritten by sp_set_time_base()

int32_t sp_i32(const uint8_t *p)
{
    return (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

int sp_decrypt(const uint8_t *raw, size_t len, uint8_t *plain)
{
    if (len < 8 || len > SP_KEY_LEN) return -1;
    for (int k = 0; k < SP_NUM_KEYS; k++) {
        for (size_t i = 0; i < len; i++) plain[i] = raw[i] ^ KEYS[k][i];
        // header: direction 2a/2d, 58, length-2, protocol 7e
        if ((plain[2] == SP_DIR_FROM_DEV || plain[2] == SP_DIR_FROM_HUB) && plain[3] == 0x58 &&
            plain[4] == (uint8_t)(len - 2) && plain[5] == PROTO_ID)
            return k;
    }
    return -1;
}

bool sp_parity_ok(const uint8_t *plain, size_t len)
{
    uint8_t x = 0;
    for (size_t i = 2; i < len; i++) x ^= plain[i];
    return x == PARITY_CONST;
}

// v points into plain; abs = absolute frame position of v[0]; known = known key bytes
static int parse_one(const uint8_t *v, uint8_t n, size_t abs, size_t known, sp_msg_t *m)
{
    if (n < 8 || abs + 8 > known) return 0;   // header itself must be readable
    m->type = v[0];
    m->counter = v[2] | (v[3] << 8);
    m->data = &v[8];
    m->data_len = n - 8;
    size_t data_abs = abs + 8;
    size_t k = known > data_abs ? known - data_abs : 0;
    m->known = k < m->data_len ? (uint8_t)k : m->data_len;
    return 1;
}

int sp_parse(const uint8_t *plain, size_t len, int key, sp_msg_t *msgs, int max)
{
    const uint8_t *body = &plain[6];
    size_t blen = len - 7;
    size_t known = (key >= 0 && key < SP_NUM_KEYS) ? KEY_KNOWN[key] : 0;
    int count = 0;
    if (plain[2] == SP_DIR_FROM_DEV) {
        size_t p = 0;
        while (p < blen && count < max) {
            if (6 + p >= known) break;            // length byte not readable
            uint8_t ln = body[p];
            if (ln == 0 || p + 1 + ln > blen) break;
            count += parse_one(&body[p + 1], ln, 6 + p + 1, known, &msgs[count]);
            p += 1 + ln;
        }
    } else if (max > 0) {
        count = parse_one(body, blen, 6, known, &msgs[0]);
    }
    return count;
}

size_t sp_build_data(uint8_t *out, uint8_t seq, uint8_t dir, const uint8_t *body, size_t body_len, int key)
{
    size_t n = 6 + body_len + 1;
    if (key < 0 || key >= SP_NUM_KEYS || n > KEY_KNOWN[key]) return 0;
    uint8_t plain[SP_KEY_LEN];
    plain[0] = SP_R_DATA;
    plain[1] = seq;
    plain[2] = dir;
    plain[3] = 0x58;
    plain[4] = (uint8_t)(n - 2);
    plain[5] = PROTO_ID;
    memcpy(&plain[6], body, body_len);
    uint8_t x = 0;
    for (size_t i = 2; i < n - 1; i++) x ^= plain[i];
    plain[n - 1] = x ^ PARITY_CONST;
    for (size_t i = 0; i < n; i++) out[i] = plain[i] ^ KEYS[key][i];
    return n;
}

void sp_set_time_base(int64_t unix_utc_at_boot) { s_unix_at_boot = unix_utc_at_boot; }

uint32_t sp_device_ts(void)
{
    time_t t = time(NULL);
    if (t < 1735689600) t = (time_t)(s_unix_at_boot + esp_timer_get_time() / 1000000);   // no NTP yet
    struct tm u;
    gmtime_r(&t, &u);
    return ((uint32_t)(u.tm_year + 1900 - 2000) << 26) | ((uint32_t)(u.tm_mon + 1) << 22) |
           ((uint32_t)u.tm_mday << 17) | ((uint32_t)u.tm_hour << 12) | ((uint32_t)u.tm_min << 6) | u.tm_sec;
}

size_t sp_body(uint8_t *out, uint8_t type, uint16_t counter, const uint8_t *data, size_t data_len)
{
    uint32_t ts = sp_device_ts();
    out[0] = type;
    out[1] = 0;
    out[2] = counter & 0xFF;
    out[3] = counter >> 8;
    out[4] = ts & 0xFF;
    out[5] = (ts >> 8) & 0xFF;
    out[6] = (ts >> 16) & 0xFF;
    out[7] = ts >> 24;
    memcpy(&out[8], data, data_len);
    return 8 + data_len;
}
