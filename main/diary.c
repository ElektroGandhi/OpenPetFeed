// Placeholder until the diary module is written (docs/KONZEPT_TIER_GESUNDHEIT.md)
#include "diary.h"
#include <stddef.h>
bool diary_ready(void) { return false; }
int diary_list(int pet, uint32_t before_id, diary_entry_t *out, int max) { (void)pet; (void)before_id; (void)out; (void)max; return 0; }
bool diary_add(diary_entry_t *e) { (void)e; return false; }
bool diary_delete(uint32_t id) { (void)id; return false; }
bool diary_photo_path(uint32_t id, char *path, size_t n) { (void)id; (void)path; (void)n; return false; }
