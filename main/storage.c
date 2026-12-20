#include "storage.h"
#include "lang.h"
#include "ff.h"
#include "diskio_sdmmc.h"
#include "memwatch.h"

#include <dirent.h>
#include <stdlib.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "driver/gpio.h"
#include "driver/sdspi_host.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdmmc_cmd.h"

#include "board.h"
#include "ota.h"
#include "settings.h"

static const char *TAG = "storage";

#define MOUNT      "/sdcard"
#define DIR_PATH   MOUNT "/opencatfeed"
#define HIST_PATH  DIR_PATH "/history.bin"
#define FW_PATH    MOUNT "/opencatfeed.bin"
#define REC        CATLOG_REC_SIZE

static SemaphoreHandle_t s_lock;
static TaskHandle_t s_task;
static sdmmc_card_t *s_card;
static bool s_mounted;
static uint32_t s_archived;        // records in the archive file
static uint32_t s_last_seq;        // newest seq in the archive file (0 = empty)
static bool s_archive_ok;          // file opened and checked since the last mount
static char s_err[48];
static catlog_rec_t s_buf[16];      // shared record buffer (always used under s_lock); RAM is tight
static volatile bool s_retry_now;   // settings changed: try the card at once

static void set_err(const char *e)
{
    if (strcmp(s_err, e)) ESP_LOGW(TAG, "%s", e[0] ? e : "ok");
    snprintf(s_err, sizeof s_err, "%s", e);
}

// ---------------------------------------------------------------- card
static bool mount(void)
{
    if (s_mounted) return true;
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = BOARD_SPI_HOST;            // bus already set up by board_init (shared with the LCD)
    host.max_freq_khz = 20000;
    sdspi_device_config_t dev = SDSPI_DEVICE_CONFIG_DEFAULT();
    dev.gpio_cs = BOARD_PIN_SD_CS;
    dev.host_id = BOARD_SPI_HOST;
    const esp_vfs_fat_sdmmc_mount_config_t mc = {
        .format_if_mount_failed = false,
        .max_files = 3,
        .allocation_unit_size = 16 * 1024,
    };
    esp_err_t r = esp_vfs_fat_sdspi_mount(MOUNT, &host, &dev, &mc, &s_card);
    if (r != ESP_OK) {
        s_card = NULL;
        // keep the card deselected while the display uses the bus
        gpio_set_direction(BOARD_PIN_SD_CS, GPIO_MODE_OUTPUT);
        gpio_set_level(BOARD_PIN_SD_CS, 1);
        set_err(r == ESP_FAIL ? N_("Karte nicht lesbar (FAT32 formatieren)") : N_("keine SD-Karte"));
        return false;
    }
    s_mounted = true;
    s_archive_ok = false;
    set_err("");
    ESP_LOGI(TAG, "SD card %s, %llu MB", s_card->cid.name,
             (unsigned long long)s_card->csd.capacity * s_card->csd.sector_size / (1024 * 1024));
    return true;
}

static void unmount(const char *why)
{
    if (!s_mounted) return;
    esp_vfs_fat_sdcard_unmount(MOUNT, s_card);
    s_card = NULL;
    s_mounted = false;
    s_archive_ok = false;
    gpio_set_direction(BOARD_PIN_SD_CS, GPIO_MODE_OUTPUT);
    gpio_set_level(BOARD_PIN_SD_CS, 1);
    set_err(why);
}

