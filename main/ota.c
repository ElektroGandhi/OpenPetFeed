#include "ota.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_app_desc.h"
#include "esp_app_format.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "net.h"

static const char *TAG = "ota";

#define HDR_LEN (sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t) + sizeof(esp_app_desc_t))

struct ota_job {
    esp_ota_handle_t h;
    const esp_partition_t *part;
    size_t total, done;
    bool checked;
    uint8_t head[HDR_LEN];
};

static volatile bool s_busy;

bool ota_busy(void) { return s_busy; }
const char *ota_version(void) { return esp_app_get_description()->version; }

const char *ota_build_id(void)
{
    static char id[9];
    if (!id[0]) esp_app_get_elf_sha256(id, sizeof id);   // 8 hex digits
    return id;
}

ota_job_t *ota_begin(size_t total, char *err, size_t errlen)
{
    const esp_partition_t *part = esp_ota_get_next_update_partition(NULL);
    if (!part) { snprintf(err, errlen, "keine Update-Partition (einmal per USB flashen)"); return NULL; }
    if (total < HDR_LEN || total > part->size) { snprintf(err, errlen, "Datei hat falsche Groesse"); return NULL; }
    if (s_busy) { snprintf(err, errlen, "es laeuft schon ein Update"); return NULL; }
    ota_job_t *j = calloc(1, sizeof *j);
    if (!j) { snprintf(err, errlen, "kein Speicher"); return NULL; }
    j->part = part;
    j->total = total;
    if (esp_ota_begin(part, OTA_WITH_SEQUENTIAL_WRITES, &j->h) != ESP_OK) {
        free(j);
        snprintf(err, errlen, "Flash nicht bereit");
        return NULL;
    }
    s_busy = true;
    ESP_LOGI(TAG, "update into %s, %u bytes", part->label, (unsigned)total);
    return j;
}

// The first bytes must be an ESP32-C6 app named "opencatfeed" (protects against wrong files)
static bool check_head(ota_job_t *j, char *err, size_t errlen)
{
    const esp_image_header_t *ih = (const esp_image_header_t *)j->head;
    const esp_app_desc_t *d = (const esp_app_desc_t *)(j->head + sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t));
    if (ih->magic != ESP_IMAGE_HEADER_MAGIC || ih->chip_id != ESP_CHIP_ID_ESP32C6 || d->magic_word != ESP_APP_DESC_MAGIC_WORD) {
        snprintf(err, errlen, "keine ESP32-C6-Firmware");
        return false;
    }
    if (strncmp(d->project_name, "opencatfeed", sizeof d->project_name) != 0) {
        snprintf(err, errlen, "keine OpenCatFeed-Firmware (%.31s)", d->project_name);
        return false;
    }
    ESP_LOGI(TAG, "new version %.31s (%.16s %.16s)", d->version, d->date, d->time);
    return true;
}

bool ota_write(ota_job_t *j, const void *data, size_t len, char *err, size_t errlen)
{
    const uint8_t *p = data;
    if (!j->checked) {
        size_t take = j->done + len < HDR_LEN ? len : HDR_LEN - j->done;
        memcpy(j->head + j->done, p, take);
        if (j->done + take == HDR_LEN) {
            if (!check_head(j, err, errlen)) return false;
            j->checked = true;
            if (esp_ota_write(j->h, j->head, HDR_LEN) != ESP_OK) { snprintf(err, errlen, "Schreibfehler"); return false; }
        }
        j->done += take;
        p += take;
        len -= take;
        if (!len) return true;
    }
    if (esp_ota_write(j->h, p, len) != ESP_OK) { snprintf(err, errlen, "Schreibfehler"); return false; }
    j->done += len;
    return true;
}

bool ota_finish(ota_job_t *j, char *err, size_t errlen)
{
    bool ok = j->checked && j->done == j->total;
    if (!ok) snprintf(err, errlen, "Datei unvollstaendig");
    esp_err_t r = esp_ota_end(j->h);   // verifies the image (checksum / hash)
    if (ok && r != ESP_OK) { ok = false; snprintf(err, errlen, "Pruefung fehlgeschlagen"); }
    if (ok && esp_ota_set_boot_partition(j->part) != ESP_OK) { ok = false; snprintf(err, errlen, "Umschalten fehlgeschlagen"); }
    if (ok) ESP_LOGI(TAG, "update ok, next boot from %s", j->part->label);
    free(j);
    s_busy = false;
    return ok;
}

void ota_abort(ota_job_t *j)
{
    if (!j) return;
    esp_ota_abort(j->h);
    free(j);
    s_busy = false;
}

static void restart_cb(void *arg) { esp_restart(); }

void ota_restart_soon(void)
{
    static esp_timer_handle_t t;
    const esp_timer_create_args_t a = {.callback = restart_cb, .name = "restart"};
    if (!t && esp_timer_create(&a, &t) != ESP_OK) esp_restart();
    esp_timer_start_once(t, 1500 * 1000);
}

// A freshly installed version is confirmed after it has run for 30 s with Wi-Fi connected (or in
// the setup window, or without Wi-Fi when none is stored - then only the SD card can update it).
// Without that within 5 minutes it is rolled back to the previous version.
static void confirm_task(void *arg)
{
    const int64_t t0 = esp_timer_get_time();
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(5000));
        int64_t up = (esp_timer_get_time() - t0) / 1000000;
        net_state_t n = net_state();
        if (up >= 30 && (n == NET_CONNECTED || n == NET_SETUP || n == NET_OFF)) {
            esp_ota_mark_app_valid_cancel_rollback();
            ESP_LOGI(TAG, "new version %s confirmed", ota_version());
            break;
        }
        if (up >= 300) {
            ESP_LOGE(TAG, "new version does not reach Wi-Fi, going back to the previous one");
            esp_ota_mark_app_invalid_rollback_and_reboot();
        }
    }
    vTaskDelete(NULL);
}

void ota_start(void)
{
    esp_ota_img_states_t st;
    const esp_partition_t *run = esp_ota_get_running_partition();
    ESP_LOGI(TAG, "running %s from %s", ota_version(), run ? run->label : "?");
    if (run && esp_ota_get_state_partition(run, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY)
        xTaskCreate(confirm_task, "ota_ok", 3072, NULL, 3, NULL);
}
