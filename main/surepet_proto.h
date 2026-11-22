// SurePet radio payload codec — C port of tools/surepet.py (see docs/PROTOKOLL.md)
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SP_PAN            0x3421
#define SP_DIR_FROM_DEV   0x2A
#define SP_DIR_FROM_HUB   0x2D
#define SP_KEY_LEN        75
#define SP_MAX_MSGS       6
#define SP_NUM_KEYS       2   // 0 = old firmware, 1 = firmware 406 after fresh start

// radio payload byte 0
enum { SP_R_DATA = 0x01, SP_R_ACK = 0x02, SP_R_BEACON = 0x08, SP_R_MORE = 0x09,
       SP_R_END = 0x0A, SP_R_START = 0x13, SP_R_START_ACK = 0x14 };

// message types (cloud level)
enum { SP_M_ACK = 0x00, SP_M_GET = 0x01, SP_M_TIME = 0x07, SP_M_CONFIG = 0x09, SP_M_INFO = 0x0B,
       SP_M_BATTERY = 0x0C, SP_M_ZERO = 0x0D, SP_M_BOOT10 = 0x10, SP_M_TAG = 0x11,
       SP_M_STATUS16 = 0x16, SP_M_BOOT17 = 0x17, SP_M_FEED = 0x18 };

typedef struct {
    uint8_t type;
    uint16_t counter;
    const uint8_t *data;      // bytes after the 8-byte message header
    uint8_t data_len;
    uint8_t known;            // how many data bytes lie inside the known part of the key
} sp_msg_t;

// Decrypt a DATA radio payload into plain (same length) with the first key whose header
// checks out. Returns the key index, or -1 if no known key fits.
int sp_decrypt(const uint8_t *raw, size_t len, uint8_t *plain);
bool sp_parity_ok(const uint8_t *plain, size_t len);

// Split a decrypted DATA payload into messages. multi=true for device->hub frames.
int sp_parse(const uint8_t *plain, size_t len, int key, sp_msg_t *msgs, int max);

// Build an encrypted DATA radio payload. Returns total length (0 on error).
size_t sp_build_data(uint8_t *out, uint8_t seq, uint8_t dir, const uint8_t *body, size_t body_len, int key);

// Build a hub command body: [type][00][counter][timestamp][data]
size_t sp_body(uint8_t *out, uint8_t type, uint16_t counter, const uint8_t *data, size_t data_len);

void sp_set_time_base(int64_t unix_utc_at_boot);
uint32_t sp_device_ts(void);

int32_t sp_i32(const uint8_t *p);
