// Flash chip of the host test: 8 MB; partitions behind the table are registered at run time (animals 2..4)
#pragma once
#include <stdlib.h>
#include "esp_partition.h"
typedef struct { int dummy; } esp_flash_t;
static esp_flash_t g_host_chip;
#define esp_flash_default_chip (&g_host_chip)
typedef int esp_partition_subtype_t;
static inline esp_err_t esp_flash_get_size(esp_flash_t *c, uint32_t *out) { (void)c; *out = 0x800000; return ESP_OK; }
// registered partitions keep their memory over a simulated reboot (it is flash)
typedef struct { char label[8]; esp_partition_t p; } host_reg_t;
extern host_reg_t g_host_reg[4];
static inline esp_err_t esp_partition_register_external(esp_flash_t *c, size_t off, size_t size, const char *label, int type,
                                                         esp_partition_subtype_t st, const esp_partition_t **out)
{
    (void)c; (void)off; (void)type; (void)st;
    for (int i = 0; i < 4; i++) {
        if (!g_host_reg[i].label[0]) {
            snprintf(g_host_reg[i].label, sizeof g_host_reg[i].label, "%s", label);
            g_host_reg[i].p.size = (uint32_t)size;
            g_host_reg[i].p.mem = malloc(size);
            memset(g_host_reg[i].p.mem, 0xFF, size);
        }
        if (!strcmp(g_host_reg[i].label, label)) { *out = &g_host_reg[i].p; return ESP_OK; }
    }
    return ESP_FAIL;
}
