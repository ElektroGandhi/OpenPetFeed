// NVS in memory, blobs by key (tools/test_pets.c). The second NVS area (store2.h) uses the same store with the keys
// prefixed by "~", so both areas can be looked at and changed by the test.
#pragma once
#include <stddef.h>
#include <string.h>
typedef int nvs_handle_t;
#define ESP_OK 0
#define NVS_READONLY 0
#define NVS_READWRITE 1
#define HOST_BLOBS 40
#define HOST_BLOB_MAX 4096
typedef struct { char k[17]; unsigned char v[HOST_BLOB_MAX]; size_t n; } host_blob_t;
extern host_blob_t g_blobs[HOST_BLOBS];
extern int g_nvs_writes;
static inline int host_blob(const char *k, int make) {
    for (int i = 0; i < HOST_BLOBS; i++) if (g_blobs[i].n && !strcmp(g_blobs[i].k, k)) return i;
    if (make) for (int i = 0; i < HOST_BLOBS; i++) if (!g_blobs[i].n) { strncpy(g_blobs[i].k, k, 16); g_blobs[i].k[16] = 0; return i; }
    return -1; }
static inline int nvs_open(const char *ns, int m, nvs_handle_t *h) { (void)ns; (void)m; *h = 1; return ESP_OK; }
static inline int nvs_get_blob(nvs_handle_t h, const char *k, void *o, size_t *n) { (void)h; int i = host_blob(k, 0);
    if (i < 0) return 1; if (*n < g_blobs[i].n) return 2; memcpy(o, g_blobs[i].v, g_blobs[i].n); *n = g_blobs[i].n; return 0; }
static inline int nvs_set_blob(nvs_handle_t h, const char *k, const void *v, size_t n) { (void)h;
    if (!n || n > HOST_BLOB_MAX) return 3; int i = host_blob(k, 1); if (i < 0) return 4; memcpy(g_blobs[i].v, v, n); g_blobs[i].n = n; g_nvs_writes++; return 0; }
static inline int nvs_erase_key(nvs_handle_t h, const char *k) { (void)h; int i = host_blob(k, 0); if (i < 0) return 1; g_blobs[i].n = 0; return 0; }
static inline int nvs_commit(nvs_handle_t h) { (void)h; return ESP_OK; }
static inline void nvs_close(nvs_handle_t h) { (void)h; }
