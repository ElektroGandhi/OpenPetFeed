// OpenCatFeed — local hub for the SurePet Feeder Connect on a Waveshare ESP32-C6-Touch-LCD-1.47.
// Mode (menuconfig "OpenCatFeed"): hub (default) or passive sniffer.
// Serial log lines (parsed by tools/sniff.py):
//   F <ms> <channel> <rssi> <lqi> <hex>   received frame (MAC header + payload, no FCS)
//   T <ms> <hex>                          transmitted frame
//   E <text>                              hub event
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "esp_task_wdt.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#include "board.h"
#include "hub.h"
#include "radio.h"
#include "surepet_proto.h"
#include "ui_hub.h"
#include "ui_sniffer.h"
#include "net.h"
#include "guard.h"
#include "catlog.h"
#include "catinfo.h"
#include "pets.h"
#include "settings.h"
#include "console.h"
#include "web.h"
#include "storage.h"
#include "ota.h"
#include "store2.h"
#include "health.h"
#include "memwatch.h"
#include <sys/time.h>

static const char *TAG = "main";

// Hub address used by mretallack/catfeeder (on-air byte order); known to pair with a real feeder
static const uint8_t CATFEEDER_ADDR[8] = {0x33, 0x22, 0x12, 0xff, 0xfe, 0xe8, 0x8d, 0xd9};

static void lvgl_start(const board_t *b)
{
    const lvgl_port_cfg_t cfg = {
        .task_priority = 4,
        .task_stack = 10 * 1024,
        .task_affinity = -1,
        .task_max_sleep_ms = 500,
        .timer_period_ms = 5,
    };
    ESP_ERROR_CHECK(lvgl_port_init(&cfg));

    const lvgl_port_display_cfg_t disp_cfg = {
        .io_handle = b->io,
        .panel_handle = b->panel,
        .buffer_size = BOARD_LCD_H_RES * 20,   // 20 lines (1.8.0, was 40): about 20 KB more free RAM (two buffers + rotation buffer), slightly slower drawing
        .double_buffer = false,   // sw_rotate draws and sends one after the other anyway (lv_refr.c FIXME): 6.9 KB DMA RAM
        .hres = BOARD_LCD_H_RES,
        .vres = BOARD_LCD_V_RES,
        .monochrome = false,
        .rotation = { .swap_xy = false, .mirror_x = false, .mirror_y = false },
        .flags = { .buff_dma = true, .sw_rotate = true },   // UI runs in landscape, rotated by LVGL (touch follows)
    };
    lv_disp_t *disp = lvgl_port_add_disp(&disp_cfg);

    if (b->touch) {
        const lvgl_port_touch_cfg_t touch_cfg = { .disp = disp, .handle = b->touch };
        lvgl_port_add_touch(&touch_cfg);
    }
}

// Device timestamps need UTC. Without Wi-Fi/NTP the build time is the best guess (local time, CET).
static void time_from_build(void)
{
    static const char *mon = "JanFebMarAprMayJunJulAugSepOctNovDec";
    char m[4] = {0};
    struct tm t = {0};
    sscanf(__DATE__, "%3s %d %d", m, &t.tm_mday, &t.tm_year);
    sscanf(__TIME__, "%d:%d:%d", &t.tm_hour, &t.tm_min, &t.tm_sec);
    t.tm_mon = (strstr(mon, m) - mon) / 3;
    t.tm_year -= 1900;
    int64_t base = (int64_t)mktime(&t) - 3600;
    sp_set_time_base(base);
    // until NTP answers, the system clock starts at the build time (better than 1970 in the log)
    struct timeval tv = {.tv_sec = (time_t)base};
    settimeofday(&tv, NULL);
}

