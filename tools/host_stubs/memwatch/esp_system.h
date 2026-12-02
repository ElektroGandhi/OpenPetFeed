#pragma once
#include <stdint.h>
extern uint32_t g_free, g_min;
static inline uint32_t esp_get_free_heap_size(void) { return g_free; }
static inline uint32_t esp_get_minimum_free_heap_size(void) { return g_min; }
