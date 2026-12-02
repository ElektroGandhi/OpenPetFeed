// Mutex for the host test: counts takes, and stops the test when a task would block on itself (a real deadlock)
#pragma once
#include <stdio.h>
#include <stdlib.h>
typedef int *SemaphoreHandle_t;
static int host_sem;
static inline SemaphoreHandle_t xSemaphoreCreateMutex(void) { return &host_sem; }
static inline int xSemaphoreTake(SemaphoreHandle_t s, unsigned t)
{
    (void)t;
    if (*s) { fprintf(stderr, "Sperre doppelt genommen (Verklemmung)\n"); abort(); }
    (*s)++;
    return 1;
}
static inline int xSemaphoreGive(SemaphoreHandle_t s) { (*s)--; return 1; }
