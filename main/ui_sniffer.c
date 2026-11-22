// Portrait 172x320 UI: status header (tap = next channel) and a live frame list.
#include "ui_sniffer.h"

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "lvgl.h"

#define SUREPET_PAN   0x3421
#define LINES         34          // fits 320 px minus header with unscii_8
#define LINE_CHARS    48          // incl. recolor markup

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static char s_lines[LINES][LINE_CHARS];
static int s_head;                // next slot to write
static int s_count;
static uint32_t s_total, s_surepet;
static int8_t s_last_rssi;
static bool s_dirty = true, s_paused;

static lv_obj_t *s_lbl_status, *s_lbl_stats, *s_lbl_list;

static const char *type_name(uint8_t t, const char **color)
{
    switch (t) {
    case 0x01: *color = "40e070"; return "DATA";
    case 0x02: *color = "50a0ff"; return "ACK ";
    case 0x08: *color = "808080"; return "BCN ";
    case 0x09: *color = "ffd040"; return "MORE";
    case 0x0a: *color = "808080"; return "END ";
    case 0x13: *color = "ff60ff"; return "STRT";
    case 0x14: *color = "ff60ff"; return "STAK";
    default:   *color = "ffffff"; return "?   ";
    }
}

void ui_sniffer_add_frame(const radio_frame_t *f, const mac_hdr_t *h)
{
    char line[LINE_CHARS];
    uint32_t secs = (uint32_t)(f->t_us / 1000000) % 10000;
    const uint8_t *pl = h->ok && h->hdr_len < f->len ? &f->data[h->hdr_len] : NULL;
    uint8_t pl_len = pl ? f->len - h->hdr_len : 0;

    // SurePet: PAN 0x3421, or (PAN may differ per hub) the encrypted DATA header signature
    // 01 <seq> <dir> 58 <?> 7e  — byte 5 travels XOR'ed with key byte 0x12
    bool sig = pl && pl_len > 6 && pl[0] == 0x01 && pl[3] == 0x58 && (pl[5] ^ 0x12) == 0x7e;
    bool surepet = (h->ok && (h->dst_pan == SUREPET_PAN || h->src_pan == SUREPET_PAN)) || sig;

    if (!surepet) {
        taskENTER_CRITICAL(&s_lock);
        s_total++;
        s_dirty = true;
        taskEXIT_CRITICAL(&s_lock);
        return;
    }

    const char *color;
    const char *name = type_name(pl ? pl[0] : 0xff, &color);
    if (pl && pl[0] == 0x01) {
        // direction byte travels in clear: 2a feeder->hub, 2d hub->feeder
        name = pl[2] == 0x2d ? "HUB>" : pl[2] == 0x2a ? "DEV>" : "DATA";
        if (pl[2] == 0x2d) color = "ffa040";
    }
    snprintf(line, sizeof line, "#%s %04lu %02x%02x %02x %s %3u#",
             color, (unsigned long)secs, h->src[1], h->src[0], pl ? pl[0] : 0, name, pl_len);

    taskENTER_CRITICAL(&s_lock);
    s_total++;
    s_surepet++;
    s_last_rssi = f->rssi;
    if (!s_paused) {
        strcpy(s_lines[s_head], line);
        s_head = (s_head + 1) % LINES;
        if (s_count < LINES) s_count++;
    }
    s_dirty = true;
    taskEXIT_CRITICAL(&s_lock);
}

bool ui_sniffer_paused(void) { return s_paused; }

void ui_sniffer_toggle_pause(void)
{
    taskENTER_CRITICAL(&s_lock);
    s_paused = !s_paused;
    s_dirty = true;
    taskEXIT_CRITICAL(&s_lock);
}

