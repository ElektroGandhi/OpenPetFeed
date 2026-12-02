#include "store2.h"

#include <string.h>
#include "esp_flash.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "store2";
#define LABEL "nvs2"
#define NS    "ocf"
static bool s_ready;

bool store2_init(void)
{
    const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, LABEL);
    if (!p) {
        uint32_t chip = 0;
        if (esp_flash_get_size(NULL, &chip) != ESP_OK || STORE2_OFF + STORE2_SIZE > chip) {
            ESP_LOGW(TAG, "no flash behind 0x%x", STORE2_OFF);
            return false;
        }
        // register_external refuses an overlap with a partition of the table
        if (esp_partition_register_external(esp_flash_default_chip, STORE2_OFF, STORE2_SIZE, LABEL, ESP_PARTITION_TYPE_DATA,
                                            ESP_PARTITION_SUBTYPE_DATA_NVS, &p) != ESP_OK) {
            ESP_LOGW(TAG, "cannot register 0x%x", STORE2_OFF);
            return false;
        }
    }
    esp_err_t e = nvs_flash_init_partition(LABEL);
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {   // first start: area never used
        ESP_LOGI(TAG, "formatting %s", LABEL);
        if (nvs_flash_erase_partition(LABEL) == ESP_OK) e = nvs_flash_init_partition(LABEL);
    }
    s_ready = e == ESP_OK;
    if (!s_ready) ESP_LOGE(TAG, "%s not usable: %s", LABEL, esp_err_to_name(e));
    return s_ready;
}

bool store2_ready(void) { return s_ready; }

static bool open_ns(nvs_open_mode_t m, nvs_handle_t *h) { return s_ready && nvs_open_from_partition(LABEL, NS, m, h) == ESP_OK; }

bool store2_get(const char *key, void *buf, size_t *len)
{
    nvs_handle_t h;
    if (!open_ns(NVS_READONLY, &h)) return false;
    bool ok = nvs_get_blob(h, key, buf, len) == ESP_OK;
    nvs_close(h);
    return ok;
}

bool store2_set(const char *key, const void *buf, size_t len)
{
    nvs_handle_t h;
    if (!open_ns(NVS_READWRITE, &h)) return false;
    bool ok = nvs_set_blob(h, key, buf, len) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    return ok;
}

bool store2_erase(const char *key)
{
    nvs_handle_t h;
    if (!open_ns(NVS_READWRITE, &h)) return false;
    esp_err_t e = nvs_erase_key(h, key);
    bool ok = (e == ESP_OK || e == ESP_ERR_NVS_NOT_FOUND) && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    return ok;
}

bool store2_get_u8(const char *key, uint8_t *v)
{
    nvs_handle_t h;
    if (!open_ns(NVS_READONLY, &h)) return false;
    bool ok = nvs_get_u8(h, key, v) == ESP_OK;
    nvs_close(h);
    return ok;
}

bool store2_set_u8(const char *key, uint8_t v)
{
    nvs_handle_t h;
    if (!open_ns(NVS_READWRITE, &h)) return false;
    bool ok = nvs_set_u8(h, key, v) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    return ok;
}

void store2_stats(uint32_t *used, uint32_t *free_e)
{
    nvs_stats_t st = {0};
    if (!s_ready || nvs_get_stats(LABEL, &st) != ESP_OK) { *used = *free_e = 0; return; }
    *used = (uint32_t)st.used_entries;
    *free_e = (uint32_t)st.free_entries;
}
