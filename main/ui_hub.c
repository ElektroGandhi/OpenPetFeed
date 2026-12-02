// OpenCatFeed — touch UI for the local SurePet hub, landscape (the display sits behind the
// sunglasses of a cat-shaped case).
// Pages (swipe left/right): 0 Napf  1 Bedienung (Tara, Ziel)  2 Verlauf  3 Hub
// Page 0 with the lid closed shows two cat eyes, one per bowl, each as far open as its bowl is
// full (relative to the target weight, or to the last refill when no target is set).
// Locked by default (since 1.4.0): swiping on the eyes switches between the feeders (the animal's name is shown
// for a moment); holding a finger on the display for 5 s opens the pages (a countdown appears after 1 s).
// 15 s without touch bring the eyes back and lock again. All pages show the selected feeder.
#include "ui_hub.h"

#include <stdio.h>
#include <string.h>
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "hub.h"
#include "lvgl.h"
#include "radio.h"
#include "net.h"
#include "nvs.h"
#include "board.h"
#include "settings.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "esp_app_desc.h"
#include "eye_draw.h"
#include "catinfo.h"
#include "catlog.h"
#include "pets.h"
#include <math.h>
#include <stdlib.h>

// ---------------------------------------------------------------- palette
#define C_BG       0x0b0f14
#define C_CARD     0x151c24
#define C_LINE     0x243040
#define C_TEXT     0xe8eef4
#define C_MUTED    0x7b8a9a
#define C_ACCENT   0x2ed3b7      // teal
#define C_WARM     0xffa94d      // orange
#define C_OK       0x5ad06c
#define C_BAD      0xff6b6b
#define C_WARN     0xffd166      // yellow: waiting for a confirmation (tara, pairing)
#define C_BTN      0x2c3a4c      // neutral button
// Colours of the two bowls, everywhere (display, eyes, web app): left teal/green, right orange/amber
#define C_LEFT     C_ACCENT
#define C_RIGHT    C_WARM

#define TARGET_MAX 500   // grams, same limit as the web API and Home Assistant
#define TARA_IDLE  LV_SYMBOL_REFRESH "\nTara"
#define TARA_ASK   "Napf leer?\nNochmal\ntippen"


#define W 320
#define H 172
#define HDR 26          // header height
#define TV_H (H - HDR - 12)

// ---------------------------------------------------------------- state shared with hub task
#define EVLINES 8
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static char s_ev[EVLINES][64];
static int s_ev_head, s_ev_count;
static char s_toast[48];
static bool s_toast_new;

// ---------------------------------------------------------------- widgets
static lv_obj_t *s_tv;
static lv_obj_t *s_dot_status;
static lv_obj_t *s_card_r;
static lv_obj_t *s_lbl_l, *s_lbl_r, *s_lbl_tl, *s_lbl_tr, *s_bar_l, *s_bar_r;
static lv_obj_t *s_chip_lid, *s_lbl_lid;
static lv_obj_t *s_btn_tara, *s_lbl_tara;
static lv_obj_t *s_knob, *s_lbl_knob, *s_seg_l, *s_seg_r, *s_btn_send;
static lv_obj_t *s_lbl_total, *s_lbl_total_cap, *s_list_hist;
static lv_obj_t *s_btn_pair, *s_lbl_pair, *s_lbl_devs, *s_lbl_radio, *s_lbl_net;
static lv_obj_t *s_lbl_devs_setup, *s_lbl_setup_pw, *s_lbl_setup_ip;
static lv_obj_t *s_toast_obj, *s_toast_lbl;
#define NPAGES 6   // eyes/bowls, tara/target, history, statistics, today (all animals), hub
static lv_obj_t *s_dots[NPAGES];
static lv_obj_t *s_hdr, *s_page0, *s_btn_rot;

// ---------------------------------------------------------------- eyes behind sunglasses
#define LENS_W EYED_W  // canvas per lens (eye_draw.h)
#define LENS_H EYED_H
// Placement behind the glasses of the cat case: eye centres EYE_SPACING px left/right of the centre.
// The visible LCD area sits ~1.25 mm (~12 px) off-centre towards the USB-C end of the module, so the
// pair is shifted by EYE_CASE_SHIFT px away from that end to look centred in the frame. The sign
// follows the rotation (the USB-C end is left or right depending on how the module sits in the case).
#define EYE_SPACING 84
#define EYE_CASE_SHIFT 8
#define HAPPY_MS 3000      // content "^ ^" after a meal
#define HUB_TILE 5         // page with pairing and Wi-Fi
#define TODAY_TILE 4       // all animals today (since 1.5.0)
#define IDLE_MS 15000      // normal view returns to the eyes after this long without touch
#define TINT_NORMAL  90    // how dark the glasses are (0..250)
#define TINT_EXCITED 60    // cat is eating: the glasses get lighter

typedef eyed_pal_t eye_pal_t;

typedef struct {
    lv_obj_t *cv;
    lv_color_t *buf;
    eye_pal_t pal;
    const eye_pal_t *borrow;   // empty wet-food bowl: looks like the other eye
    float cur, goal;   // openness 0 closed .. 1 fully open
    int happy;         // 0..256 content "^" arc
    int tint, tint_goal;
    int pw, ph, pdx, eoy;   // pupil half width/height, pupil x offset, eye y offset
    bool dirty;        // needs a redraw
    bool anim;         // redraw for the fidget animation
} eye_t;

static lv_obj_t *s_eyes, *s_eye_dot, *s_night;
static bool s_eyes_ok, s_excited, s_dark;
static eye_t s_eye[2];
static int s_next_eye;           // eye to render first in the next animation tick
static int64_t s_wake_until;
static bool s_peek;              // tapped: normal view until 15 s without touch
static int64_t s_blink_at, s_blink_end;
static int64_t s_happy_until;     // content "^ ^" after a meal
static bool s_was_cat_in;
static float s_meal_start_g;
static bool s_scrolling;
static uint8_t s_rot;            // 0 = 90 degrees, 1 = 270 degrees (case mounted the other way)

static int64_t s_tara_armed_until;
static int64_t s_tara_sent_at;       // 0 = no tara in flight
static bool s_tara_acked;            // set from the hub task when the feeder confirms
static uint8_t s_target_bowl;       // 0 left, 1 right
static int s_hist_shown = -1;
static int s_sel;                    // selected feeder (hub index): eyes and all pages show this one

// ---------------------------------------------------------------- lock (hold 5 s to open the pages)
#define LOCK_HOLD_MS  5000
#define LOCK_SHOW_MS  1000           // countdown appears after this long
#define SWIPE_MIN_PX  40
static lv_obj_t *s_lock_ov, *s_lock_lbl;
static bool s_unlocked;
static int64_t s_press_at;           // 0 = not pressed
static lv_point_t s_press_pt;
static bool s_press_moved;

// ---------------------------------------------------------------- helpers
static lv_obj_t *card(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_set_pos(c, x, y);
    lv_obj_set_size(c, w, h);
    lv_obj_set_style_bg_color(c, lv_color_hex(C_CARD), 0);
    lv_obj_set_style_border_color(c, lv_color_hex(C_LINE), 0);
    lv_obj_set_style_border_width(c, 1, 0);
    lv_obj_set_style_radius(c, 14, 0);
    lv_obj_set_style_pad_all(c, 6, 0);
    lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    return c;
}

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *txt)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, txt);
    return l;
}

