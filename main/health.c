// Placeholder until the health module is written (docs/KONZEPT_TIER_GESUNDHEIT.md)
#include "health.h"
#include <string.h>
void health_init(void) {}
int health_extras_get(int pet, health_extra_t out[HEALTH_EXTRAS]) { (void)pet; (void)out; return 0; }
bool health_extras_set(int pet, const health_extra_t *in, int n) { (void)pet; (void)in; (void)n; return false; }
int health_meds_get(int pet, health_med_t out[HEALTH_MEDS]) { (void)pet; (void)out; return 0; }
bool health_meds_set(int pet, const health_med_t *in, int n) { (void)pet; (void)in; (void)n; return false; }
uint32_t health_med_next(int pet, bool *due) { (void)pet; *due = false; return 0; }
void health_med_given(int pet, uint32_t t) { (void)pet; (void)t; }
uint32_t health_med_version(void) { return 0; }
bool health_litter_visit(int pet, uint32_t t, uint16_t w, uint16_t s, uint8_t k) { (void)pet; (void)t; (void)w; (void)s; (void)k; return false; }
bool health_weight_manual(int pet, uint32_t t, uint16_t w) { (void)pet; (void)t; (void)w; return false; }
int health_days(int pet, health_day_t *out, int max) { (void)pet; (void)out; (void)max; return 0; }
uint32_t health_litter_version(void) { return 0; }