// ---------------------------------------------------------------- firmware from the card
static void sd_update(void)
{
    FILE *f = fopen(FW_PATH, "rb");
    if (!f) return;
    struct stat st;
    if (stat(FW_PATH, &st) != 0) { fclose(f); return; }
    ESP_LOGI(TAG, "firmware file on the SD card, %ld bytes", (long)st.st_size);
    char err[64] = "";
    uint8_t *buf = malloc(4096);   // only at boot, before Wi-Fi needs the RAM
    ota_job_t *j = buf ? ota_begin(st.st_size, err, sizeof err) : NULL;
    bool ok = j != NULL;
    while (ok) {
        size_t n = fread(buf, 1, 4096, f);
        if (!n) break;
        ok = ota_write(j, buf, n, err, sizeof err);
    }
    fclose(f);
    free(buf);
    if (ok) ok = ota_finish(j, err, sizeof err);
    else ota_abort(j);
    // rename in any case, so a bad file is not tried at every boot
    remove(FW_PATH ".installiert");
    remove(FW_PATH ".fehler");
    rename(FW_PATH, ok ? FW_PATH ".installiert" : FW_PATH ".fehler");
    if (ok) {
        ESP_LOGI(TAG, "SD update installed, restarting");
        unmount("");
        esp_restart();
    }
    ESP_LOGE(TAG, "SD update failed: %s", err);
}

// ---------------------------------------------------------------- archive
// Open (create) the archive and find its newest record. A partial record at the end (power
// loss while writing) is ignored and overwritten by the next sync.
static bool archive_open_check(void)
{
    if (s_archive_ok) return true;
    mkdir(DIR_PATH, 0775);
    FILE *f = fopen(HIST_PATH, "rb");
    if (!f) f = fopen(HIST_PATH, "w+b");
    if (!f) { set_err(N_("Archiv nicht anlegbar")); return false; }
    const long size = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
    uint32_t n = size > 0 ? (uint32_t)(size / REC) : 0;
    bool err = size < 0;   // a read ERROR is no damaged tail: walking back to 0, the next sync would overwrite the archive
    s_last_seq = 0;
    while (n > 0 && !err) {   // newest valid record (skip a damaged tail)
        catlog_rec_t r;
        const bool seek = !fseek(f, (long)(n - 1) * REC, SEEK_SET), got = seek && fread(&r, REC, 1, f) == 1;
        err = !seek || (!got && ferror(f));
        if (got && catlog_rec_valid(&r)) { s_last_seq = r.seq; break; }
        if (!err) n--;
    }
    fclose(f);
    if (err) { set_err(N_("SD-Karte Fehler")); return false; }
    s_archived = n;
    // the card belongs to another history (flash log started again): keep it aside
    if (s_last_seq > catlog_newest_seq()) {
        char old[64];
        for (int i = 1; i < 100; i++) {
            snprintf(old, sizeof old, DIR_PATH "/hist%02d.bin", i);
            struct stat st;
            if (stat(old, &st) != 0) break;
        }
        if (rename(HIST_PATH, old)) { set_err(N_("Archiv passt nicht")); return false; }   // never write over old history
        ESP_LOGW(TAG, "archive does not match this log, moved to %s", old);
        s_archived = 0;
        s_last_seq = 0;
    }
    s_archive_ok = true;
    ESP_LOGI(TAG, "archive: %lu records, newest seq %lu", (unsigned long)s_archived, (unsigned long)s_last_seq);
    return true;
}

// Copy records from flash that are not on the card yet. Caller holds s_lock.
static bool archive_sync_(void);
static bool archive_sync(void)   // marked for the memory watch
{
    memwatch_begin(MW_SD, NULL);
    bool ok = archive_sync_();
    memwatch_end(MW_SD);
    return ok;
}
static bool archive_sync_(void)
{
    if (!archive_open_check()) return false;
    if (catlog_newest_seq() <= s_last_seq) return true;
    FILE *f = fopen(HIST_PATH, "r+b");
    if (!f) { unmount(N_("SD-Karte entfernt?")); return false; }
    if (fseek(f, (long)s_archived * REC, SEEK_SET) != 0) { fclose(f); unmount(N_("SD-Karte Fehler")); return false; }
    uint32_t copied = 0;
    bool ok = true;
    for (;;) {
        int n = catlog_read_raw_from(s_last_seq + 1, s_buf, 16);
        if (n <= 0) break;
        if (fwrite(s_buf, REC, n, f) != (size_t)n) { ok = false; break; }
        s_archived += n;
        s_last_seq = s_buf[n - 1].seq;
        copied += n;
    }
    if (ok && (fflush(f) != 0 || fsync(fileno(f)) != 0)) ok = false;
    fclose(f);
    if (!ok) { unmount(N_("SD-Karte voll oder entfernt")); s_archive_ok = false; return false; }
    if (copied > 1) ESP_LOGI(TAG, "%lu records copied to the card", (unsigned long)copied);
    return true;
}

