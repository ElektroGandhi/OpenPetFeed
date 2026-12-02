// Second NVS area "nvs2" (since 1.7.0) in the 64 KB of flash behind the photos of animals 2..4 (0x7F0000),
// registered at run time like those, so the update still works over Wi-Fi (the partition table is unchanged).
// The main NVS (24 KB) is nearly full with pairing, Wi-Fi, animals and the food history. nvs2 holds the newer
// data: own sorts with pack data, food history with mix parts, extras, medication plans, litter days, settings.
// All values are blobs in the namespace "ocf". Not ready (no flash space) = every call fails, nothing crashes.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define STORE2_OFF  0x7F0000
#define STORE2_SIZE 0x10000

bool store2_init(void);                                          // after nvs_flash_init(), before the modules
bool store2_ready(void);
bool store2_get(const char *key, void *buf, size_t *len);        // *len: buffer size in, stored size out
bool store2_set(const char *key, const void *buf, size_t len);   // writes and commits
bool store2_erase(const char *key);
bool store2_get_u8(const char *key, uint8_t *v);
bool store2_set_u8(const char *key, uint8_t v);
void store2_stats(uint32_t *used_entries, uint32_t *free_entries);   // diagnosis (/api/storage)
