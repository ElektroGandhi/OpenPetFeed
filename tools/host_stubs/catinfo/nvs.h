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
extern char g_nvs_name[64];
extern uint32_t g_nvs_ver;
extern int g_nvs_has_name, g_nvs_has_ver;
static inline int nvs_open(const char *ns, int m, nvs_handle_t *h) { (void)ns; (void)m; *h = 1; return 0; }
static inline int nvs_get_str(nvs_handle_t h, const char *k, char *o, size_t *n) { (void)h; (void)k; if (!g_nvs_has_name) return 1;
    if (strlen(g_nvs_name) + 1 > *n) return 2; strcpy(o, g_nvs_name); return 0; }
static inline int nvs_set_str(nvs_handle_t h, const char *k, const char *v) { (void)h; (void)k; snprintf(g_nvs_name, sizeof g_nvs_name, "%s", v); g_nvs_has_name = 1; return 0; }
static inline int nvs_get_u32(nvs_handle_t h, const char *k, uint32_t *v) { (void)h; (void)k; if (!g_nvs_has_ver) return 1; *v = g_nvs_ver; return 0; }
static inline int nvs_set_u32(nvs_handle_t h, const char *k, uint32_t v) { (void)h; (void)k; g_nvs_ver = v; g_nvs_has_ver = 1; return 0; }
static uint8_t g_nvs_blob[512];   // "chips"
static size_t g_nvs_blob_n;
static inline int nvs_get_blob(nvs_handle_t h, const char *k, void *o, size_t *n) { (void)h; (void)k; if (!g_nvs_blob_n) return 1;
    if (*n < g_nvs_blob_n) return 2; memcpy(o, g_nvs_blob, g_nvs_blob_n); *n = g_nvs_blob_n; return 0; }
static inline int nvs_set_blob(nvs_handle_t h, const char *k, const void *v, size_t n) { (void)h; (void)k;
    if (n > sizeof g_nvs_blob) return 3; memcpy(g_nvs_blob, v, n); g_nvs_blob_n = n; return 0; }
static inline int nvs_commit(nvs_handle_t h) { (void)h; return 0; }
static inline void nvs_close(nvs_handle_t h) { (void)h; }