static bool archive_on(void)
{
    settings_t s;
    settings_get(&s);
    return s.sd_archive;
}

// Statistics over the whole archive (card) or over flash, then handed to catlog
static void rebuild_stats(bool from_card)
{
    static catstats_t st[CATLOG_DEVS];   // RAM is tight: not on the stack
    uint32_t upto = 0;
    if (from_card) {
        catlog_stats_reset_all(st);
        FILE *f = fopen(HIST_PATH, "rb");
        if (f) {
            size_t n;
            uint32_t left = s_archived;
            while (left && (n = fread(s_buf, REC, left < 16 ? left : 16, f)) > 0) {
                for (size_t i = 0; i < n; i++)
                    if (catlog_rec_valid(&s_buf[i])) { catlog_stats_account(st, &s_buf[i]); upto = s_buf[i].seq; }
                left -= n;
            }
            fclose(f);
        }
    } else {
        catlog_scan_stats(st, &upto);
    }
    catlog_adopt_stats(st, upto);
    ESP_LOGI(TAG, "statistics from %s: %lu meals (feeder 1)", from_card ? "SD card" : "flash", (unsigned long)st[0].meals);
}

static void storage_task(void *arg)
{
    bool stats_from_card = false;
    int64_t last_try = 0;
    for (;;) {
        bool want = archive_on();
        xSemaphoreTake(s_lock, portMAX_DELAY);
        int64_t now = xTaskGetTickCount() / configTICK_RATE_HZ;
        // mounted whenever a card is inserted (diary, litter visits); the archive is copied only with the setting on
        if (!s_mounted && (s_retry_now || now - last_try >= 60)) { last_try = now; mount(); }
        s_retry_now = false;
        bool active = want && s_mounted && archive_sync();
        bool dropped = catlog_take_drop_notice();   // matters only while the statistics come from flash
        bool rebuild = catlog_take_rebuild_request() || active != stats_from_card || (dropped && !active);
        if (rebuild) {
            rebuild_stats(active);
            stats_from_card = active;
        }
        xSemaphoreGive(s_lock);
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(5000));
    }
}

void storage_settings_changed(void)
{
    s_retry_now = true;
    if (s_task) xTaskNotifyGive(s_task);
}

void storage_start(void)
{
    s_lock = xSemaphoreCreateMutex();
    if (mount()) sd_update();   // a firmware file on the card is installed first
    xTaskCreate(storage_task, "storage", 3584, NULL, 2, &s_task);
}

void storage_info(storage_info_t *out)
{
    memset(out, 0, sizeof *out);
    out->archive_on = archive_on();
    out->flash_records = catlog_count();
    xSemaphoreTake(s_lock, portMAX_DELAY);
    out->mounted = s_mounted;
    if (s_mounted) {
        uint64_t total = 0, free_b = 0;
        if (esp_vfs_fat_info(MOUNT, &total, &free_b) == ESP_OK) {
            out->total_bytes = total;
            out->free_bytes = free_b;
        }
    }
    out->archive_active = out->archive_on && s_mounted && s_archive_ok;
    out->archived = s_archive_ok ? s_archived : 0;
    uint32_t newest = catlog_newest_seq();
    out->pending = out->archive_active && newest > s_last_seq ? newest - s_last_seq : 0;
    snprintf(out->error, sizeof out->error, "%s", s_err);
    xSemaphoreGive(s_lock);
}

