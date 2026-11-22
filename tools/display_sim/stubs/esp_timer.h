#pragma once
#include <stdint.h>
extern int64_t g_sim_us;   // simulated clock (display_sim.c)
static inline int64_t esp_timer_get_time(void) { return g_sim_us; }
