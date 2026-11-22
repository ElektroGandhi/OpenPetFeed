#pragma once
typedef int *SemaphoreHandle_t;
static int g_sem_taken;
static inline SemaphoreHandle_t xSemaphoreCreateMutex(void) { static int m; return &m; }
static inline int xSemaphoreTake(SemaphoreHandle_t s, unsigned t) { (void)s; (void)t; g_sem_taken++; return 1; }
static inline int xSemaphoreGive(SemaphoreHandle_t s) { (void)s; g_sem_taken--; return 1; }
