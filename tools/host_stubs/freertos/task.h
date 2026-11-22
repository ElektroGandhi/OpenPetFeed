#pragma once
typedef void *TaskHandle_t;
static inline void vTaskDelay(TickType_t t) { (void)t; }
static inline TickType_t xTaskGetTickCount(void) { return 0; }
static inline int xTaskCreate(void (*f)(void *), const char *n, int s, void *a, int p, TaskHandle_t *h) { (void)f; (void)n; (void)s; (void)a; (void)p; if (h) *h = (void *)1; return 1; }
static inline void xTaskNotifyGive(TaskHandle_t h) { (void)h; }
static inline uint32_t ulTaskNotifyTake(int clear, TickType_t t) { (void)clear; (void)t; return 0; }
#define pdTRUE 1
