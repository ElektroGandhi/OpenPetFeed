#include "fill.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "hub.h"
#include "kcal.h"
#include "pets.h"
#include "settings.h"
#include "store2.h"

static const char *TAG = "fill";

static void key(char k[4], int dev) { k[0] = 'f'; k[1] = 'l'; k[2] = (char)('0' + dev); k[3] = 0; }

void fill_cfg_get(int dev, fill_cfg_t *out)
{
    out->on = false;
    out->can_g = 70;
    if (dev < 0 || dev >= PETS_FEEDERS) return;
    char k[4];
    key(k, dev);
    uint8_t b[3];
    size_t n = sizeof b;
    if (store2_get(k, b, &n) && n == sizeof b) {
        out->on = b[0] == 1;
        const uint16_t c = (uint16_t)(b[1] | b[2] << 8);
        if (c >= FILL_CAN_MIN && c <= FILL_CAN_MAX) out->can_g = c;
    }
}

bool fill_cfg_set(int dev, const fill_cfg_t *in)
{
    if (dev < 0 || dev >= PETS_FEEDERS || in->can_g < FILL_CAN_MIN || in->can_g > FILL_CAN_MAX) return false;
    char k[4];
    key(k, dev);
    const uint8_t b[3] = {in->on ? 1 : 0, (uint8_t)(in->can_g & 0xff), (uint8_t)(in->can_g >> 8)};
    return store2_set(k, b, sizeof b);
}

bool fill_plan(int dev, fill_plan_t *out)
{
    memset(out, 0, sizeof *out);
    out->pet = out->wet_bowl = -1;
    hub_dev_info_t d;
    if (!hub_get_dev(dev, &d)) { out->why = "Napf nicht gekoppelt"; return false; }
    if (d.bowls == 1) { out->why = "nur mit zwei Schalen (Nass und Trocken)"; return false; }
    settings_t s;
    settings_get(&s);
    if (s.wet[0] == s.wet[1]) { out->why = "eine Schale als Nassfutter markieren, die andere als Trocken"; return false; }
    out->wet_bowl = s.wet[0] ? 0 : 1;
    pets_summary_t sum;
    pets_summary(&sum);
    const uint8_t m = sum.dev[dev].pets;
    if (!m) { out->why = "noch kein Tier an diesem Napf gesehen"; return false; }
    if (m & (m - 1)) { out->why = "mehrere Tiere fressen hier"; return false; }
    for (int i = 0; i < PETS_MAX; i++) if (m >> i & 1) out->pet = (int8_t)i;
    out->goal = (uint16_t)pets_goal(out->pet);
    if (!out->goal) { out->why = "kein Tagesziel (Gewicht eintragen)"; return false; }
    fill_cfg_t c;
    fill_cfg_get(dev, &c);
    const uint32_t now = (uint32_t)time(NULL);
    const uint16_t kw = pets_food_kcal10(dev, out->wet_bowl, now), kd = pets_food_kcal10(dev, !out->wet_bowl, now);
    if (!kcal_fill_split(out->goal, c.can_g, kw, kd, &out->wet_g, &out->wet_kcal, &out->dry_g, &out->dry_kcal)) {
        out->why = "Futter beider Schalen eintragen (kcal)";
        return false;
    }
    out->eaten_kcal10 = sum.pet[out->pet].kcal10;
    kcal_fill_now(out->goal, out->eaten_kcal10, c.can_g, sum.dev[dev].bowl10[out->wet_bowl], kw, kd, &out->wet_now, &out->dry_now);
    return true;
}

static uint16_t s_show[PETS_FEEDERS][2];   // the day's plan per bowl, for display and app (since 1.10.6)
static volatile bool s_show_on[PETS_FEEDERS];

bool fill_shown(int dev, float *target_l, float *target_r)
{
    if (dev < 0 || dev >= PETS_FEEDERS || !s_show_on[dev]) return false;
    *target_l = s_show[dev][0];
    *target_r = s_show[dev][1];
    return true;
}

void fill_tick(void)
{
    static uint16_t sent[PETS_FEEDERS][2];
    static int64_t at[PETS_FEEDERS];
    const int64_t now = esp_timer_get_time();
    for (int dev = 0; dev < PETS_FEEDERS; dev++) {
        fill_cfg_t c;
        fill_cfg_get(dev, &c);
        if (!c.on) { at[dev] = 0; s_show_on[dev] = false; continue; }
        fill_plan_t p;
        if (!fill_plan(dev, &p)) { s_show_on[dev] = false; continue; }
        s_show[dev][p.wet_bowl] = p.wet_g;
        s_show[dev][!p.wet_bowl] = p.dry_g;
        s_show_on[dev] = true;
        uint16_t t[2];
        t[p.wet_bowl] = p.wet_now;   // since 1.10.5: what should be in the bowl now, not the whole day
        t[!p.wet_bowl] = p.dry_now;
        // send on a change of 2 g or more (or to 0), else every 6 h again (the feeder may have lost it)
        const bool same = abs((int)t[0] - (int)sent[dev][0]) < 2 && abs((int)t[1] - (int)sent[dev][1]) < 2 &&
                          !((t[0] == 0) != (sent[dev][0] == 0)) && !((t[1] == 0) != (sent[dev][1] == 0));
        if (at[dev] && same && now - at[dev] < 6LL * 3600 * 1000000) continue;
        const bool ok = hub_cmd_target(dev, 0, t[0]) && hub_cmd_target(dev, 1, t[1]);
        ESP_LOGI(TAG, "feeder %d: targets %u g / %u g (goal %u kcal): %s", dev + 1, t[0], t[1], p.goal, ok ? "sent" : "failed");
        if (ok) { sent[dev][0] = t[0]; sent[dev][1] = t[1]; at[dev] = now; }
    }
}
