#pragma once
#include <stdint.h>
typedef int esp_err_t;
#define ESP_OK 0
typedef struct esp_timer *esp_timer_handle_t;
typedef struct { void (*callback)(void *); const char *name; } esp_timer_create_args_t;
extern int64_t g_now_us;
static inline int64_t esp_timer_get_time(void) { return g_now_us; }
static inline esp_err_t esp_timer_create(const esp_timer_create_args_t *a, esp_timer_handle_t *t) { (void)a; (void)t; return 1; }
static inline esp_err_t esp_timer_start_periodic(esp_timer_handle_t t, uint64_t us) { (void)t; (void)us; return ESP_OK; }
