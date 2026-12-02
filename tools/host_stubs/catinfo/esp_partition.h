// In-memory flash partition for host tests (NOR semantics: erase -> 0xFF, write can only clear bits)
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define ESP_OK 0
#define ESP_FAIL -1
typedef int esp_err_t;
typedef enum { ESP_PARTITION_TYPE_DATA = 1 } esp_partition_type_t;
typedef enum { ESP_PARTITION_MMAP_DATA = 0 } esp_partition_mmap_memory_t;
typedef int esp_partition_mmap_handle_t;
typedef struct { uint32_t size; uint8_t *mem; } esp_partition_t;   // mem: the partition's flash
extern uint8_t g_flash[];
extern esp_partition_t g_part;
extern int g_fail_after;   // >= 0: the n-th following erase/write fails ("power cut"), then everything fails
static inline int flash_fail(void) { if (g_fail_after < 0) return 0; if (g_fail_after == 0) return 1; g_fail_after--; return 0; }
const esp_partition_t *host_find_registered(const char *label);
static inline const esp_partition_t *esp_partition_find_first(int t, int st, const char *l) { (void)t; (void)st;
    if (l && !strncmp(l, "pet", 3)) return host_find_registered(l);   // not in the partition table, see esp_flash.h
    return &g_part; }
static inline esp_err_t esp_partition_read(const esp_partition_t *p, size_t off, void *d, size_t n) { memcpy(d, p->mem + off, n); return ESP_OK; }
static inline esp_err_t esp_partition_erase_range(const esp_partition_t *p, size_t off, size_t n) {
    if ((off | n) & 0xFFF) return ESP_FAIL; if (flash_fail()) return ESP_FAIL; memset(p->mem + off, 0xFF, n); return ESP_OK; }
static inline esp_err_t esp_partition_write(const esp_partition_t *p, size_t off, const void *d, size_t n) {
    if (flash_fail()) { for (size_t i = 0; i < n / 2; i++) p->mem[off + i] &= ((const uint8_t *)d)[i]; return ESP_FAIL; }   // half written
    for (size_t i = 0; i < n; i++) p->mem[off + i] &= ((const uint8_t *)d)[i]; return ESP_OK; }
static inline esp_err_t esp_partition_mmap(const esp_partition_t *p, size_t off, size_t n, esp_partition_mmap_memory_t m, const void **out, esp_partition_mmap_handle_t *h) {
    (void)n; (void)m; *out = p->mem + off; *h = 1; return ESP_OK; }
