#pragma once
#include <stddef.h>
#include <string.h>
typedef int nvs_handle_t;
#define ESP_OK 0
#define NVS_READONLY 0
#define NVS_READWRITE 1
extern char g_nvs_uri[96], g_nvs_user[48], g_nvs_pass[64];
static inline int nvs_open(const char *ns, int m, nvs_handle_t *h) { (void)ns; (void)m; *h = 1; return ESP_OK; }
static inline int nvs_get_str(nvs_handle_t h, const char *k, char *o, size_t *n) {
    (void)h; const char *v = !strcmp(k, "uri") ? g_nvs_uri : !strcmp(k, "user") ? g_nvs_user : g_nvs_pass;
    strncpy(o, v, *n); o[*n - 1] = 0; return ESP_OK; }
static inline int nvs_set_str(nvs_handle_t h, const char *k, const char *v) { (void)h; (void)k; (void)v; return ESP_OK; }
static inline int nvs_commit(nvs_handle_t h) { (void)h; return ESP_OK; }
static inline void nvs_close(nvs_handle_t h) { (void)h; }