static lv_obj_t *button(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color, const char *txt, lv_obj_t **lbl_out)
{
    const lv_font_t *font = h >= 36 ? &lv_font_montserrat_20 : &lv_font_montserrat_14;
    lv_obj_t *b = lv_btn_create(parent);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_bg_color(b, lv_color_hex(color), 0);
    lv_obj_set_style_radius(b, 14, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_pad_hor(b, 4, 0);
    lv_obj_t *l = label(b, font, C_BG, txt);
    lv_obj_center(l);
    if (lbl_out) *lbl_out = l;
    return b;
}

static lv_obj_t *bar(lv_obj_t *parent, uint32_t color)
{
    lv_obj_t *b = lv_bar_create(parent);
    lv_obj_set_size(b, LV_PCT(100), 10);
    lv_bar_set_range(b, 0, 100);
    lv_obj_set_style_bg_color(b, lv_color_hex(C_LINE), LV_PART_MAIN);
    lv_obj_set_style_bg_color(b, lv_color_hex(color), LV_PART_INDICATOR);
    lv_obj_set_style_radius(b, 5, LV_PART_MAIN);
    lv_obj_set_style_radius(b, 5, LV_PART_INDICATOR);
    return b;
}

static lv_timer_t *s_toast_timer;

static void toast_hide(lv_timer_t *t)
{
    lv_obj_add_flag(s_toast_obj, LV_OBJ_FLAG_HIDDEN);
    lv_timer_pause(t);
}

// Plain show/hide with a one-shot timer: overlapping fade animations used to keep a new
// toast invisible when it arrived while the previous one was still fading out.
static void toast(const char *txt)
{
    lv_label_set_text(s_toast_lbl, txt);
    lv_obj_clear_flag(s_toast_obj, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_toast_obj);
    if (!s_toast_timer) {
        s_toast_timer = lv_timer_create(toast_hide, 2500, NULL);
        lv_timer_set_repeat_count(s_toast_timer, -1);
    }
    lv_timer_reset(s_toast_timer);
    lv_timer_resume(s_toast_timer);
}

static void fmt_ago(char *buf, size_t n, int64_t t_us)
{
    if (!t_us) { snprintf(buf, n, "-"); return; }
    int64_t s = (esp_timer_get_time() - t_us) / 1000000;
    if (s < 60) snprintf(buf, n, "gerade eben");
    else if (s < 3600) snprintf(buf, n, "vor %d min", (int)(s / 60));
    else if (s < 48 * 3600) snprintf(buf, n, "vor %d h", (int)(s / 3600));
    else snprintf(buf, n, "vor %d Tagen", (int)(s / 86400));
}

// ---------------------------------------------------------------- events
// Commands are only offered once the feeder's frames can be decrypted: the hub has to
// encrypt commands with the same key, so before that they could not reach the feeder.
static bool commands_ready(void)
{
    hub_dev_info_t d;
    if (!hub_get_dev(s_sel, &d)) {
        toast("Kein Napf gekoppelt");
        return false;
    }
    if (!d.decoded) {
        toast("Erst Klappe auf/zu");
        return false;
    }
    return true;
}

static void on_tara(lv_event_t *e)
{
    if (s_tara_sent_at) return;              // already in flight
    if (!commands_ready()) return;
    int64_t now = esp_timer_get_time();
    if (now < s_tara_armed_until) {           // second tap within 3 s: send
        s_tara_armed_until = 0;
        if (hub_cmd_zero(s_sel, 3)) {
            s_tara_sent_at = now;            // progress shown by refresh_tara()
            s_tara_acked = false;
        } else {
            toast("Kein Napf gekoppelt");
            lv_label_set_text(s_lbl_tara, TARA_IDLE);
        }
    } else {                                  // first tap: arm
        s_tara_armed_until = now + 3000000;
        lv_label_set_text(s_lbl_tara, TARA_ASK);
        lv_obj_set_style_bg_color(s_btn_tara, lv_color_hex(C_WARN), 0);
        lv_obj_set_style_text_color(s_lbl_tara, lv_color_hex(C_BG), 0);
    }
}

static void knob_changed(lv_event_t *e)
{
    lv_label_set_text_fmt(s_lbl_knob, "%d", (int)lv_arc_get_value(s_knob));
}

static void on_step(lv_event_t *e)
{
    int dir = (int)(intptr_t)lv_event_get_user_data(e);
    int step = lv_event_get_code(e) == LV_EVENT_LONG_PRESSED_REPEAT ? 5 : 1;
    int v = lv_arc_get_value(s_knob) + dir * step;
    if (v < 0) v = 0;
    if (v > TARGET_MAX) v = TARGET_MAX;
    lv_arc_set_value(s_knob, v);
    knob_changed(NULL);
}

static void seg_update(void)
{
    lv_obj_set_style_bg_color(s_seg_l, lv_color_hex(s_target_bowl == 0 ? C_LEFT : C_BTN), 0);
    lv_obj_set_style_bg_color(s_seg_r, lv_color_hex(s_target_bowl == 1 ? C_RIGHT : C_BTN), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(s_seg_l, 0), lv_color_hex(s_target_bowl == 0 ? C_BG : C_TEXT), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(s_seg_r, 0), lv_color_hex(s_target_bowl == 1 ? C_BG : C_TEXT), 0);
    lv_obj_set_style_bg_color(s_btn_send, lv_color_hex(s_target_bowl ? C_RIGHT : C_LEFT), 0);
    hub_dev_info_t d;
    if (hub_get_dev(s_sel, &d)) {
        float t = s_target_bowl ? d.target_r : d.target_l;
        if (t > 0) {
            lv_arc_set_value(s_knob, (int)(t + 0.5f));
            knob_changed(NULL);
        } else {
            lv_label_set_text(s_lbl_knob, "--");   // no target: -/+ starts from the last value
        }
    }
}

static void on_seg(lv_event_t *e)
{
    s_target_bowl = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    seg_update();
}

static void on_send_target(lv_event_t *e)
{
    if (!commands_ready()) return;
    int g = lv_arc_get_value(s_knob);
    if (hub_cmd_target(s_sel, s_target_bowl, (float)g)) {
        char b[40];
        snprintf(b, sizeof b, "Ziel %s: %d g", s_target_bowl ? "rechts" : "links", g);
        toast(b);
    } else {
        toast("Kein Napf gekoppelt");
    }
}

// Remove the target of the selected bowl (target 0): the eye then measures against the last
// refill. Two taps within 3 s, like the tara, so it cannot happen by accident.
static lv_obj_t *s_btn_notarget, *s_lbl_notarget;
static int64_t s_notarget_armed_until;

static void on_no_target(lv_event_t *e)
{
    if (!commands_ready()) return;
    int64_t now = esp_timer_get_time();
    if (now < s_notarget_armed_until) {
        s_notarget_armed_until = 0;
        lv_label_set_text(s_lbl_notarget, "Ohne Ziel");
        lv_obj_set_style_bg_color(s_btn_notarget, lv_color_hex(C_BTN), 0);
        lv_obj_set_style_text_color(s_lbl_notarget, lv_color_hex(C_TEXT), 0);
        lv_obj_set_style_text_color(s_lbl_notarget, lv_color_hex(C_TEXT), 0);
        if (hub_cmd_target(s_sel, s_target_bowl, 0)) {
            toast(s_target_bowl ? "Ziel rechts entfernt" : "Ziel links entfernt");
            seg_update();
        }
        else toast("Kein Napf gekoppelt");
    } else {
        s_notarget_armed_until = now + 3000000;
        lv_label_set_text(s_lbl_notarget, "Sicher?");
        lv_obj_set_style_bg_color(s_btn_notarget, lv_color_hex(C_WARN), 0);
        lv_obj_set_style_text_color(s_lbl_notarget, lv_color_hex(C_BG), 0);
    }
}

static void on_pair(lv_event_t *e) { hub_pairing_open(120); }

static void on_forget(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_SHORT_CLICKED) {   // protect against an accidental tap
        toast("Zum Entkoppeln\nlange druecken");
        return;
    }
    hub_forget(s_sel);   // only the shown feeder; its history and the animals stay
    pets_food_clear(s_sel);
    toast("Napf entkoppelt");
}

static int current_tile(void);

static void on_tile(lv_event_t *e)
{
    int idx = current_tile();
    for (int i = 0; i < NPAGES; i++)
        lv_obj_set_style_bg_color(s_dots[i], lv_color_hex(i == idx ? C_TEXT : C_LINE), 0);
    if (idx == 1) seg_update();
}