static void refresh_cb(lv_timer_t *t)
{
    static char buf[LINES * LINE_CHARS];
    static char stats[64];
    uint32_t total, sp;
    int8_t rssi;
    bool paused;

    taskENTER_CRITICAL(&s_lock);
    if (!s_dirty) { taskEXIT_CRITICAL(&s_lock); return; }
    s_dirty = false;
    // newest line on top
    buf[0] = 0;
    size_t pos = 0;
    for (int i = 0; i < s_count; i++) {
        int idx = (s_head - 1 - i + LINES) % LINES;
        pos += snprintf(buf + pos, sizeof buf - pos, "%s\n", s_lines[idx]);
    }
    total = s_total; sp = s_surepet; rssi = s_last_rssi; paused = s_paused;
    taskEXIT_CRITICAL(&s_lock);

    lv_label_set_text_static(s_lbl_list, buf);
    lv_label_set_text_fmt(s_lbl_status, "CH %u  PAN %04X%s", radio_get_channel(), SUREPET_PAN,
                          paused ? "  #ffd040 PAUSE#" : "");
    snprintf(stats, sizeof stats, "SP %lu  andere %lu",
             (unsigned long)sp, (unsigned long)(total - sp));
    (void)rssi;
    lv_label_set_text(s_lbl_stats, stats);
}

static void header_clicked(lv_event_t *e)
{
    uint8_t ch = radio_get_channel() + 1;
    if (ch > 26) ch = 11;
    radio_set_channel(ch);
    taskENTER_CRITICAL(&s_lock);
    s_dirty = true;
    taskEXIT_CRITICAL(&s_lock);
}

void ui_sniffer_init(void)
{
    lv_obj_t *scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x000000), 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *hdr = lv_obj_create(scr);
    lv_obj_set_size(hdr, LV_PCT(100), 50);
    lv_obj_align(hdr, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_bg_color(hdr, lv_color_hex(0x14202c), 0);
    lv_obj_set_style_border_width(hdr, 0, 0);
    lv_obj_set_style_radius(hdr, 0, 0);
    lv_obj_set_style_pad_all(hdr, 4, 0);
    lv_obj_clear_flag(hdr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(hdr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(hdr, header_clicked, LV_EVENT_CLICKED, NULL);

    lv_obj_t *title = lv_label_create(hdr);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0x7fd8ff), 0);
    lv_label_set_text(title, "SurePet Sniffer");
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 0);

    s_lbl_status = lv_label_create(hdr);
    lv_label_set_recolor(s_lbl_status, true);
    lv_obj_set_style_text_font(s_lbl_status, &lv_font_unscii_8, 0);
    lv_obj_set_style_text_color(s_lbl_status, lv_color_hex(0xffffff), 0);
    lv_obj_align(s_lbl_status, LV_ALIGN_TOP_LEFT, 0, 20);

    s_lbl_stats = lv_label_create(hdr);
    lv_obj_set_style_text_font(s_lbl_stats, &lv_font_unscii_8, 0);
    lv_obj_set_style_text_color(s_lbl_stats, lv_color_hex(0x90a0b0), 0);
    lv_obj_align(s_lbl_stats, LV_ALIGN_TOP_LEFT, 0, 32);
    lv_label_set_long_mode(s_lbl_stats, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(s_lbl_stats, LV_PCT(100));

    s_lbl_list = lv_label_create(scr);
    lv_label_set_recolor(s_lbl_list, true);
    lv_label_set_long_mode(s_lbl_list, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_font(s_lbl_list, &lv_font_unscii_8, 0);
    lv_obj_set_style_text_color(s_lbl_list, lv_color_hex(0xffffff), 0);
    lv_obj_set_style_text_line_space(s_lbl_list, 0, 0);
    lv_obj_set_size(s_lbl_list, LV_PCT(100), 320 - 54);
    lv_obj_align(s_lbl_list, LV_ALIGN_TOP_LEFT, 2, 54);
    lv_label_set_text_static(s_lbl_list, "");

    lv_timer_create(refresh_cb, 200, NULL);
}
