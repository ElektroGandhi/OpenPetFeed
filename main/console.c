#include "console.h"

#include <stdio.h>
#include <string.h>
#include "catinfo.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "net.h"

static const char *TAG = "console";

static void handle(char *line)
{
    char *f[3] = {0};
    int n = 0;
    for (char *p = line; n < 3 && p;) {
        f[n++] = p;
        p = strchr(p, '\t');
        if (p) *p++ = 0;
    }
    if (n == 3 && !strcmp(f[0], "wifi") && f[1][0] && strlen(f[1]) <= 32 && (strlen(f[2]) < 64 || (strlen(f[2]) == 64 && strspn(f[2], "0123456789abcdefABCDEF") == 64))) {
        ESP_LOGI(TAG, "Wi-Fi \"%s\" saved (password %u characters), restarting", f[1], (unsigned)strlen(f[2]));
        net_save_and_restart(f[1], f[2]);
    } else if (n == 2 && !strcmp(f[0], "cat")) {
        bool ok = catinfo_set_name(0, f[1]);   // animal of feeder 1
        ESP_LOGI(TAG, "cat name \"%s\" %s", f[1], ok ? "saved" : "NOT saved");
    } else if (n == 1 && !strcmp(f[0], "status")) {
        static const char *st[] = {"off", "setup", "connecting", "connected"};
        ESP_LOGI(TAG, "wifi %s, ssid \"%s\", ip %s, heap free %u (min %u, largest %u)", st[net_state()], net_ssid(), net_ip(),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
    } else if (line[0]) {
        ESP_LOGW(TAG, "unknown command");
    }
}

static void console_task(void *arg)
{
    static char line[160];
    size_t len = 0;
    while (true) {
        uint8_t c;
        if (usb_serial_jtag_read_bytes(&c, 1, portMAX_DELAY) != 1) continue;
        if (c == '\r') continue;
        if (c == '\n') {
            line[len] = 0;
            handle(line);
            memset(line, 0, sizeof line);   // do not keep a password around
            len = 0;
        } else if (len < sizeof line - 1) {
            line[len++] = (char)c;
        }
    }
}

void console_start(void)
{
    usb_serial_jtag_driver_config_t cfg = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    if (usb_serial_jtag_driver_install(&cfg) != ESP_OK) {
        ESP_LOGW(TAG, "USB serial driver not installed, no console");
        return;
    }
    usb_serial_jtag_vfs_use_driver();
    xTaskCreate(console_task, "console", 3072, NULL, 2, NULL);
}
