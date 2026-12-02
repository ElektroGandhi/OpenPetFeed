#pragma once
#include <stddef.h>
#define MALLOC_CAP_8BIT 4
extern size_t g_block;
static inline size_t heap_caps_get_largest_free_block(int caps) { (void)caps; return g_block; }
