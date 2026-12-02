#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef int nvs_handle_t;
#define NVS_READONLY 0
#define NVS_READWRITE 1
#ifndef ESP_OK
#define ESP_OK 0
#endif
extern char g_nvs_name[4][64];        // keys "name", "name1".."name3"
extern uint32_t g_nvs_ver;
extern int g_nvs_has_name[4], g_nvs_has_ver;
static inline int nvs_name_idx(const char *k) { return k[4] ? k[4] - '0' : 0; }
static inline int nvs_open(const char *ns, int m, nvs_handle_t *h) { (void)ns; (void)m; *h = 1; return 0; }
static inline int nvs_get_str(nvs_handle_t h, const char *k, char *o, size_t *n) { (void)h; int i = nvs_name_idx(k); if (!g_nvs_has_name[i]) return 1;
    if (strlen(g_nvs_name[i]) + 1 > *n) return 2; strcpy(o, g_nvs_name[i]); return 0; }
static inline int nvs_set_str(nvs_handle_t h, const char *k, const char *v) { (void)h; int i = nvs_name_idx(k); snprintf(g_nvs_name[i], sizeof g_nvs_name[i], "%s", v); g_nvs_has_name[i] = 1; return 0; }
static inline int nvs_erase_key(nvs_handle_t h, const char *k) { (void)h; int i = nvs_name_idx(k); if (!g_nvs_has_name[i]) return 1; g_nvs_has_name[i] = 0; return 0; }
static inline int nvs_get_u32(nvs_handle_t h, const char *k, uint32_t *v) { (void)h; (void)k; if (!g_nvs_has_ver) return 1; *v = g_nvs_ver; return 0; }
static inline int nvs_set_u32(nvs_handle_t h, const char *k, uint32_t v) { (void)h; (void)k; g_nvs_ver = v; g_nvs_has_ver = 1; return 0; }
// blobs by key ("chips", "chippet")
static struct { char k[16]; uint8_t v[512]; size_t n; } g_nvs_blobs[4];
static inline int nvs_blob_idx(const char *k, int make) {
    for (int i = 0; i < 4; i++) if (g_nvs_blobs[i].n && !strcmp(g_nvs_blobs[i].k, k)) return i;
    if (make) for (int i = 0; i < 4; i++) if (!g_nvs_blobs[i].n) { strncpy(g_nvs_blobs[i].k, k, 15); return i; }
    return -1; }
static inline int nvs_get_blob(nvs_handle_t h, const char *k, void *o, size_t *n) { (void)h; int i = nvs_blob_idx(k, 0); if (i < 0) return 1;
    if (*n < g_nvs_blobs[i].n) return 2; memcpy(o, g_nvs_blobs[i].v, g_nvs_blobs[i].n); *n = g_nvs_blobs[i].n; return 0; }
static inline int nvs_set_blob(nvs_handle_t h, const char *k, const void *v, size_t n) { (void)h;
    if (n > 512 || !n) return 3; int i = nvs_blob_idx(k, 1); if (i < 0) return 4; memcpy(g_nvs_blobs[i].v, v, n); g_nvs_blobs[i].n = n; return 0; }
static inline void nvs_blob_drop(const char *k) { int i = nvs_blob_idx(k, 0); if (i >= 0) g_nvs_blobs[i].n = 0; }
static inline int nvs_commit(nvs_handle_t h) { (void)h; return 0; }
static inline void nvs_close(nvs_handle_t h) { (void)h; }