// ---------------------------------------------------------------- pages
static void build_header(lv_obj_t *scr)
{
    s_hdr = lv_obj_create(scr);
    lv_obj_set_pos(s_hdr, 0, 0);
    lv_obj_set_size(s_hdr, W, HDR);
    lv_obj_set_style_bg_opa(s_hdr, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_hdr, 0, 0);
    lv_obj_set_style_pad_all(s_hdr, 0, 0);
    lv_obj_clear_flag(s_hdr, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *t = label(s_hdr, &lv_font_montserrat_20, C_ACCENT, "Open");
    lv_obj_set_pos(t, 8, 2);
    lv_obj_t *t2 = label(s_hdr, &lv_font_montserrat_20, C_TEXT, "CatFeed");
    lv_obj_align_to(t2, t, LV_ALIGN_OUT_RIGHT_MID, 0, 0);

    s_dot_status = lv_obj_create(s_hdr);        // green = feeder online, red = offline
    lv_obj_set_size(s_dot_status, 14, 14);
    lv_obj_set_style_radius(s_dot_status, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(s_dot_status, 0, 0);
    lv_obj_align(s_dot_status, LV_ALIGN_TOP_RIGHT, -8, 7);
}

// One bowl: caption + target on top, big weight, bar towards the target
static lv_obj_t *s_card_l, *s_cap_l;   // left card: the whole width and "Schale" with one big bowl

static lv_obj_t *bowl_card(lv_obj_t *p, int x, const char *name, uint32_t color,
                           lv_obj_t **val, lv_obj_t **target, lv_obj_t **bar_out, lv_obj_t **cap_out)
{
    lv_obj_t *c = card(p, x, 0, 151, 98);
    lv_obj_clear_flag(c, LV_OBJ_FLAG_CLICKABLE);     // taps go to the page (peek / swipe)
    lv_obj_t *cap = label(c, &lv_font_montserrat_20, color, name);
    if (cap_out) *cap_out = cap;
    lv_obj_align(cap, LV_ALIGN_TOP_LEFT, 0, -2);
    *target = label(c, &lv_font_montserrat_20, C_MUTED, "");
    lv_obj_align(*target, LV_ALIGN_TOP_RIGHT, 0, -2);
    *val = label(c, &lv_font_montserrat_40, C_TEXT, "--");
    lv_obj_align(*val, LV_ALIGN_LEFT_MID, 0, 4);
    *bar_out = bar(c, color);
    lv_obj_align(*bar_out, LV_ALIGN_BOTTOM_MID, 0, 0);
    return c;
}

static void build_page_bowl(lv_obj_t *p)
{
    s_card_l = bowl_card(p, 6, "Links", C_LEFT, &s_lbl_l, &s_lbl_tl, &s_bar_l, &s_cap_l);
    s_card_r = bowl_card(p, 163, "Rechts", C_RIGHT, &s_lbl_r, &s_lbl_tr, &s_bar_r, NULL);

    s_chip_lid = lv_obj_create(p);
    lv_obj_set_pos(s_chip_lid, 6, 102);
    lv_obj_set_size(s_chip_lid, W - 12, 32);
    lv_obj_set_style_radius(s_chip_lid, 12, 0);
    lv_obj_set_style_border_width(s_chip_lid, 0, 0);
    lv_obj_set_style_pad_all(s_chip_lid, 0, 0);
    lv_obj_clear_flag(s_chip_lid, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    s_lbl_lid = label(s_chip_lid, &lv_font_montserrat_20, C_TEXT, "Kein Napf");
    lv_obj_center(s_lbl_lid);
}

static void build_page_target(lv_obj_t *p)
{
    s_btn_tara = button(p, 6, 0, 104, TV_H, C_BTN, TARA_IDLE, &s_lbl_tara);
    lv_obj_set_style_text_color(s_lbl_tara, lv_color_hex(C_TEXT), 0);
    lv_obj_set_width(s_lbl_tara, 96);
    lv_label_set_long_mode(s_lbl_tara, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(s_lbl_tara, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(s_lbl_tara);
    lv_obj_add_event_cb(s_btn_tara, on_tara, LV_EVENT_CLICKED, NULL);

    s_seg_l = button(p, 116, 0, 97, 34, C_LEFT, "Links", NULL);
    lv_obj_add_event_cb(s_seg_l, on_seg, LV_EVENT_CLICKED, (void *)0);
    s_seg_r = button(p, 217, 0, 97, 34, C_BTN, "Rechts", NULL);
    lv_obj_add_event_cb(s_seg_r, on_seg, LV_EVENT_CLICKED, (void *)1);

    // Value only changes via -/+ (a draggable control changed by accident while swiping).
    // s_knob is kept as an invisible value holder for the existing handlers.
    s_knob = lv_arc_create(p);
    lv_obj_add_flag(s_knob, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(s_knob, LV_OBJ_FLAG_CLICKABLE);
    lv_arc_set_range(s_knob, 0, TARGET_MAX);
    lv_arc_set_value(s_knob, 50);

    lv_obj_t *minus = button(p, 116, 40, 48, 52, C_BTN, LV_SYMBOL_MINUS, NULL);
    lv_obj_set_style_text_color(lv_obj_get_child(minus, 0), lv_color_hex(C_TEXT), 0);
    lv_obj_add_event_cb(minus, on_step, LV_EVENT_CLICKED, (void *)(intptr_t)-1);
    lv_obj_add_event_cb(minus, on_step, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)-1);
    lv_obj_t *plus = button(p, 266, 40, 48, 52, C_BTN, LV_SYMBOL_PLUS, NULL);
    lv_obj_set_style_text_color(lv_obj_get_child(plus, 0), lv_color_hex(C_TEXT), 0);
    lv_obj_add_event_cb(plus, on_step, LV_EVENT_CLICKED, (void *)(intptr_t)1);
    lv_obj_add_event_cb(plus, on_step, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)1);

    // "200 g" has to fit between - and + (102 px): value large, unit small
    s_lbl_knob = label(p, &lv_font_montserrat_40, C_TEXT, "50");
    lv_obj_set_width(s_lbl_knob, 102);
    lv_obj_set_style_text_align(s_lbl_knob, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s_lbl_knob, 164, 40);
    lv_obj_t *unit = label(p, &lv_font_montserrat_14, C_MUTED, "Gramm");
    lv_obj_set_width(unit, 102);
    lv_obj_set_style_text_align(unit, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(unit, 164, 80);

    s_btn_send = button(p, 116, 98, 124, 36, C_LEFT, LV_SYMBOL_UPLOAD " Senden", NULL);
    lv_obj_add_event_cb(s_btn_send, on_send_target, LV_EVENT_CLICKED, NULL);

    s_btn_notarget = button(p, 244, 98, 70, 36, C_BTN, "Ohne Ziel", &s_lbl_notarget);   // see on_no_target
    lv_obj_set_style_text_font(s_lbl_notarget, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_lbl_notarget, lv_color_hex(C_TEXT), 0);
    lv_obj_add_event_cb(s_btn_notarget, on_no_target, LV_EVENT_CLICKED, NULL);
}

static void build_page_history(lv_obj_t *p)
{
    lv_obj_t *c = card(p, 6, 0, W - 12, 36);
    s_lbl_total = label(c, &lv_font_montserrat_20, C_TEXT, "0 g");
    lv_obj_align(s_lbl_total, LV_ALIGN_LEFT_MID, 0, 0);
    s_lbl_total_cap = label(c, &lv_font_montserrat_14, C_MUTED, "");
    lv_obj_align(s_lbl_total_cap, LV_ALIGN_RIGHT_MID, 0, 0);

    s_list_hist = lv_obj_create(p);
    lv_obj_set_pos(s_list_hist, 6, 40);
    lv_obj_set_size(s_list_hist, W - 12, TV_H - 40);
    lv_obj_set_style_bg_opa(s_list_hist, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_list_hist, 0, 0);
    lv_obj_set_style_pad_all(s_list_hist, 0, 0);
    lv_obj_set_style_pad_row(s_list_hist, 4, 0);
    lv_obj_set_flex_flow(s_list_hist, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(s_list_hist, LV_DIR_VER);
}

static void place_eyes(void);

static void apply_rotation(void)
{
    lv_disp_set_rotation(lv_disp_get_default(), s_rot ? LV_DISP_ROT_270 : LV_DISP_ROT_90);
    place_eyes();   // the case offset changes sides with the rotation
}

static void on_rotate(lv_event_t *e)
{
    s_rot ^= 1;
    nvs_handle_t h;
    if (nvs_open("ui", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u8(h, "rot", s_rot);
        nvs_commit(h);
        nvs_close(h);
    }
    apply_rotation();
}

static lv_obj_t *s_card_setup, *s_card_net;

static const char *fw_version(void) { return esp_app_get_description()->version; }

// Long press on the Wi-Fi card: restart into the setup window (the feeder radio pauses meanwhile).
// During the window a long press ends it (without new Wi-Fi data: back to the stored Wi-Fi, or none).
static void on_wifi_setup(lv_event_t *e)
{
    if (net_setup_active()) {
        toast("WLAN-Setup beendet");
        net_setup_end();
        return;
    }
    toast("WLAN-Setup startet ...");
    lv_refr_now(NULL);
    net_open_setup_and_restart();
}

// Hub page (5): a column of full-width cards, scrolls vertically
//   [setup network: name, password, address]   only during the setup window
//   [Koppeln] [rotate 180]
//   [Wi-Fi status]                               long press: setup window (see on_wifi_setup)
//   [feeder + radio diagnostics]
//   [Entkoppeln (long press)]
static void build_page_hub(lv_obj_t *p)
{
    lv_obj_set_flex_flow(p, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(p, 6, 0);
    lv_obj_set_style_pad_top(p, 0, 0);
    lv_obj_set_style_pad_row(p, 6, 0);

    s_card_setup = card(p, 0, 0, W - 12, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(s_card_setup, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_card_setup, 0, 0);
    lv_obj_set_style_border_color(s_card_setup, lv_color_hex(C_WARN), 0);
    s_lbl_devs_setup = label(s_card_setup, &lv_font_montserrat_14, C_TEXT, "");
    lv_obj_set_width(s_lbl_devs_setup, LV_PCT(100));
    lv_label_set_long_mode(s_lbl_devs_setup, LV_LABEL_LONG_WRAP);
    s_lbl_setup_pw = label(s_card_setup, &lv_font_montserrat_28, C_WARN, "");    // setup password, large
    s_lbl_setup_ip = label(s_card_setup, &lv_font_montserrat_14, C_TEXT, "dann im Browser: 192.168.4.1");
    lv_obj_set_width(s_lbl_setup_ip, LV_PCT(100));
    lv_label_set_long_mode(s_lbl_setup_ip, LV_LABEL_LONG_WRAP);

    lv_obj_t *row = lv_obj_create(p);
    lv_obj_set_size(row, W - 12, 34);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    s_btn_pair = button(row, 0, 0, 208, 34, C_ACCENT, LV_SYMBOL_WIFI " Koppeln", &s_lbl_pair);
    lv_obj_add_event_cb(s_btn_pair, on_pair, LV_EVENT_CLICKED, NULL);
    s_btn_rot = button(row, 214, 0, W - 12 - 214, 34, C_BTN, LV_SYMBOL_LOOP " 180", NULL);
    lv_obj_set_style_text_color(lv_obj_get_child(s_btn_rot, 0), lv_color_hex(C_TEXT), 0);
    lv_obj_add_event_cb(s_btn_rot, on_rotate, LV_EVENT_CLICKED, NULL);

    s_card_net = card(p, 0, 0, W - 12, LV_SIZE_CONTENT);
    s_lbl_net = label(s_card_net, &lv_font_montserrat_14, C_TEXT, "");     // Wi-Fi status
    lv_obj_set_width(s_lbl_net, LV_PCT(100));
    lv_label_set_long_mode(s_lbl_net, LV_LABEL_LONG_WRAP);
    lv_obj_add_event_cb(s_card_net, on_wifi_setup, LV_EVENT_LONG_PRESSED, NULL);
    lv_obj_add_event_cb(s_card_setup, on_wifi_setup, LV_EVENT_LONG_PRESSED, NULL);

    lv_obj_t *c = card(p, 0, 0, W - 12, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(c, 2, 0);
    s_lbl_devs = label(c, &lv_font_montserrat_14, C_TEXT, "");
    lv_obj_set_width(s_lbl_devs, LV_PCT(100));
    lv_label_set_long_mode(s_lbl_devs, LV_LABEL_LONG_WRAP);
    s_lbl_radio = label(c, &lv_font_unscii_8, C_MUTED, "");

    lv_obj_t *f = button(p, 0, 0, W - 12, 34, C_BTN, "Napf entkoppeln (lange druecken)", NULL);   // see on_forget
    lv_obj_set_style_text_color(lv_obj_get_child(f, 0), lv_color_hex(C_MUTED), 0);
    lv_obj_add_event_cb(f, on_forget, LV_EVENT_LONG_PRESSED, NULL);
    lv_obj_add_event_cb(f, on_forget, LV_EVENT_SHORT_CLICKED, NULL);
}

// ---------------------------------------------------------------- statistics (page 4)
// Lifetime numbers from the log, same formulas as the web app's "Einblicke" (main/catstats.c).
// The built-in fonts have no umlauts or "Ø", so the captions avoid them and the name is transliterated.
#define NSTAT 12
static lv_obj_t *s_stat_val[NSTAT], *s_stat_cap[2];
static lv_obj_t *s_lbl_catname, *s_img_cat, *s_lbl_catinit;
static lv_img_dsc_t s_cat_dsc;
static uint32_t s_cat_ver = UINT32_MAX;
static uint32_t s_stat_hash = UINT32_MAX;

static void build_page_stats(lv_obj_t *p)
{
    lv_obj_t *c = card(p, 6, 0, W - 12, 56);
    s_img_cat = lv_img_create(c);
    lv_img_set_size_mode(s_img_cat, LV_IMG_SIZE_MODE_REAL);
    lv_img_set_pivot(s_img_cat, 0, 0);
    lv_img_set_zoom(s_img_cat, 112);                       // 96 px -> 42 px
    lv_obj_set_pos(s_img_cat, 0, 0);
    lv_obj_add_flag(s_img_cat, LV_OBJ_FLAG_HIDDEN);
    s_lbl_catinit = label(c, &lv_font_montserrat_28, C_ACCENT, "?");   // no photo: initial
    lv_obj_set_pos(s_lbl_catinit, 10, 2);
    s_lbl_catname = label(c, &lv_font_montserrat_28, C_TEXT, "");
    lv_obj_set_pos(s_lbl_catname, 52, 2);
    lv_obj_set_width(s_lbl_catname, W - 12 - 12 - 52);
    lv_label_set_long_mode(s_lbl_catname, LV_LABEL_LONG_DOT);

    static const char *caps[NSTAT] = {"Kalorien heute", "Tagesziel", "Liebling, leer in", "Schnitt/Mahlzeit", "Max. Mahlzeit", "Min. Mahlzeit",
                                      "Mit Futtern", "Nur geschnuppert", "Gesamt gefuttert", "Klappe auf/zu",
                                      "Futterzeit Schnitt", "Rekord-Festmahl"};
    for (int i = 0; i < NSTAT; i++) {
        lv_obj_t *k = card(p, 6 + (i % 2) * 157, 62 + (i / 2) * 56, 151, 50);
        lv_obj_clear_flag(k, LV_OBJ_FLAG_CLICKABLE);
        s_stat_val[i] = label(k, &lv_font_montserrat_20, C_TEXT, "-");
        lv_obj_align(s_stat_val[i], LV_ALIGN_TOP_LEFT, 0, -3);
        lv_obj_t *cap = label(k, &lv_font_montserrat_14, C_MUTED, caps[i]);
        lv_obj_align(cap, LV_ALIGN_BOTTOM_LEFT, 0, 3);
        if (i < 2) s_stat_cap[i] = cap;
    }
}

// ---------------------------------------------------------------- today: all animals (since 1.5.0)
// One row per animal: name, a bar (kcal of the goal with calorie tracking, else share of the grams) and the value.
static void ascii_name(const char *in, char *out, size_t n);
static lv_obj_t *s_today_title, *s_today_name[PETS_MAX], *s_today_bar[PETS_MAX], *s_today_val[PETS_MAX];
static uint32_t s_today_hash = UINT32_MAX;

static void build_page_today(lv_obj_t *p)
{
    s_today_title = label(p, &lv_font_montserrat_14, C_MUTED, "Heute");
    lv_obj_set_pos(s_today_title, 12, 0);
    for (int i = 0; i < PETS_MAX; i++) {
        lv_obj_t *c = card(p, 6, 20 + i * 28, W - 12, 26);
        lv_obj_clear_flag(c, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_pad_all(c, 2, 0);
        s_today_name[i] = label(c, &lv_font_montserrat_14, C_TEXT, "");
        lv_obj_set_pos(s_today_name[i], 6, 2);
        lv_obj_set_width(s_today_name[i], 86);
        lv_label_set_long_mode(s_today_name[i], LV_LABEL_LONG_DOT);
        s_today_bar[i] = bar(c, C_ACCENT);
        lv_obj_set_size(s_today_bar[i], 96, 10);
        lv_obj_set_pos(s_today_bar[i], 96, 6);
        s_today_val[i] = label(c, &lv_font_montserrat_14, C_TEXT, "");
        lv_obj_set_pos(s_today_val[i], 200, 2);
        lv_obj_add_flag(c, LV_OBJ_FLAG_HIDDEN);
    }
}

static void refresh_today(void)
{
    if (current_tile() != TODAY_TILE) return;
    pets_summary_t sum;
    pets_summary(&sum);
    settings_t set;
    settings_get(&set);
    uint32_t goal[PETS_MAX] = {0};
    int32_t gmax = 1;
    uint32_t h = set.kcal_on ? 7u : 3u;
    for (int i = 0; i < PETS_MAX; i++) {
        if (!(sum.pets >> i & 1)) continue;
        if (set.kcal_on) goal[i] = pets_goal(i);
        if (sum.pet[i].g10 > gmax) gmax = sum.pet[i].g10;
        h = h * 31u + (uint32_t)sum.pet[i].kcal10 * 7u + (uint32_t)sum.pet[i].g10 + goal[i] * 3u + sum.pet[i].meals + (uint32_t)i * 977u;
    }
    h += catinfo_version() * 13u;
    if (h == s_today_hash) return;
    s_today_hash = h;
    int row = 0;
    for (int i = 0; i < PETS_MAX; i++) {
        if (!(sum.pets >> i & 1)) continue;
        const pets_day_t *pd = &sum.pet[i];
        char raw[CATINFO_NAME_MAX], name[CATINFO_NAME_MAX], v[32];
        catinfo_get_name(i, raw, sizeof raw);
        ascii_name(raw, name, sizeof name);
        lv_label_set_text(s_today_name[row], name[0] ? name : "Tier");
        int pct;
        uint32_t col = C_ACCENT;
        if (set.kcal_on && goal[i] && pd->known) {
            pct = (int)(pd->kcal10 / 10 * 100 / (int32_t)goal[i]);
            snprintf(v, sizeof v, "%ld kcal %d%%", (long)((pd->kcal10 + 5) / 10), pct);
            if (pct > 110) col = C_BAD;   // more than recommended
        } else if (set.kcal_on && !pd->known && pd->meals) {
            pct = (int)(pd->g10 * 100 / gmax);
            snprintf(v, sizeof v, "Futter fehlt");
        } else {
            pct = (int)(pd->g10 * 100 / gmax);
            snprintf(v, sizeof v, "%ld g  %ux", (long)((pd->g10 + 5) / 10), (unsigned)pd->meals);
        }
        lv_bar_set_value(s_today_bar[row], pct > 100 ? 100 : pct, LV_ANIM_OFF);
        lv_obj_set_style_bg_color(s_today_bar[row], lv_color_hex(col), LV_PART_INDICATOR);
        lv_label_set_text(s_today_val[row], v);
        lv_obj_clear_flag(lv_obj_get_parent(s_today_name[row]), LV_OBJ_FLAG_HIDDEN);
        row++;
    }
    for (int r = row; r < PETS_MAX; r++) lv_obj_add_flag(lv_obj_get_parent(s_today_name[r]), LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(s_today_title, row ? (set.kcal_on ? "Heute: Kalorien vom Tagesziel" : "Heute: gefuttert und Mahlzeiten")
                                         : "Noch kein Tier eingetragen (App)");
}

// UTF-8 name -> ASCII for the built-in fonts (ä -> ae, ß -> ss, other non-ASCII dropped)
static void ascii_name(const char *in, char *out, size_t n)
{
    size_t o = 0;
    for (const unsigned char *s = (const unsigned char *)in; *s && o + 3 < n; s++) {
        if (*s < 0x80) { out[o++] = (char)*s; continue; }
        if (*s == 0xC3 && s[1]) {
            static const struct { unsigned char c; const char *t; } map[] = {
                {0xA4, "ae"}, {0xB6, "oe"}, {0xBC, "ue"}, {0x84, "Ae"}, {0x96, "Oe"}, {0x9C, "Ue"}, {0x9F, "ss"},
                {0xA9, "e"}, {0xA8, "e"}, {0xA1, "a"}, {0xA0, "a"}, {0xB3, "o"}, {0xAD, "i"}, {0xA7, "c"}};
            for (size_t i = 0; i < sizeof map / sizeof map[0]; i++)
                if (map[i].c == s[1]) { for (const char *t = map[i].t; *t && o + 1 < n; t++) out[o++] = *t; break; }
            s++;
            continue;
        }
        while ((s[1] & 0xC0) == 0x80) s++;   // skip other multi-byte characters
    }
    out[o] = 0;
}

static void fmt_g(char *b, size_t n, double g) { snprintf(b, n, "%.0f g", g < 0 ? 0 : g); }
static void fmt_dur(char *b, size_t n, unsigned s)
{
    if (s < 60) snprintf(b, n, "%u s", s);
    else if (s % 60) snprintf(b, n, "%u min %u s", s / 60, s % 60);
    else snprintf(b, n, "%u min", s / 60);
}

static void pet_label(int dev, char *out, size_t n);

static void refresh_stats(const hub_dev_info_t *d, bool have)
{
    if (current_tile() != 3) return;
    pets_summary_t sum;
    pets_summary(&sum);
    const uint8_t mask = sum.dev[s_sel].pets & sum.pets;
    int first = -1, count = 0;
    for (int i = 0; i < PETS_MAX; i++) if (mask >> i & 1) { if (first < 0) first = i; count++; }
    uint32_t v = catinfo_version() * 7u + (uint32_t)s_sel + (uint32_t)mask * 131u;
    if (v != s_cat_ver) {
        s_cat_ver = v;
        char name[64];
        pet_label(s_sel, name, sizeof name);   // the animals that eat at this feeder
        lv_label_set_text(s_lbl_catname, name);
        const uint8_t *th = first >= 0 ? catinfo_thumb(first) : NULL;
        if (th) {
            s_cat_dsc = (lv_img_dsc_t){.header.cf = LV_IMG_CF_TRUE_COLOR, .header.w = CATINFO_THUMB_W,
                                       .header.h = CATINFO_THUMB_H, .data_size = CATINFO_THUMB_BYTES, .data = th};
            lv_img_set_src(s_img_cat, &s_cat_dsc);
            lv_obj_clear_flag(s_img_cat, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(s_lbl_catinit, LV_OBJ_FLAG_HIDDEN);
        } else {
            char ini[2] = {name[0] ? name[0] : '?', 0};
            lv_label_set_text(s_lbl_catinit, ini);
            lv_obj_add_flag(s_img_cat, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(s_lbl_catinit, LV_OBJ_FLAG_HIDDEN);
        }
    }
    catstats_t st;
    catlog_stats(s_sel, &st);
    bool one = have && d->bowls == 1;
    settings_t set;
    settings_get(&set);
    const bool kon = set.kcal_on;
    bool kknown = sum.dev[s_sel].known;
    int32_t k10 = kon ? sum.dev[s_sel].kcal10 : sum.dev[s_sel].g10;
    uint32_t goal = kon && count == 1 ? pets_goal(first) : 0;   // a goal belongs to one animal
    uint32_t h = (uint32_t)k10 * 131u + (kon ? 1u : 2u) * 65537u + (uint32_t)count * 4099u + sum.dev[s_sel].meals * 13u + goal * 7u + (uint32_t)s_sel * 977u + st.visits * 31u + st.lid_cycles * 7u + (uint32_t)st.sum_l10 * 3u + (uint32_t)st.sum_r10 + (one ? 99u : 0u) +
                 st.empty_n[0] * 101u + st.empty_n[1] * 103u;
    if (h == s_stat_hash) return;   // relabel only when something changed
    s_stat_hash = h;
    char b[NSTAT][24];
    char (*sb)[24] = b + 2;   // the lifetime numbers follow the two kcal fields
    lv_label_set_text(s_stat_cap[0], kon ? "Kalorien heute" : "Heute gefuttert");
    lv_label_set_text(s_stat_cap[1], kon ? "Tagesziel" : "Mahlzeiten heute");
    if (!kon) {   // calorie tracking off: grams and meals of today at this feeder
        fmt_g(b[0], 24, k10 / 10.0);
        snprintf(b[1], 24, "%u", (unsigned)sum.dev[s_sel].meals);
    } else {
        if (kknown) snprintf(b[0], 24, "%ld kcal", (long)((k10 + 5) / 10));
        else snprintf(b[0], 24, "Futter fehlt");          // food of a bowl not set in the app
        if (goal && kknown) snprintf(b[1], 24, "%lu kcal %ld%%", (unsigned long)goal, (long)((k10 / 10) * 100 / (int32_t)goal));
        else if (goal) snprintf(b[1], 24, "%lu kcal", (unsigned long)goal);
        else if (count > 1) snprintf(b[1], 24, "je Tier: Heute");   // several animals: see the page "Heute"
        else snprintf(b[1], 24, "-");
    }
    double tot = (st.sum_l10 + st.sum_r10) / 10.0;
    // favourite = eaten empty fastest after a refill; without such a cycle yet: the larger share
    uint32_t avg = 0;
    int fav = catstats_favourite(&st, &avg);
    const char *side = fav == 1 ? "Rechts" : "Links";
    if (one) snprintf(sb[0], 24, "Eine");
    else if (fav < 0) snprintf(sb[0], 24, "-");
    else if (avg >= 36000) snprintf(sb[0], 24, "%s %lu h", side, (unsigned long)((avg + 1800) / 3600));
    else if (avg >= 3600) snprintf(sb[0], 24, "%s %lu,%lu h", side, (unsigned long)(avg / 3600), (unsigned long)(avg % 3600 / 360));
    else if (avg > 0) snprintf(sb[0], 24, "%s %lu min", side, (unsigned long)((avg + 30) / 60));
    else snprintf(sb[0], 24, "%s %.0f %%", side, tot > 0 ? 100.0 * (fav ? st.sum_r10 : st.sum_l10) / 10.0 / tot : 0);
    if (st.meals) {
        fmt_g(sb[1], 24, tot / st.meals);
        fmt_g(sb[2], 24, st.max_meal10 / 10.0);
        fmt_g(sb[3], 24, st.min_meal10 / 10.0);
    } else {
        strcpy(sb[1], "-"); strcpy(sb[2], "-"); strcpy(sb[3], "-");
    }
    snprintf(sb[4], 24, "%u", (unsigned)st.meals);
    snprintf(sb[5], 24, "%u", (unsigned)(st.visits - st.meals));
    if (tot >= 1000) {
        snprintf(sb[6], 24, "%.1f kg", tot / 1000.0);
        char *dot = strchr(sb[6], '.');
        if (dot) *dot = ',';   // German decimal comma, as in the web app
    }
    else fmt_g(sb[6], 24, tot);
    snprintf(sb[7], 24, "%u", (unsigned)st.lid_cycles);
    fmt_dur(sb[8], 24, st.meals ? (unsigned)((st.secs_sum + st.meals / 2) / st.meals) : 0);
    fmt_dur(sb[9], 24, st.secs_max);
    for (int i = 0; i < NSTAT; i++) lv_label_set_text(s_stat_val[i], b[i]);
}

// ---------------------------------------------------------------- eyes behind sunglasses
// The display itself is the sunglasses (cat case): each eye is rendered by hand into a canvas,
// dimmed by the smoky tint (darker at the top) with a diagonal reflection. The eye is an almond
// (intersection of two circles) whose height follows the bowl fill, shaded iris, slit pupil
// (wider when the bowl gets empty), highlight and eyelid line.
// All per-pixel work is integer (1/16 px) — the C6 has no FPU.
static lv_obj_t *blob(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_border_width(o, 0, 0);
    lv_obj_set_style_pad_all(o, 0, 0);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}

static void eye_render(eye_t *e)
{
    const eye_pal_t *p = e->borrow ? e->borrow : &e->pal;   // solidarity: the other eye's colours
    eyed_state_t st = {
        .open = (int)(e->cur * 256 + 0.5f),
        .pw = e->pw * 7 / 6, .ph = e->ph * 7 / 6,   // the iris fills the eye: scale the prototype's pupil sizes
        .pdx = e->pdx, .eoy = e->eoy, .tint = e->tint, .happy = e->happy,
    };
#if LV_COLOR_16_SWAP
    eye_draw((uint16_t *)e->buf, p, &st, true);
#else
    eye_draw((uint16_t *)e->buf, p, &st, false);
#endif
    lv_obj_invalidate(e->cv);
}

static int eye_cx(int i)
{
    int shift = s_rot ? EYE_CASE_SHIFT : -EYE_CASE_SHIFT;
    return W / 2 + (i ? EYE_SPACING : -EYE_SPACING) + shift;
}

static void place_eyes(void)
{
    if (!s_eyes_ok) return;
    for (int i = 0; i < 2; i++) lv_obj_set_pos(s_eye[i].cv, eye_cx(i) - LENS_W / 2, H / 2 - LENS_H / 2);
}

static eyed_rgb_t rgb_hex(uint32_t c) { return (eyed_rgb_t){(uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c}; }

static bool build_eye(eye_t *e, int cx, uint32_t top, uint32_t bot, uint32_t rim, uint32_t lid)
{
    e->buf = heap_caps_malloc(LENS_W * LENS_H * sizeof(lv_color_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!e->buf) return false;
    e->pal = (eye_pal_t){rgb_hex(top), rgb_hex(bot), rgb_hex(rim), rgb_hex(lid)};
    e->cv = lv_canvas_create(s_eyes);
    lv_canvas_set_buffer(e->cv, e->buf, LENS_W, LENS_H, LV_IMG_CF_TRUE_COLOR);
    lv_obj_set_pos(e->cv, cx - LENS_W / 2, H / 2 - LENS_H / 2);
    lv_obj_clear_flag(e->cv, LV_OBJ_FLAG_CLICKABLE);
    e->cur = 0;
    e->goal = 0;
    e->tint = e->tint_goal = TINT_NORMAL;
    e->pw = 7;
    e->ph = 38;
    e->dirty = true;
    return true;
}

static void build_eyes(lv_obj_t *scr)
{
    s_eyes = lv_obj_create(scr);
    lv_obj_set_pos(s_eyes, 0, 0);
    lv_obj_set_size(s_eyes, W, H);
    lv_obj_set_style_bg_color(s_eyes, lv_color_hex(0x000000), 0);
    lv_obj_set_style_radius(s_eyes, 0, 0);
    lv_obj_set_style_border_width(s_eyes, 0, 0);
    lv_obj_set_style_pad_all(s_eyes, 0, 0);
    // not clickable: swipes and taps reach the page underneath
    lv_obj_clear_flag(s_eyes, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(s_eyes, LV_OBJ_FLAG_HIDDEN);

    s_eyes_ok = build_eye(&s_eye[0], eye_cx(0), 0xc8f07a, 0x5fb83a, 0x2f6d22, 0x1f3a16) &&     // left: green
                build_eye(&s_eye[1], eye_cx(1), 0xffd75e, 0xf08a1c, 0x9a4c12, 0x45280c);    // right: amber
    s_eye_dot = blob(s_eyes, W - 14, 4, 10, 10, C_BAD);              // shown only when offline
    ESP_LOGI("ui", "eyes %s, free heap %u", s_eyes_ok ? "ok" : "NO MEMORY", (unsigned)esp_get_free_heap_size());
}

static float approach(float cur, float goal, float k)
{
    float c = cur + (goal - cur) * k;
    return fabsf(goal - c) < 0.02f ? goal : c;
}

// 25 fps: ease the eyes, blink rarely, fidget when the cat is eating
static void eyes_anim(lv_timer_t *t)
{
    static uint32_t tick;
    tick++;
    if (!s_eyes_ok || s_dark || lv_obj_has_flag(s_eyes, LV_OBJ_FLAG_HIDDEN)) return;
    int64_t now = esp_timer_get_time();
    if (!s_blink_at) s_blink_at = now + 20000000;
    if (now >= s_blink_at) {
        if (!s_excited) s_blink_end = now + 220000;
        s_blink_at = now + 25000000 + (int64_t)(rand() % 35000) * 1000;   // every 25..60 s
    }
    bool happy = now < s_happy_until && !s_excited;
    bool blink = now < s_blink_end && !happy;
    float ph = (float)(now / 1000) / 1000.0f;   // seconds
    for (int i = 0; i < 2; i++) {
        eye_t *e = &s_eye[i];
        if (lv_obj_has_flag(e->cv, LV_OBJ_FLAG_HIDDEN)) continue;
        float g = (blink || happy) ? 0 : e->goal;
        int hp = e->happy + ((happy ? 256 : 0) - e->happy) / 3;
        if (abs((happy ? 256 : 0) - hp) < 8) hp = happy ? 256 : 0;
        float c = approach(e->cur, g, blink ? 0.6f : 0.2f);
        int tint = e->tint + (e->tint_goal - e->tint) / 4;
        if (abs(e->tint_goal - tint) < 4) tint = e->tint_goal;
        int pw, phh, pdx, eoy;
        if (s_excited) {            // big round pupils darting around, eyes bouncing a little
            pw = 19; phh = 33;
            pdx = (int)lroundf(8 * sinf(ph * 5.0f + i * 0.4f));
            eoy = (int)lroundf(2 * sinf(ph * 11.0f));
        } else {
            pw = 6 + (int)((1 - c) * 8);   // the emptier, the wider (begging look)
            phh = 38; pdx = 0; eoy = 0;
        }
            e->anim |= s_excited && (tick & 1);   // ~12 fps while fidgeting
        if (c != e->cur || tint != e->tint || pw != e->pw || phh != e->ph || hp != e->happy || pdx != e->pdx || eoy != e->eoy) {
            e->cur = c; e->tint = tint; e->pw = pw; e->ph = phh; e->pdx = pdx; e->eoy = eoy; e->happy = hp;
            e->dirty = true;
        }
    }
    // render at most one eye per tick (each takes several ms on the C6), alternating
    for (int k = 0; k < 2; k++) {
        eye_t *e = &s_eye[(s_next_eye + k) & 1];
        if (lv_obj_has_flag(e->cv, LV_OBJ_FLAG_HIDDEN) || !(e->dirty || e->anim)) continue;
        e->dirty = e->anim = false;
        eye_render(e);
        s_next_eye = (s_next_eye + k + 1) & 1;
        break;
    }
}

// Openness of one eye: net weight relative to the target, or to the last refill without a target
static float eye_goal(float net, float target, float fill_net)
{
    if (net < 1.0f) return 0;                 // empty: eye shut
    float ref = target > 0 ? target : fill_net;
    if (ref < 1.0f) return 1;                 // no reference known yet
    float f = net / ref;
    if (f > 1) f = 1;
    if (f < 0.15f) f = 0.15f;                 // a few grams left: still a visible slit
    return f;
}

static int current_tile(void)
{
    lv_obj_t *t = lv_tileview_get_tile_act(s_tv);   // NULL until the first scroll settles
    return t ? lv_obj_get_x(t) / W : 0;
}

static void show_numbers(bool numbers)
{
    if (numbers) lv_obj_add_flag(s_eyes, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_clear_flag(s_eyes, LV_OBJ_FLAG_HIDDEN);
    if (numbers) lv_obj_clear_flag(s_hdr, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(s_hdr, LV_OBJ_FLAG_HIDDEN);
    for (int i = 0; i < NPAGES; i++) {
        if (numbers) lv_obj_clear_flag(s_dots[i], LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(s_dots[i], LV_OBJ_FLAG_HIDDEN);
    }
}

// Eyes when the lid is closed or the cat opened it; numbers when it was opened by hand
static void refresh_eyes(const hub_dev_info_t *d, bool have)
{
    bool cat_in = have && d->lid_open && d->lid_animal;
    bool setup = net_setup_active();   // show the setup data instead of the eyes
    bool eyes_mode = !setup && s_eyes_ok && have && d->decoded && (!d->lid_open || cat_in);
    // 15 s without touch: back to page 1 and the eyes (not while a tara is running)
    if (lv_disp_get_inactive_time(NULL) > IDLE_MS && !s_tara_sent_at && !s_scrolling) {
        s_peek = false;
        if (eyes_mode && current_tile() != 0) lv_obj_set_tile_id(s_tv, 0, 0, LV_ANIM_OFF);
        if (setup && current_tile() != HUB_TILE) lv_obj_set_tile_id(s_tv, HUB_TILE, 0, LV_ANIM_OFF);
    }
    bool show = eyes_mode && !s_peek && current_tile() == 0 && !s_scrolling;
    if (show) {
        float lg = fmaxf(0, d->left_g - d->zero_l), rg = fmaxf(0, d->right_g - d->zero_r);
        float fl = d->fill_l ? d->fill_l - d->zero_l : 0, fr = d->fill_r ? d->fill_r - d->zero_r : 0;
        bool two = d->bowls != 1;
        if (!two) {   // one big bowl on both load cells: both eyes show the same, sum of both cells
            lg += rg;
            fl = d->fill_l ? d->fill_l - d->zero_l - d->zero_r : 0;
        }
        float g[2] = {eye_goal(lg, d->target_l, fl), two ? eye_goal(rg, d->target_r, fr) : eye_goal(lg, d->target_l, fl)};
        // wet-food bowl that is empty: becomes a copy of the other eye (colour and opening)
        settings_t st;
        settings_get(&st);
        bool off[2] = {two && st.wet[0] && lg < 1.0f, two && st.wet[1] && rg < 1.0f};
        bool copy[2] = {off[0] && !off[1], (off[1] && !off[0]) || !two};   // big bowl: right eye = left eye
        if (copy[0]) g[0] = g[1];
        if (copy[1]) g[1] = g[0];
        // the cat leaves after eating (weight went down): content "^ ^" for a moment
        float tot = two ? lg + rg : lg;   // big bowl: lg is already the sum
        if (cat_in && !s_was_cat_in) s_meal_start_g = tot;
        if (!cat_in && s_was_cat_in && s_meal_start_g - tot >= 1.0f)
            s_happy_until = esp_timer_get_time() + (int64_t)HAPPY_MS * 1000;
        s_was_cat_in = cat_in;
        s_excited = cat_in;
        for (int i = 0; i < 2; i++) {
            eye_t *e = &s_eye[i];
            e->goal = cat_in ? 1 : g[i];
            e->tint_goal = cat_in ? TINT_EXCITED : TINT_NORMAL;
            const eye_pal_t *b = copy[i] ? &s_eye[1 - i].pal : NULL;
            if (e->borrow != b) { e->borrow = b; e->dirty = true; }
        }
        if (d->online) lv_obj_add_flag(s_eye_dot, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_clear_flag(s_eye_dot, LV_OBJ_FLAG_HIDDEN);
    }
    bool hidden = lv_obj_has_flag(s_eyes, LV_OBJ_FLAG_HIDDEN);
    if (show == hidden) show_numbers(!show);
}

static void on_page0_tap(lv_event_t *e)
{
    // tap on the eyes: normal view (numbers, settings) until 15 s without touch
    if (!lv_obj_has_flag(s_eyes, LV_OBJ_FLAG_HIDDEN)) {
        s_peek = true;
        show_numbers(true);
    }
}

static void on_scroll(lv_event_t *e)
{
    lv_event_code_t c = lv_event_get_code(e);
    if (c == LV_EVENT_SCROLL_BEGIN) {
        s_scrolling = true;
        if (!lv_obj_has_flag(s_eyes, LV_OBJ_FLAG_HIDDEN)) {   // swiping on the eyes counts as a tap
            s_peek = true;
            show_numbers(true);
        }
    } else if (c == LV_EVENT_SCROLL_END) {
        s_scrolling = false;
    }
}

// ---------------------------------------------------------------- lock and feeder selection
// Names of the animals that eat at a feeder ("Milow & Ayla"), else "Napf N"
static void pet_label(int dev, char *out, size_t n)
{
    pets_summary_t sum;
    pets_summary(&sum);
    const uint8_t mask = sum.dev[dev < PETS_FEEDERS ? dev : 0].pets & sum.pets;
    out[0] = 0;
    for (int p = 0; p < PETS_MAX; p++) {
        if (!(mask >> p & 1)) continue;
        char raw[CATINFO_NAME_MAX], a[CATINFO_NAME_MAX];
        catinfo_get_name(p, raw, sizeof raw);
        ascii_name(raw, a, sizeof a);
        size_t l = strlen(out);
        if (a[0]) snprintf(out + l, n - l, "%s%s", l ? " & " : "", a);
    }
    if (!out[0]) snprintf(out, n, "Napf %d", dev + 1);
}

static bool lock_wanted(void) { return hub_dev_count() > 0 && !net_setup_active(); }

static void lock_apply(bool locked)
{
    s_unlocked = !locked;
    s_press_at = 0;
    lv_obj_add_flag(s_lock_lbl, LV_OBJ_FLAG_HIDDEN);
    if (locked) {
        s_peek = false;   // back to the eyes
        lv_obj_clear_flag(s_lock_ov, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_lock_ov, LV_OBJ_FLAG_HIDDEN);
    }
}

static void select_feeder(int step)
{
    int n = hub_dev_next(s_sel, step);
    if (n < 0 || n == s_sel) return;
    s_sel = n;
    s_was_cat_in = false;    // the eye moods belonged to the other feeder
    s_happy_until = 0;
    s_stat_hash = UINT32_MAX;
    s_cat_ver = UINT32_MAX;
    char name[CATINFO_NAME_MAX + 8];
    pet_label(s_sel, name, sizeof name);
    toast(name);
}

// Locked: a swipe switches the feeder, a tap shows the name / how to open, holding 5 s opens the pages
static void on_lock(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *in = lv_indev_get_act();
    lv_point_t p = s_press_pt;
    if (in) lv_indev_get_point(in, &p);
    const int64_t now = esp_timer_get_time();
    if (code == LV_EVENT_PRESSED) {
        s_press_at = now;
        s_press_pt = p;
        s_press_moved = false;
    } else if (code == LV_EVENT_PRESSING && s_press_at) {
        if (abs(p.x - s_press_pt.x) > 15 || abs(p.y - s_press_pt.y) > 15) {
            s_press_moved = true;
            lv_obj_add_flag(s_lock_lbl, LV_OBJ_FLAG_HIDDEN);
        }
        if (s_press_moved) return;
        int64_t ms = (now - s_press_at) / 1000;
        if (ms >= LOCK_HOLD_MS) {
            lock_apply(false);
            s_peek = true;           // straight into the normal view of the selected feeder
            show_numbers(true);
            toast(LV_SYMBOL_OK " Bedienung offen");
        } else if (ms >= LOCK_SHOW_MS) {
            lv_label_set_text_fmt(s_lock_lbl, "Halten  %d", (int)((LOCK_HOLD_MS - ms + 999) / 1000));
            lv_obj_clear_flag(s_lock_lbl, LV_OBJ_FLAG_HIDDEN);
            lv_obj_center(s_lock_lbl);
        }
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        lv_obj_add_flag(s_lock_lbl, LV_OBJ_FLAG_HIDDEN);
        if (s_press_at && s_press_moved) {
            int dx = p.x - s_press_pt.x, dy = p.y - s_press_pt.y;
            if (abs(dx) >= SWIPE_MIN_PX && abs(dx) > abs(dy)) {
                if (hub_dev_count() > 1) select_feeder(dx < 0 ? 1 : -1);
                else toast("Nur ein Napf");
            }
        } else if (s_press_at && (now - s_press_at) / 1000 < LOCK_SHOW_MS) {
            char name[CATINFO_NAME_MAX + 32];
            pet_label(s_sel, name, sizeof name);
            if (hub_dev_count() > 1) strncat(name, "\nWischen: anderer Napf", sizeof name - strlen(name) - 1);
            else snprintf(name, sizeof name, "Zum Bedienen\n5 s gedrueckt halten");
            toast(name);
        }
        s_press_at = 0;
    }
}

static void build_lock(lv_obj_t *scr)
{
    s_lock_ov = lv_obj_create(scr);
    lv_obj_set_pos(s_lock_ov, 0, 0);
    lv_obj_set_size(s_lock_ov, W, H);
    lv_obj_set_style_bg_opa(s_lock_ov, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_lock_ov, 0, 0);
    lv_obj_set_style_pad_all(s_lock_ov, 0, 0);
    lv_obj_clear_flag(s_lock_ov, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_lock_ov, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_lock_ov, on_lock, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(s_lock_ov, on_lock, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(s_lock_ov, on_lock, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(s_lock_ov, on_lock, LV_EVENT_PRESS_LOST, NULL);
    s_lock_lbl = label(s_lock_ov, &lv_font_montserrat_40, C_BG, "Halten  5");   // countdown
    lv_obj_set_style_bg_color(s_lock_lbl, lv_color_hex(C_WARN), 0);
    lv_obj_set_style_bg_opa(s_lock_lbl, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_lock_lbl, 24, 0);
    lv_obj_set_style_pad_hor(s_lock_lbl, 22, 0);
    lv_obj_set_style_pad_ver(s_lock_lbl, 8, 0);
    lv_obj_center(s_lock_lbl);
    lv_obj_add_flag(s_lock_lbl, LV_OBJ_FLAG_HIDDEN);
}

// ---------------------------------------------------------------- backlight / night
static void on_night_tap(lv_event_t *e)
{
    s_wake_until = esp_timer_get_time() + 30000000;   // a tap at night lights up for 30 s
}

static void build_night_shield(void)
{
    // invisible, catches the first tap on the dark screen so it does not press a hidden button
    s_night = lv_obj_create(lv_layer_top());
    lv_obj_set_size(s_night, W, H);
    lv_obj_set_pos(s_night, 0, 0);
    lv_obj_set_style_bg_opa(s_night, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_night, 0, 0);
    lv_obj_clear_flag(s_night, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_night, on_night_tap, LV_EVENT_CLICKED, NULL);
    lv_obj_add_flag(s_night, LV_OBJ_FLAG_HIDDEN);
}

static void refresh_backlight(void)
{
    static int applied = -1;
    settings_t s;
    settings_get(&s);
    s_dark = settings_night_now() && esp_timer_get_time() > s_wake_until;
    int want = s_dark ? 0 : s.brightness;
    if (want != applied) {
        board_set_backlight((uint8_t)want);
        applied = want;
    }
    if (s_dark) lv_obj_clear_flag(s_night, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(s_night, LV_OBJ_FLAG_HIDDEN);
}

// ---------------------------------------------------------------- refresh (LVGL timer)
static void set_lid(const char *txt, uint32_t bg)
{
    lv_label_set_text(s_lbl_lid, txt);
    lv_obj_set_style_bg_color(s_chip_lid, lv_color_hex(bg), 0);
}

static void refresh_bowl(const hub_dev_info_t *d, bool have)
{
    if (!have) {
        lv_obj_set_style_bg_color(s_dot_status, lv_color_hex(C_MUTED), 0);
        set_lid("Nicht gekoppelt", C_LINE);
        return;
    }
    lv_obj_set_style_bg_color(s_dot_status, lv_color_hex(d->online ? C_OK : C_BAD), 0);

    // Tara button looks disabled until commands can be encrypted
    if (!s_tara_armed_until && !s_tara_sent_at) {
        lv_obj_set_style_bg_color(s_btn_tara, lv_color_hex(d->decoded ? C_BTN : C_LINE), 0);
        lv_obj_set_style_text_color(s_lbl_tara, lv_color_hex(d->decoded ? C_TEXT : C_MUTED), 0);
    }
    if (s_notarget_armed_until && esp_timer_get_time() > s_notarget_armed_until) {
        s_notarget_armed_until = 0;
        lv_label_set_text(s_lbl_notarget, "Ohne Ziel");
        lv_obj_set_style_bg_color(s_btn_notarget, lv_color_hex(C_BTN), 0);
    }
    if (s_tara_armed_until && esp_timer_get_time() > s_tara_armed_until) {
        s_tara_armed_until = 0;
        lv_label_set_text(s_lbl_tara, TARA_IDLE);
    }

    if (d->bowls == 1) {   // one big bowl: no right card, target only for "left" (the one bowl)
        lv_obj_add_flag(s_card_r, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_seg_r, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(lv_obj_get_child(s_seg_l, 0), "Schale");
        lv_label_set_text(s_cap_l, "Schale");
        lv_obj_set_width(s_card_l, W - 12);
        if (s_target_bowl) { s_target_bowl = 0; seg_update(); }
    } else {
        lv_obj_clear_flag(s_card_r, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s_seg_r, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(lv_obj_get_child(s_seg_l, 0), "Links");
        lv_label_set_text(s_cap_l, "Links");
        lv_obj_set_width(s_card_l, 151);
    }

    if (!d->decoded) {
        lv_label_set_text(s_lbl_l, "--");
        lv_label_set_text(s_lbl_r, "--");
        lv_bar_set_value(s_bar_l, 0, LV_ANIM_OFF);
        lv_bar_set_value(s_bar_r, 0, LV_ANIM_OFF);
        if (!d->online) set_lid("Napf offline", C_LINE);
        else if (d->need_restart) set_lid("Batterien kurz raus", 0x3a2a12);
        else set_lid("Klappe auf/zu", C_LINE);
        return;
    }

    // after software tara; small drift below the tara point is no negative food
    float lg = d->left_g - d->zero_l, rg = d->right_g - d->zero_r;
    if (d->bowls == 1) { lg = fmaxf(0, lg) + fmaxf(0, rg); rg = 0; }   // big bowl: both load cells
    if (lg < 0.5f) lg = 0;
    if (rg < 0.5f) rg = 0;
    lv_label_set_text_fmt(s_lbl_l, "%.0f g", lg);
    lv_label_set_text_fmt(s_lbl_r, "%.0f g", rg);

    float tl = d->target_l > 0 ? d->target_l : 100, tr = d->target_r > 0 ? d->target_r : 100;
    int pl = (int)(lg * 100 / tl), pr = (int)(rg * 100 / tr);
    lv_bar_set_value(s_bar_l, pl < 0 ? 0 : pl > 100 ? 100 : pl, LV_ANIM_OFF);
    lv_bar_set_value(s_bar_r, pr < 0 ? 0 : pr > 100 ? 100 : pr, LV_ANIM_OFF);
    if (d->target_l > 0) lv_label_set_text_fmt(s_lbl_tl, "/ %.0f", d->target_l);
    else lv_label_set_text(s_lbl_tl, "");
    if (d->target_r > 0) lv_label_set_text_fmt(s_lbl_tr, "/ %.0f", d->target_r);
    else lv_label_set_text(s_lbl_tr, "");

    if (!d->online) set_lid("Napf offline", C_LINE);
    else if (d->lid_open) set_lid("Klappe offen", 0x3a2a12);
    else set_lid("Klappe zu", 0x123a33);
}

static void fmt_secs(char *b, size_t n, unsigned s)
{
    if (s < 60) snprintf(b, n, "%u s", s);
    else snprintf(b, n, "%u:%02u min", s / 60, s % 60);
}

static void refresh_history(void)
{
    float total;
    int meals;
    hub_totals(s_sel, &total, &meals);
    lv_label_set_text_fmt(s_lbl_total, "%.0f g", total < 0 ? 0 : total);
    lv_label_set_text_fmt(s_lbl_total_cap, "gefuttert in %d %s", meals, meals == 1 ? "Mahlzeit" : "Mahlzeiten");

    static hub_feed_t all[24];
    hub_feed_t f[12];
    int na = hub_get_feeds(all, 24), n = 0;
    for (int i = 0; i < na && n < 12; i++)
        if (all[i].dev == s_sel) f[n++] = all[i];   // the selected feeder only
    static int shown_sel = -1;
    if (shown_sel != s_sel) { shown_sel = s_sel; s_hist_shown = -1; }
    if (n == s_hist_shown && n > 0) {
        // only the "ago" text changes; rebuild once a minute is fine
        static int64_t last;
        if (esp_timer_get_time() - last < 60000000) return;
        last = esp_timer_get_time();
    }
    s_hist_shown = n;
    lv_obj_clean(s_list_hist);
    if (n == 0) {
        label(s_list_hist, &lv_font_montserrat_14, C_MUTED, "Noch keine Mahlzeiten");
        return;
    }
    for (int i = 0; i < n; i++) {
        lv_obj_t *row = card(s_list_hist, 0, 0, W - 12, 40);
        char ago[24], dur[16], what[40];
        fmt_ago(ago, sizeof ago, f[i].t_us);
        fmt_secs(dur, sizeof dur, f[i].secs);
        // eaten = what disappeared from each bowl (never negative); refills by hand show what was added
        float eaten = fmaxf(0, f[i].eaten_l) + fmaxf(0, f[i].eaten_r);
        float added = fmaxf(0, -f[i].eaten_l) + fmaxf(0, -f[i].eaten_r);
        bool manual = f[i].action == 5;
        uint32_t col = C_TEXT;
        if (manual) {
            col = C_MUTED;
            if (added >= 1) snprintf(what, sizeof what, LV_SYMBOL_EDIT " Von Hand: %.0f g nachgefuellt", added);
            else snprintf(what, sizeof what, LV_SYMBOL_EDIT " Klappe von Hand");
        } else if (eaten >= 1) {
            snprintf(what, sizeof what, LV_SYMBOL_OK " %.0f g gefuttert", eaten);
        } else {
            col = C_MUTED;
            snprintf(what, sizeof what, "Nur geschnuppert");
        }
        lv_obj_t *l1 = label(row, &lv_font_montserrat_14, col, what);
        lv_obj_align(l1, LV_ALIGN_LEFT_MID, 0, -8);
        lv_obj_t *l2 = label(row, &lv_font_montserrat_14, C_MUTED, "");
        lv_label_set_text_fmt(l2, "%s, Klappe %s offen", ago, dur);
        lv_obj_align(l2, LV_ALIGN_LEFT_MID, 0, 9);
    }
}

static void refresh_hub_page(const hub_dev_info_t *d, bool have)
{
    uint32_t rem = hub_pairing_remaining();
    if (rem) {
        lv_label_set_text_fmt(s_lbl_pair, "Koppeln: %lu s", (unsigned long)rem);
        lv_obj_set_style_bg_color(s_btn_pair, lv_color_hex(C_WARN), 0);
    } else {
        lv_label_set_text(s_lbl_pair, LV_SYMBOL_WIFI " Koppeln");
        lv_obj_set_style_bg_color(s_btn_pair, lv_color_hex(C_ACCENT), 0);
    }

    bool setup = net_setup_active();   // setup network open: how to get in, large and on top
    if (setup) {
        lv_label_set_text_fmt(s_lbl_devs_setup, "WLAN einrichten: Handy mit dem WLAN %s verbinden, Passwort:", net_setup_ssid());
        lv_label_set_text(s_lbl_setup_pw, net_setup_pass());
        uint32_t rest = net_setup_remaining();
        lv_label_set_text_fmt(s_lbl_setup_ip, "dann im Browser: 192.168.4.1\nNoch %lu:%02lu min, Napf-Funk ruht so lange.",
                              (unsigned long)(rest / 60), (unsigned long)(rest % 60));
        lv_obj_clear_flag(s_card_setup, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_card_setup, LV_OBJ_FLAG_HIDDEN);
    }
    if (have) {
        char ago[24];
        fmt_ago(ago, sizeof ago, d->last_seen_us);
        lv_label_set_text_fmt(s_lbl_devs, "Napf %d von %d: ..%02x%02x %s, %d dBm\nzuletzt gehoert: %s\nDaten %lu (%s)",
                              s_sel + 1, hub_dev_count(), d->ext[1], d->ext[0], d->online ? "online" : "offline", d->rssi, ago,
                              (unsigned long)d->data_rx, d->decoded ? "lesbar" : "verschluesselt");
        if (d->fw) {
            char fwb[32];
            snprintf(fwb, sizeof fwb, "\nHardware %u, Firmware %u", d->hw, d->fw);
            lv_label_ins_text(s_lbl_devs, LV_LABEL_POS_LAST, fwb);
        }
    } else {
        lv_label_set_text(s_lbl_devs, "Kein Napf gekoppelt: \"Koppeln\" tippen,\ndann am Napf die Connect-Taste.");
    }
    if (hub_dev_count() && hub_dev_count() < HUB_MAX_DEVS) {   // hint: a further feeder can be paired the same way
        char hint[48];
        snprintf(hint, sizeof hint, "\nWeiterer Napf: Koppeln tippen (max. %d)", HUB_MAX_DEVS);
        lv_label_ins_text(s_lbl_devs, LV_LABEL_POS_LAST, hint);
    }
    uint32_t rx, tx, txf;
    radio_stats(&rx, &tx, &txf);
    lv_label_set_text_fmt(s_lbl_radio, "OpenCatFeed %s\nFunk: Kanal %u, PAN %04X\nrx %lu  tx %lu  Fehler %lu", fw_version(),
                          radio_get_channel(), radio_get_pan(), (unsigned long)rx, (unsigned long)tx, (unsigned long)txf);

    switch (net_state()) {
    case NET_SETUP:
        lv_label_set_text(s_lbl_net, LV_SYMBOL_WIFI " Setup-WLAN offen\nLang druecken: beenden");
        break;
    case NET_CONNECTING:
        if (net_failed_attempts() >= 3)
            lv_label_set_text_fmt(s_lbl_net, LV_SYMBOL_WARNING " WLAN \"%s\" nicht erreichbar\nLang druecken: WLAN neu einrichten", net_ssid());
        else
            lv_label_set_text_fmt(s_lbl_net, LV_SYMBOL_WIFI " Verbinde mit \"%s\" ...", net_ssid());
        break;
    case NET_CONNECTED:
        lv_label_set_text_fmt(s_lbl_net, LV_SYMBOL_WIFI " %s\nopencatfeed.local  (%s)\nLang druecken: WLAN neu einrichten", net_ssid(), net_ip());
        break;
    default:
        lv_label_set_text(s_lbl_net, LV_SYMBOL_WIFI " Ohne WLAN\nLang druecken: WLAN einrichten");
    }
}

// Tara takes a few seconds: the command waits for the feeder's next beacon (every ~5 s).
static void refresh_tara(void)
{
    if (!s_tara_sent_at) return;
    int64_t el = (esp_timer_get_time() - s_tara_sent_at) / 1000000;
    bool acked;
    taskENTER_CRITICAL(&s_lock);
    acked = s_tara_acked;
    s_tara_acked = false;
    taskEXIT_CRITICAL(&s_lock);
    if (acked) {
        s_tara_sent_at = 0;
        toast(LV_SYMBOL_OK " Tara ok");
        lv_label_set_text(s_lbl_tara, TARA_IDLE);   // colours: refresh_bowl()
    } else if (el >= 20) {
        s_tara_sent_at = 0;
        toast("Napf antwortet nicht");
        lv_label_set_text(s_lbl_tara, TARA_IDLE);
    } else {
        if (el < 5) lv_label_set_text_fmt(s_lbl_tara, "Tara\n%d", (int)(5 - el));
        else lv_label_set_text(s_lbl_tara, "Warte auf\nden Napf");
        lv_obj_set_style_bg_color(s_btn_tara, lv_color_hex(C_WARN), 0);
        lv_obj_set_style_text_color(s_lbl_tara, lv_color_hex(C_BG), 0);
    }
}

static void refresh_cb(lv_timer_t *t)
{
    refresh_backlight();
    refresh_tara();
    hub_dev_info_t d;
    if (!hub_get_dev(s_sel, &d)) {   // selected feeder gone (forgotten) or none chosen yet: the first paired one
        int n = hub_dev_next(s_sel, 1);
        if (n >= 0) s_sel = n;
    }
    bool have = hub_get_dev(s_sel, &d);
    // lock: on as soon as a feeder is paired (not during the Wi-Fi setup); 15 s without touch locks again
    if (!lock_wanted()) {
        if (!s_unlocked) lock_apply(false);
    } else if (s_unlocked && lv_disp_get_inactive_time(NULL) > IDLE_MS && !s_tara_sent_at && !s_scrolling) {
        lock_apply(true);
    }
    // shortly after the start: nothing paired yet or Wi-Fi to set up -> show the hub page with the steps
    static bool start_checked;
    if (!start_checked && esp_timer_get_time() > 3000000) {
        start_checked = true;
        if (!have || net_setup_active()) lv_obj_set_tile_id(s_tv, HUB_TILE, 0, LV_ANIM_OFF);
    }
    refresh_bowl(&d, have);
    refresh_eyes(&d, have);
    refresh_history();
    refresh_stats(&d, have);
    refresh_today();
    refresh_hub_page(&d, have);

    char msg[48];
    bool show = false;
    taskENTER_CRITICAL(&s_lock);
    if (s_toast_new) {
        s_toast_new = false;
        strcpy(msg, s_toast);
        show = true;
    }
    taskEXIT_CRITICAL(&s_lock);
    if (show) toast(msg);
}

// ---------------------------------------------------------------- public
void ui_hub_event(const char *line)
{
    taskENTER_CRITICAL(&s_lock);
    strncpy(s_ev[s_ev_head], line, sizeof s_ev[0] - 1);
    s_ev[s_ev_head][sizeof s_ev[0] - 1] = 0;
    s_ev_head = (s_ev_head + 1) % EVLINES;
    if (s_ev_count < EVLINES) s_ev_count++;
    const char *t = NULL;
    if (strstr(line, "bestaetigt Befehl 0d")) s_tara_acked = true;   // toast via refresh_tara()
    else if (strstr(line, "bestaetigt Befehl 09")) t = LV_SYMBOL_OK " Ziel ok";
    else if (strstr(line, "Gekoppelt")) t = LV_SYMBOL_OK " Gekoppelt";
    if (t) {
        strncpy(s_toast, t, sizeof s_toast - 1);
        s_toast_new = true;
    }
    taskEXIT_CRITICAL(&s_lock);
}

void ui_hub_init(void)
{
    nvs_handle_t h;
    if (nvs_open("ui", NVS_READONLY, &h) == ESP_OK) {
        nvs_get_u8(h, "rot", &s_rot);
        nvs_close(h);
    }
    apply_rotation();

    lv_obj_t *scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, lv_color_hex(C_BG), 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    build_header(scr);

    s_tv = lv_tileview_create(scr);
    lv_obj_set_pos(s_tv, 0, HDR);
    lv_obj_set_size(s_tv, W, TV_H);
    lv_obj_set_style_bg_opa(s_tv, LV_OPA_TRANSP, 0);
    lv_obj_set_scrollbar_mode(s_tv, LV_SCROLLBAR_MODE_OFF);
    lv_obj_t *p0 = lv_tileview_add_tile(s_tv, 0, 0, LV_DIR_RIGHT);
    lv_obj_t *p1 = lv_tileview_add_tile(s_tv, 1, 0, LV_DIR_LEFT | LV_DIR_RIGHT);
    lv_obj_t *p2 = lv_tileview_add_tile(s_tv, 2, 0, LV_DIR_LEFT | LV_DIR_RIGHT);
    lv_obj_t *p3 = lv_tileview_add_tile(s_tv, 3, 0, LV_DIR_LEFT | LV_DIR_RIGHT);
    lv_obj_t *p4 = lv_tileview_add_tile(s_tv, 4, 0, LV_DIR_LEFT | LV_DIR_RIGHT);
    lv_obj_t *p5 = lv_tileview_add_tile(s_tv, 5, 0, LV_DIR_LEFT);
    lv_obj_t *pages[] = {p0, p1, p2, p3, p4, p5};
    for (int i = 0; i < NPAGES; i++) lv_obj_clear_flag(pages[i], LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(p2, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(p3, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(p3, LV_DIR_VER);
    lv_obj_add_flag(p5, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(p5, LV_DIR_VER);
    lv_obj_add_event_cb(s_tv, on_tile, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(s_tv, on_scroll, LV_EVENT_SCROLL_BEGIN, NULL);
    lv_obj_add_event_cb(s_tv, on_scroll, LV_EVENT_SCROLL_END, NULL);
    s_page0 = p0;
    lv_obj_add_event_cb(p0, on_page0_tap, LV_EVENT_CLICKED, NULL);

    build_page_bowl(p0);
    build_page_target(p1);
    build_page_history(p2);
    build_page_stats(p3);
    build_page_today(p4);
    build_page_hub(p5);

    for (int i = 0; i < NPAGES; i++) {   // page dots
        s_dots[i] = lv_obj_create(scr);
        lv_obj_set_size(s_dots[i], 6, 6);
        lv_obj_set_style_radius(s_dots[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(s_dots[i], 0, 0);
        lv_obj_set_style_bg_color(s_dots[i], lv_color_hex(i == 0 ? C_TEXT : C_LINE), 0);
        lv_obj_clear_flag(s_dots[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_pos(s_dots[i], W / 2 - 3 - (NPAGES - 1) * 7 + i * 14, H - 9);
    }

    build_eyes(scr);
    build_lock(scr);         // above the pages and the eyes, below the night shield and the toast
    build_night_shield();

    s_toast_obj = lv_obj_create(scr);
    lv_obj_set_size(s_toast_obj, W - 40, 50);
    lv_obj_align(s_toast_obj, LV_ALIGN_TOP_MID, 0, 30);
    lv_obj_set_style_bg_color(s_toast_obj, lv_color_hex(C_TEXT), 0);
    lv_obj_set_style_radius(s_toast_obj, 24, 0);
    lv_obj_set_style_border_width(s_toast_obj, 0, 0);
    lv_obj_clear_flag(s_toast_obj, LV_OBJ_FLAG_SCROLLABLE);
    s_toast_lbl = label(s_toast_obj, &lv_font_montserrat_20, C_BG, "");
    lv_obj_set_width(s_toast_lbl, W - 56);
    lv_label_set_long_mode(s_toast_lbl, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(s_toast_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(s_toast_lbl);
    lv_obj_add_flag(s_toast_obj, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(s_toast_obj, LV_OBJ_FLAG_CLICKABLE);

    lv_timer_create(eyes_anim, 40, NULL);
    lv_timer_create(refresh_cb, 500, NULL);
    refresh_cb(NULL);
}