int storage_read(catlog_entry_t *out, int max, uint32_t skip, uint32_t *used)
{
    *used = 0;   // the card counts file places, damaged ones included: skip by those, not by what came out
    if (!archive_on()) return (int)(*used = (uint32_t)catlog_read(out, max, skip));
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool card = s_mounted && archive_sync();
    int n = 0;
    if (card && skip < s_archived) {
        FILE *f = fopen(HIST_PATH, "rb");
        if (f) {
            uint32_t newest_idx = s_archived - 1 - skip;          // file index of the first one wanted
            uint32_t cnt = (uint32_t)max < newest_idx + 1 ? (uint32_t)max : newest_idx + 1;
            if (cnt > 16) cnt = 16;
            uint32_t first = newest_idx + 1 - cnt;
            if (fseek(f, (long)first * REC, SEEK_SET) == 0 && fread(s_buf, REC, cnt, f) == cnt) {
                *used = cnt;
                for (int i = (int)cnt - 1; i >= 0; i--)
                    if (catlog_rec_valid(&s_buf[i])) catlog_rec_decode(&s_buf[i], &out[n++]);
            }
            fclose(f);
        }
    }
    xSemaphoreGive(s_lock);
    if (!card) return (int)(*used = (uint32_t)catlog_read(out, max, skip));
    return n;
}

const char *storage_card_take(int timeout_ms)
{
    if (!s_lock || xSemaphoreTake(s_lock, pdMS_TO_TICKS(timeout_ms)) != pdTRUE) return NULL;
    if (!s_mounted) { xSemaphoreGive(s_lock); return NULL; }
    // a card pulled while the archive is off would stay "mounted": ask the card itself (one SPI command)
    if (sdmmc_get_status(s_card) != ESP_OK) { unmount(N_("SD-Karte entfernt?")); xSemaphoreGive(s_lock); return NULL; }
    mkdir(DIR_PATH, 0775);   // exists already when the archive or an update used the card
    return DIR_PATH;
}

void storage_card_release(void) { xSemaphoreGive(s_lock); }

bool storage_format(char *err, size_t n)
{
    err[0] = 0;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    esp_err_t r;
    if (s_mounted) {
        r = esp_vfs_fat_sdcard_format(MOUNT, s_card);
    } else {   // inserted but not readable (no FAT): mount with formatting, only on this explicit request
        sdmmc_host_t host = SDSPI_HOST_DEFAULT();
        host.slot = BOARD_SPI_HOST;
        host.max_freq_khz = 20000;
        sdspi_device_config_t dev = SDSPI_DEVICE_CONFIG_DEFAULT();
        dev.gpio_cs = BOARD_PIN_SD_CS;
        dev.host_id = BOARD_SPI_HOST;
        // format_if_mount_failed formats a card without FAT while mounting (no second format afterwards)
        const esp_vfs_fat_sdmmc_mount_config_t mc = {.format_if_mount_failed = true, .max_files = 3, .allocation_unit_size = 16 * 1024};
        r = esp_vfs_fat_sdspi_mount(MOUNT, &host, &dev, &mc, &s_card);
        if (r == ESP_OK) s_mounted = true;
        else {
            s_card = NULL;
            gpio_set_direction(BOARD_PIN_SD_CS, GPIO_MODE_OUTPUT);   // keep the card off the bus the display shares
            gpio_set_level(BOARD_PIN_SD_CS, 1);
        }
    }
    if (r == ESP_OK) {
        char drv[3] = {(char)('0' + ff_diskio_get_pdrv_card(s_card)), ':', 0}, lab[16];
        snprintf(lab, sizeof lab, "%s%s", drv, "OPENCATFEED");   // generic name, no personal data on the card
        f_setlabel(lab);
        mkdir(DIR_PATH, 0775);
        s_archived = 0;
        s_last_seq = 0;
        s_archive_ok = false;
        set_err("");
        ESP_LOGI(TAG, "SD card formatted (OPENCATFEED)");
    } else {
        snprintf(err, n, "%s", s_mounted ? N_("Formatieren fehlgeschlagen") : N_("keine SD-Karte"));
        ESP_LOGE(TAG, "format: %s", esp_err_to_name(r));
        if (s_mounted) unmount(N_("Formatieren fehlgeschlagen"));   // the FAT may be gone: mount again in the next round
    }
    xSemaphoreGive(s_lock);
    storage_settings_changed();   // archive and statistics start over
    return r == ESP_OK;
}