static void log_rx(const radio_frame_t *f)
{
    printf("F %lld %u %d %u ", f->t_us / 1000, f->channel, f->rssi, f->lqi);
    for (int i = 0; i < f->len; i++) printf("%02x", f->data[i]);
    printf("\n");
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    store2_init();   // second NVS area (since 1.7.0) behind the photos; the modules fall back to defaults without it

    board_t board;
    ESP_ERROR_CHECK(board_init(&board));
    lvgl_start(&board);

    const gpio_config_t boot = {
        .pin_bit_mask = 1ULL << BOARD_PIN_BOOT,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&boot);

#if CONFIG_APP_MODE_HUB
    uint8_t addr[8];
#if CONFIG_APP_USE_CATFEEDER_ADDR
    memcpy(addr, CATFEEDER_ADDR, 8);
#else
    uint8_t eui[8];
    esp_read_mac(eui, ESP_MAC_IEEE802154);
    for (int i = 0; i < 8; i++) addr[i] = eui[7 - i];   // big-endian EUI -> on-air order
#endif
    time_from_build();
    memwatch_start();                // when was RAM lowest, and what ran then (/api/storage)
    settings_init();
    catlog_init();                   // persistent history, read before the hub refills its view
    catinfo_init();                  // name/photo of the animals (NVS + 'photo' partition, pet1..3 behind it)
    pets_init();                     // species, weight, food per feeder
    health_init();                   // extras, medication plans, litter days (nvs2)
    hub_init(ui_hub_event);          // before the UI: its refresh timer reads hub state (mutex)
    hub_set_learn_cb(pets_learn_chip);   // "Chip anlernen" on the display: animal 1
    if (lvgl_port_lock(0)) {
        ui_hub_init();   // sets the backlight itself (user brightness, dark at night); 80 % here stuck after a reboot
        lvgl_port_unlock();
    }
    storage_start();                 // SD card: firmware file is installed first, then the history archive
    net_start();
    ota_start();                     // a freshly updated version confirms itself once Wi-Fi is up
    if (net_app_on()) web_start();
    guard_start();   // since 1.10.0: restarts a hanging web server, sends the fill targets   // app switched off on the display: no Wi-Fi, so no web server (~7 KB RAM)
    console_start();                 // setup over USB: wifi / cat / status
    // setup window: Wi-Fi only (SoftAP clients cannot join while 802.15.4 listens)
    net_setup_wait();
    radio_start(CONFIG_APP_CHANNEL, SP_PAN, addr, false);
    ESP_LOGI(TAG, "hub running, addr %02x%02x%02x%02x%02x%02x%02x%02x",
             addr[7], addr[6], addr[5], addr[4], addr[3], addr[2], addr[1], addr[0]);
#else
    if (lvgl_port_lock(0)) {
        ui_sniffer_init();
        lvgl_port_unlock();
    }
    board_set_backlight(80);
    const uint8_t none[8] = {0};
    radio_start(CONFIG_APP_CHANNEL, SP_PAN, none, true);
    ESP_LOGI(TAG, "sniffer running");
#endif

    // The radio loop must win against the UI (eye rendering, LVGL prio 4) and the web server (5):
    // feeder frames have to be answered in time. It blocks in radio_next(), so it never hogs the CPU.
    vTaskPrioritySet(NULL, 6);

    int last_btn = 1;
    uint32_t last_dropped = 0;
    int64_t last_tick = 0;
    radio_frame_t f;
    // since 1.8.0: the radio loop is watched. If it stops for 20 s (a lock that is never released, a loop that never
    // ends), the task watchdog restarts the board instead of leaving it hanging; /api/storage "reset" tells why.
    esp_task_wdt_add(NULL);
    while (true) {
        esp_task_wdt_reset();
        if (radio_next(&f, 20)) {
            mac_hdr_t h = mac_parse(f.data, f.len);
            log_rx(&f);
#if CONFIG_APP_MODE_HUB
            hub_handle_frame(&f, &h);
#else
            ui_sniffer_add_frame(&f, &h);
#endif
        }

        int64_t now = esp_timer_get_time();
        if (now - last_tick > 50000) {
            last_tick = now;
#if CONFIG_APP_MODE_HUB
            hub_tick();
#endif
            uint32_t d = radio_dropped();
            if (d != last_dropped) {
                printf("W dropped %lu\n", (unsigned long)d);
                last_dropped = d;
            }
        }

        int btn = gpio_get_level(BOARD_PIN_BOOT);
        if (last_btn == 1 && btn == 0) {
#if CONFIG_APP_MODE_HUB
            hub_pairing_open(120);          // BOOT button = pairing, also works without touch
#else
            ui_sniffer_toggle_pause();
#endif
        }
        last_btn = btn;
    }
}
