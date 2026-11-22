#pragma once
#include <stddef.h>
void *sim_malloc(size_t n);
void sim_free(void *p);
void *sim_realloc(void *p, size_t n);
