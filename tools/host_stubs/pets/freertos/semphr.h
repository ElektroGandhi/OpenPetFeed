#pragma once
typedef int *SemaphoreHandle_t;
static int host_sem;
static inline SemaphoreHandle_t xSemaphoreCreateMutex(void) { return &host_sem; }
static inline int xSemaphoreTake(SemaphoreHandle_t s, unsigned t) { (void)t; (*s)++; return 1; }
static inline int xSemaphoreGive(SemaphoreHandle_t s) { (*s)--; return 1; }
