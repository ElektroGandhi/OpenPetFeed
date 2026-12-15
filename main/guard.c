#include "guard.h"
#include <stdio.h>
#include <string.h>
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "fill.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "memwatch.h"
#include "net.h"

static const char *TAG = "guard";
#define MAGIC 0x47554152u   // "GUAR"
RTC_NOINIT_ATTR static uint32_t s_magic;
RTC_NOINIT_ATTR static char s_why[64];
static char s_note[64];   // copy of the reason of the last restart (empty = not the guard)

const char *guard_reset_note(void) { return s_note; }

static void restart(const char *why)
{
    ESP_LOGE(TAG, "restart: %s", why);
    snprintf(s_why, sizeof s_why, "%s", why);
    s_magic = MAGIC;
    vTaskDelay(pdMS_TO_TICKS(200));   // let the log line out
    esp_restart();
}

// one small GET over 127.0.0.1: true = the server answered with a status line within 10 s
static bool probe(void)
{
    const int s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s < 0) return true;   // no socket free: not the server's fault, try again later
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(80), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    const struct timeval tv = {.tv_sec = 10};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    bool ok = false;
    if (connect(s, (struct sockaddr *)&a, sizeof a) == 0) {
        static const char q[] = "GET /manifest.webmanifest HTTP/1.0\r\n\r\n";
        char r[16] = {0};
        ok = send(s, q, sizeof q - 1, 0) == (int)sizeof q - 1 && recv(s, r, sizeof r - 1, 0) >= 12 && !strncmp(r, "HTTP/1.", 7);
    }
    close(s);
    return ok;
}

static void task(void *arg)
{
    (void)arg;
    int fails = 0, n = 0;
    while (true) {
        vTaskDelay(pdMS_TO_TICKS(15000));
        n++;
        if (net_app_on()) {
            char uri[32];
            int64_t since;
            if (memwatch_web_busy(uri, sizeof uri, &since)) {
                const bool slow = !strncmp(uri, "/api/update", 11) || strstr(uri, "photo");   // uploads over Wi-Fi
                const int64_t s = (esp_timer_get_time() - since) / 1000000;
                if (s > (slow ? 600 : 90)) {
                    char why[64];
                    snprintf(why, sizeof why, "Web hing %llds bei %s", (long long)s, uri);
                    restart(why);
                }
                fails = 0;   // a request is running: the probe would only wait for it
            } else if (n % 4 == 0) {   // once a minute
                fails = probe() ? 0 : fails + 1;
                if (fails) ESP_LOGW(TAG, "web probe failed (%d of 3)", fails);
                if (fails >= 3) restart("Webserver antwortete nicht");
            }
        }
        if (n % 4 == 0) fill_tick();
        if (n % 40 == 0 && net_state() == NET_CONNECTED) net_mdns_announce();   // every 10 min (see net.c)
    }
}

void guard_start(void)
{
    if (s_magic == MAGIC && esp_reset_reason() == ESP_RST_SW) snprintf(s_note, sizeof s_note, "%s", s_why);
    s_magic = 0;
    xTaskCreate(task, "guard", 3584, NULL, 2, NULL);
}
