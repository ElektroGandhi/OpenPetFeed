// Internal interface of the health module: health.c keeps the list of litter days (nvs2, one mutex), health_weight.c
// fills it and decides which weights count. Not for other modules - they use health.h.
#pragma once
#include "health.h"

void health_lock(void);
void health_unlock(void);
bool health_pet_ok(int pet);                       // valid animal and module initialised
health_day_t *health_days_load(int pet, int *n);   // under the lock: the kept days of pet, newest first; count in *n
health_day_t *health_day_rec(int day);             // under the lock, after health_days_load: record of day (made if
                                                   // new), NULL = older than all kept days while the list is full
bool health_days_save(int pet);                    // under the lock; counts the litter version up
void health_litter_touch(void);                    // litter version up without a save (the check was switched)
