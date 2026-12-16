// PC simulator for the board's display UI: runs the real main/ui_hub.c (and the eye renderer)
// with LVGL 8.4 and fake hub/Wi-Fi/log data, renders every page in several states into PNG
// files, checks that no text is cut off, checks the flows of the hub page (chip learning, app switch)
// and the LVGL memory peak. Build and run: tools/display_sim/run.sh <outdir>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <zlib.h>
#include <signal.h>
#include <unistd.h>
#include <execinfo.h>

int64_t g_sim_us = 1000000;

// ---------------------------------------------------------------- fake firmware state
#include "../../main/hub.h"
#include "../../main/net.h"
#include "../../main/settings.h"
#include "../../main/catinfo.h"
#include "../../main/catlog.h"
#include "../../main/radio.h"
#include "../../main/board.h"
#include "../../main/pets.h"

static hub_dev_info_t g_dev, g_dev2;   // feeder 1 and feeder 2
static bool g_have, g_have2;
static char g_name2[CATINFO_NAME_MAX] = "Aayla";
static hub_feed_t g_feeds[12];
static int g_nfeeds;
static uint32_t g_pair_rem;
static net_state_t g_net = NET_CONNECTED;
static uint8_t g_fail;             // failed connects to the home Wi-Fi
static char g_ssid[33] = "FRITZ!Box 7590 XY";
static char g_name[CATINFO_NAME_MAX] = "";
static settings_t g_set = {.brightness = 80, .kcal_on = true};
static bool g_pet2;                // animal 2 (Aayla) exists
static bool g_aayla_at1;            // Aayla also eats at feeder 1
static bool g_app = true;          // "App" switch (Wi-Fi on)
static int g_app_restarts = -1;    // last net_app_set_and_restart(on) (-1 = not called)
static int g_setup_restarts;       // net_open_setup_and_restart() calls
static int64_t g_learn_until;      // "Chip anlernen" window (hub.c), 0 = off
static bool g_learned;             // hub_learn_last()
static uint8_t g_chip[7];

bool hub_get_dev(int idx, hub_dev_info_t *out) {
    if (idx == 0 && g_have) { *out = g_dev; return true; }
    if (idx == 1 && g_have2) { *out = g_dev2; return true; }
    return false; }
int hub_dev_count(void) { return g_have + g_have2; }
int hub_dev_next(int idx, int step) {
    for (int k = 1; k <= 4; k++) { int i = ((idx + step * k) % 4 + 4) % 4; if ((i == 0 && g_have) || (i == 1 && g_have2)) return i; }
    return -1; }
void hub_forget(int idx) { if (idx == 0) g_have = false; if (idx == 1) g_have2 = false; }
int hub_get_feeds(hub_feed_t *out, int max) { int n = g_nfeeds < max ? g_nfeeds : max; memcpy(out, g_feeds, n * sizeof *out); return n; }
void hub_totals(int dev, float *eaten_g, int *meals) { (void)dev; *eaten_g = 2864.0f; *meals = 71; }
void hub_pairing_open(uint32_t s) { g_pair_rem = s; }
uint32_t hub_pairing_remaining(void) { return g_pair_rem; }
bool hub_cmd_zero(int dev, uint8_t which) { (void)dev; (void)which; return g_have; }
bool hub_cmd_target(int dev, uint8_t bowl, float g) { (void)dev; (void)bowl; (void)g; return g_have; }
bool hub_cmd_close_delay(int dev, uint16_t ms) { (void)dev; (void)ms; return g_have; }
bool hub_cmd_get(int dev, uint8_t t) { (void)dev; (void)t; return g_have; }
uint32_t hub_tare_acks(void) { return 0; }
void hub_forget_all(void) { g_have = false; }
// same semantics as hub.c
void hub_learn_start(int seconds) { g_learn_until = seconds > 0 ? g_sim_us + (int64_t)seconds * 1000000 : 0; }
int hub_learn_remaining(void) { return g_learn_until && g_sim_us < g_learn_until ? (int)((g_learn_until - g_sim_us + 999999) / 1000000) : 0; }
bool hub_learn_last(uint8_t chip[7]) { if (g_learned) memcpy(chip, g_chip, 7); return g_learned; }
void radio_stats(uint32_t *rx, uint32_t *tx, uint32_t *f) { *rx = 48211; *tx = 9120; *f = 3; }
uint8_t radio_get_channel(void) { return 15; }
uint16_t radio_get_pan(void) { return 0x3421; }
net_state_t net_state(void) { return g_net; }
const char *net_ip(void) { return g_net == NET_SETUP ? "192.168.4.1" : g_net == NET_CONNECTED ? "192.168.1.57" : ""; }
const char *net_ssid(void) { return g_ssid; }
const char *net_setup_ssid(void) { return "OpenCatFeed-Setup"; }
const char *net_setup_pass(void) { return "k7m4q-2xbnw"; }   // same format as net.c
bool net_setup_active(void) { return g_net == NET_SETUP; }
uint32_t net_setup_remaining(void) { return g_net == NET_SETUP ? 541 : 0; }
uint8_t net_failed_attempts(void) { return g_fail; }
void net_setup_end(void) {}
void net_open_setup_and_restart(void) { g_setup_restarts++; }
void net_forget_and_restart(void) {}
bool net_app_on(void) { return g_app; }
void web_token_clear(void) {}   // 1.12.0: the Wi-Fi setup forgets the access token
bool fill_shown(int dev, float *tl, float *tr) { (void)dev; (void)tl; (void)tr; return false; }   // 1.10.6: fill target off in the simulator
void net_app_set_and_restart(bool on) { g_app_restarts = on; }   // the board restarts here
void settings_get(settings_t *out) { *out = g_set; }
bool settings_night_now(void) { return false; }
void board_set_backlight(uint8_t p) { (void)p; }
void catinfo_get_name(int pet, char *out, size_t n) { snprintf(out, n, "%s", pet == 0 ? g_name : pet == 1 ? g_name2 : ""); }
void pets_food_clear(int dev) { (void)dev; }
// Milow (animal 1) eats at feeder 1, Aayla (animal 2) at feeder 2 and sometimes at feeder 1
void pets_summary(pets_summary_t *o) {
    memset(o, 0, sizeof *o);
    o->pets = (g_name[0] ? 1 : 0) | (g_pet2 ? 2 : 0);
    o->dev[0].pets = 1 | (g_aayla_at1 ? 2 : 0);
    o->dev[1].pets = 2; }

// ---------------------------------------------------------------- the real UI
// Language (since 1.13.0): OCF_LANG=en renders/publishes the English texts
bool store2_get_u8(const char *k, uint8_t *v)
{
    if (strcmp(k, "lang")) return false;
    const char *e = getenv("OCF_LANG");
    *v = e && !strcmp(e, "en");
    return true;
}
bool store2_set_u8(const char *k, uint8_t v) { (void)k; (void)v; return true; }
#include "../../main/lang.c"
#include "../../main/lang_en.c"
#include "../../main/ui_hub.c"

// what hub.c + pets_learn_chip do when a chip is learned: animal 1 (created as "Milow"), event line to the UI
static void sim_learn_chip(uint8_t last_byte)
{
    memcpy(g_chip, (uint8_t[7]){0x91, 0x2c, 0x00, 0x3e, 0x7a, 0x10, last_byte}, 7);
    g_learned = true;
    g_learn_until = 0;
    if (!g_name[0]) snprintf(g_name, sizeof g_name, "%s", "Milow");
    ui_hub_event("..3a4d Chip angelernt");
}

// ---------------------------------------------------------------- display driver
#define PW 172   // physical panel (portrait), the UI rotates by 90 degrees like on the board
#define PH 320
static uint16_t s_fb[PW * PH];
static lv_color_t s_buf1[PW * 40], s_buf2[PW * 40];   // same as the board: 40 lines, double buffered

static void flush_cb(lv_disp_drv_t *drv, const lv_area_t *a, lv_color_t *px)
{
    for (int y = a->y1; y <= a->y2; y++)
        for (int x = a->x1; x <= a->x2; x++) s_fb[y * PW + x] = (px++)->full;
    lv_disp_flush_ready(drv);
}

static void run_ms(int ms)
{
    for (int t = 0; t < ms; t += 10) {
        g_sim_us += 10000;
        lv_tick_inc(10);
        lv_disp_trig_activity(NULL);   // nobody "touches" - but do not fall back to the eyes either
        lv_timer_handler();
    }
}

// ---------------------------------------------------------------- PNG (stored deflate via zlib)
static void png_chunk(FILE *f, const char *type, const uint8_t *d, uint32_t n)
{
    uint8_t b[4] = {n >> 24, n >> 16, n >> 8, n};
    fwrite(b, 1, 4, f);
    fwrite(type, 1, 4, f);
    if (n) fwrite(d, 1, n, f);
    uLong c = crc32(0, (const Bytef *)type, 4);
    if (n) c = crc32(c, d, n);
    uint8_t cb[4] = {c >> 24, c >> 16, c >> 8, c};
    fwrite(cb, 1, 4, f);
}

static void save_png(const char *path, int w, int h, const uint8_t *rgb)
{
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); return; }
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    uint8_t ihdr[13] = {w >> 24, w >> 16, w >> 8, w, h >> 24, h >> 16, h >> 8, h, 8, 2, 0, 0, 0};
    png_chunk(f, "IHDR", ihdr, 13);
    size_t raw_n = (size_t)h * (w * 3 + 1);
    uint8_t *raw = malloc(raw_n);
    for (int y = 0; y < h; y++) {
        raw[y * (w * 3 + 1)] = 0;
        memcpy(raw + y * (w * 3 + 1) + 1, rgb + (size_t)y * w * 3, w * 3);
    }
    uLongf zn = compressBound(raw_n);
    uint8_t *z = malloc(zn);
    compress2(z, &zn, raw, raw_n, 9);
    png_chunk(f, "IDAT", z, (uint32_t)zn);
    png_chunk(f, "IEND", NULL, 0);
    fclose(f);
    free(raw);
    free(z);
}

static const char *s_out = ".";
static int s_problems, s_shots;

// The UI is landscape (320 x 172); the panel memory is portrait. Undo the 90 degree rotation.
static void shot(const char *name)
{
    lv_obj_invalidate(lv_scr_act());
    lv_refr_now(NULL);
    static uint8_t rgb[W * H * 3];
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int px, py;
            if (s_rot) { px = PW - 1 - y; py = x; } else { px = y; py = PH - 1 - x; }
            uint16_t v = s_fb[py * PW + px];
            uint8_t *o = &rgb[(y * W + x) * 3];
            o[0] = (v >> 11) << 3; o[1] = ((v >> 5) & 63) << 2; o[2] = (v & 31) << 3;
            o[0] |= o[0] >> 5; o[1] |= o[1] >> 6; o[2] |= o[2] >> 5;
        }
    char p[600];
    snprintf(p, sizeof p, "%s/%s.png", s_out, name);
    save_png(p, W, H, rgb);
    s_shots++;
}

// ---------------------------------------------------------------- text check
// A label is "cut" when its text does not fit into the box it is drawn in: wider/taller than the
// label itself (wrapping labels: more lines than the box shows) or sticking out of its parent.
static bool visible(lv_obj_t *o)
{
    for (; o; o = lv_obj_get_parent(o))
        if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return false;
    return true;
}

static void check_labels(lv_obj_t *o, const char *scene, int page)
{
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(o); i++) {
        lv_obj_t *c = lv_obj_get_child(o, i);
        check_labels(c, scene, page);
        if (!lv_obj_check_type(c, &lv_label_class) || !visible(c)) continue;
        const char *txt = lv_label_get_text(c);
        if (!txt || !txt[0]) continue;
        // only labels on the visible page (tile) or outside of the tile view
        lv_obj_t *t = c;
        while (t && lv_obj_get_parent(t) != s_tv) t = lv_obj_get_parent(t);
        if (t && lv_tileview_get_tile_act(s_tv) != t) continue;
        const lv_font_t *f = lv_obj_get_style_text_font(c, LV_PART_MAIN);
        lv_coord_t ls = lv_obj_get_style_text_letter_space(c, LV_PART_MAIN);
        lv_coord_t lsp = lv_obj_get_style_text_line_space(c, LV_PART_MAIN);
        lv_area_t a, pa;
        lv_obj_get_coords(c, &a);
        lv_obj_t *par = lv_obj_get_parent(c);
        lv_obj_get_coords(par, &pa);
        lv_point_t need;
        const lv_text_flag_t fl = lv_label_get_recolor(c) ? LV_TEXT_FLAG_RECOLOR : LV_TEXT_FLAG_NONE;   // "#rrggbb text#" commands take no room
        lv_txt_get_size(&need, txt, f, ls, lsp, LV_COORD_MAX, fl);
        lv_point_t wrapped;
        lv_txt_get_size(&wrapped, txt, f, ls, lsp, lv_area_get_width(&a), fl);
        bool lines_added = wrapped.y > need.y;                      // had to wrap
        bool too_high = wrapped.y > lv_area_get_height(&a) + 1;     // text taller than the label box
        bool out_par = a.x1 < pa.x1 - 1 || a.x2 > pa.x2 + 1 || a.y1 < pa.y1 - 1 || a.y2 > pa.y2 + 1;
        bool wrap_ok = lv_label_get_long_mode(c) == LV_LABEL_LONG_WRAP;   // intended multi-line text
        bool dots = lv_label_get_long_mode(c) == LV_LABEL_LONG_DOT;
        if ((lines_added && !wrap_ok && !dots) || too_high || out_par) {
            printf("  ! %s (Seite %d): \"%s\"%s%s%s\n", scene, page, txt, lines_added && !wrap_ok && !dots ? " bricht um" : "",
                   too_high ? " zu hoch" : "", out_par ? " ragt aus dem Feld" : "");
            s_problems++;
        }
    }
}

// LVGL heap accounting (LV_MEM_CUSTOM -> sim_malloc). Note: on this 64-bit PC the objects are larger
// than on the 32-bit ESP32-C6 (pointers), so the numbers are an upper bound.
static size_t s_mem_cur, s_mem_max;
void *sim_malloc(size_t n)
{
    size_t *p = malloc(n + sizeof(size_t));
    if (!p) return NULL;
    *p = n;
    s_mem_cur += n;
    if (s_mem_cur > s_mem_max) s_mem_max = s_mem_cur;
    return p + 1;
}
void sim_free(void *q)
{
    if (!q) return;
    size_t *p = (size_t *)q - 1;
    s_mem_cur -= *p;
    free(p);
}
void *sim_realloc(void *q, size_t n)
{
    if (!q) return sim_malloc(n);
    size_t *p = (size_t *)q - 1, old = *p;
    size_t *r = realloc(p, n + sizeof(size_t));
    if (!r) return NULL;
    *r = n;
    s_mem_cur = s_mem_cur - old + n;
    if (s_mem_cur > s_mem_max) s_mem_max = s_mem_cur;
    return r + 1;
}

static void mem_note(const char *where)
{
    if (getenv("SIM_MEM")) printf("  LVGL-Speicher %-30s %6zu B, Spitze %6zu B\n", where, s_mem_cur, s_mem_max);
}

// Behaviour checks (not only pictures): a failed one counts as a problem like cut-off text
static void check(bool ok, const char *what)
{
    if (ok) return;
    printf("  ! Ablauf: %s\n", what);
    s_problems++;
}

static void scene(const char *name, int page, bool eyes)
{
    s_peek = !eyes;
    if (page != current_tile()) lv_obj_set_tile_id(s_tv, page, 0, LV_ANIM_OFF);
    s_hist_shown = -1;
    run_ms(1200);
    char n[64];
    snprintf(n, sizeof n, "%s", name);
    shot(n);
    check_labels(lv_scr_act(), name, page + 1);
    check_labels(lv_layer_top(), name, page + 1);
    mem_note(name);
}

// ---------------------------------------------------------------- fake data
static void feed(int i, int ago_min, uint8_t action, int secs, float l_from, float l_to, float r_from, float r_to)
{
    hub_feed_t *f = &g_feeds[i];
    memset(f, 0, sizeof *f);
    f->t_us = g_sim_us - (int64_t)ago_min * 60000000;
    f->unix_t = 1795000000 - ago_min * 60;
    f->action = action;
    f->secs = (uint16_t)secs;
    f->l_from = l_from; f->l_to = l_to; f->r_from = r_from; f->r_to = r_to;
    f->eaten_l = l_from - l_to; f->eaten_r = r_from - r_to;
}

static void watchdog(int sig)
{
    (void)sig;
    static const char m[] = "display_sim: haengt (Watchdog) - Backtrace:\n";
    write(2, m, sizeof m - 1);
    void *bt[32];
    backtrace_symbols_fd(bt, backtrace(bt, 32), 2);
    _exit(3);
}

int main(int argc, char **argv)
{
    if (argc > 1) s_out = argv[1];
    setvbuf(stdout, NULL, _IONBF, 0);
    signal(SIGALRM, watchdog);
    alarm(60);
    lv_init();
    static lv_disp_draw_buf_t db;
    lv_disp_draw_buf_init(&db, s_buf1, s_buf2, PW * 40);
    static lv_disp_drv_t dd;
    lv_disp_drv_init(&dd);
    dd.hor_res = PW;
    dd.ver_res = PH;
    dd.flush_cb = flush_cb;
    dd.draw_buf = &db;
    dd.sw_rotate = 1;
    lv_disp_drv_register(&dd);

    // paired feeder, lid closed, both bowls partly full
    g_have = true;
    g_dev = (hub_dev_info_t){.used = true, .ext = {0x4d, 0x3a}, .online = true, .battery_v = 5.6f, .left_g = 31.4f, .right_g = 52.0f,
                             .bowls = 2, .decoded = true, .rssi = -61, .beacons = 1830, .data_rx = 412, .hw = 12, .fw = 406,
                             .target_l = 40, .target_r = 60, .fill_l = 40, .fill_r = 60, .close_delay_ms = 4000};
    g_dev.last_seen_us = g_sim_us;
    feed(0, 12, 1, 94, 40.0f, 31.4f, 60.0f, 52.0f);
    feed(1, 95, 5, 30, 12.0f, 40.0f, 30.0f, 60.0f);
    feed(2, 180, 1, 260, 25.0f, 12.0f, 41.0f, 30.0f);
    feed(3, 300, 2, 8, 25.0f, 25.0f, 41.0f, 41.0f);
    feed(4, 410, 1, 1234, 60.0f, 25.0f, 60.0f, 41.0f);
    g_nfeeds = 5;
    snprintf(g_name, sizeof g_name, "%s", "Milow");

    ui_hub_init();
    mem_note("nach ui_hub_init");
    run_ms(300);

    // pages since 1.7.0: 0 Napf, 1 Ziel, 2 Verlauf, 3 Hub (the statistics pages are gone)
    scene("01_augen", 0, true);
    scene("02_napf", 0, false);
    scene("03_ziel", 1, false);
    lv_arc_set_value(s_knob, 200); knob_changed(NULL);
    scene("04_ziel_200g", 1, false);
    on_tara(NULL);   // first tap: asks
    scene("05_tara_frage", 1, false);
    on_tara(NULL);   // second tap: sent, counting down
    run_ms(1500);
    scene("05b_tara_laeuft", 1, false);
    s_tara_acked = true;   // the feeder confirms
    scene("05c_tara_ok", 1, false);
    scene("06_verlauf", 2, false);
    scene("09_hub", HUB_TILE, false);
    lv_obj_scroll_to_y(lv_tileview_get_tile_act(s_tv), 400, LV_ANIM_OFF);
    scene("09b_hub_unten", HUB_TILE, false);
    lv_obj_scroll_to_y(lv_tileview_get_tile_act(s_tv), 0, LV_ANIM_OFF);
    g_pair_rem = 117;
    scene("10_hub_koppeln", HUB_TILE, false);
    g_pair_rem = 0;
    g_net = NET_SETUP;
    scene("11_hub_wlan_einrichten", HUB_TILE, false);
    g_net = NET_CONNECTING;
    snprintf(g_ssid, sizeof g_ssid, "%s", "Sehr langer WLAN-Name 12345678");
    scene("12_hub_verbinde_langer_name", HUB_TILE, false);
    g_fail = 4;
    scene("12b_hub_wlan_nicht_erreichbar", HUB_TILE, false);
    g_fail = 0;
    g_net = NET_OFF;
    scene("12c_hub_ohne_wlan", HUB_TILE, false);
    g_net = NET_CONNECTED;
    // target page: no target set, "Ohne Ziel" asks first
    g_dev.target_l = 0;
    seg_update();
    scene("12d_ziel_ohne", 1, false);
    on_no_target(NULL);
    scene("12e_ziel_ohne_frage", 1, false);
    s_notarget_armed_until = 0;
    lv_label_set_text(s_lbl_notarget, "Ohne Ziel");
    lv_obj_set_style_bg_color(s_btn_notarget, lv_color_hex(C_BTN), 0);
    lv_obj_set_style_text_color(s_lbl_notarget, lv_color_hex(C_TEXT), 0);
    g_dev.target_l = 40;
    seg_update();
    // single bowl, big numbers
    g_dev.left_g = 1234; g_dev.target_l = 200;
    scene("14_napf_grosse_zahl", 0, false);
    g_dev.bowls = 1;
    scene("15_ein_napf", 0, false);
    g_dev.left_g = 31.4f; g_dev.right_g = 12.0f; g_dev.fill_l = 70; g_dev.target_l = 0;
    scene("15b_eine_schale_augen", 0, true);
    scene("15c_eine_schale_ziel", 1, false);
    g_dev.left_g = 1234; g_dev.target_l = 200;
    g_dev.bowls = 2; g_dev.left_g = 0; g_dev.right_g = 52;
    scene("16_augen_links_leer", 0, true);
    {   // since 1.10.7: Milow only sniffs at empty bowls - sad, after 10 times angry, a refill makes it good again.
        // Since 1.13.1 the mood shows only while he is at the bowl (instead of the excited big pupils).
        g_dev.left_g = 3.1f; g_dev.right_g = 1.6f; g_dev.target_l = 70; g_dev.target_r = 45; g_dev.fill_l = g_dev.fill_r = 0;   // 4.7 g: leftovers count as empty (1.12.1)
        s_peek = false;
        run_ms(600);
        check(s_mood == 0 && s_empty_sniffs == 0, "leere Schalen ohne Besuch: keine Stimmung");
        for (int v = 1; v <= 10; v++) {
            g_dev.lid_open = true; g_dev.lid_animal = true; run_ms(1500);   // a visit lasts seconds (refresh: once a second)
            if (v == 1) {
                check(s_mood == -1 && !s_excited, "erster Besuch an leeren Schalen: traurig statt zappelig");
                run_ms(800);
                check(s_eye[0].brow == BROW_SAD && s_eye[1].brow == BROW_SAD && s_eye[0].pw == 14, "traurig: Oberlid faellt nach aussen, grosse Pupillen");
                int p0 = s_eye[0].pdx; run_ms(1400);
                check(s_eye[0].pdx != p0 || s_eye[0].eoy != 3, "traurig ist eine Animation (Pupillen suchen, Augen sinken)");
                scene("20_augen_traurig", 0, true);
            }
            if (v == 9) check(s_mood == -1, "neunter Besuch: noch traurig");
            if (v == 10) {
                check(s_mood == 1 && !s_excited, "zehnter Besuch an leeren Schalen: wuetend statt zappelig");
                run_ms(800);
                check(s_eye[0].brow == BROW_ANGRY && s_eye[0].pw == 4, "wuetend: Oberlid faellt zur Nase, schmale Schlitze");
                scene("20b_augen_wuetend", 0, true);
            }
            g_dev.lid_open = false; g_dev.lid_animal = false; run_ms(1500);
            check(s_mood == 0 && s_empty_sniffs == v, "nach dem Besuch: keine Stimmung mehr, Zaehler zaehlt");
        }
        run_ms(800);
        check(s_eye[0].brow == 0 && s_eye[0].goal < 0.2f, "ohne Katze: Oberlid gerade, fast leere Schale = schmaler Schlitz wie immer");
        g_dev.right_g = 6.5f; run_ms(1200);   // 9.6 g in total: not empty, not yet a refill (gap against flickering around 5 g)
        g_dev.lid_open = true; g_dev.lid_animal = true; run_ms(1500);
        check(s_mood == 0 && s_excited, "9,6 g: Besuch mit Futter - zappelige Pupillen wie immer");
        g_dev.lid_open = false; g_dev.lid_animal = false; run_ms(1500);
        check(s_empty_sniffs == 10, "9,6 g: Zaehler bleibt");
        g_dev.right_g = 1.0f; run_ms(1200);
        g_dev.lid_open = true; g_dev.lid_animal = true; run_ms(1500);
        check(s_mood == 1, "wieder unter 5 g: beim naechsten Besuch gleich wuetend (Zaehler war noch da)");
        g_dev.lid_open = false; g_dev.lid_animal = false; run_ms(1500);
        g_dev.right_g = 44; run_ms(600);
        check(s_mood == 0 && s_empty_sniffs == 0, "nachgefuellt (ab 10 g): Stimmung vergessen");
        g_dev.lid_open = true; g_dev.lid_animal = true; run_ms(1500);
        check(s_mood == 0 && s_excited, "nach dem Nachfuellen: Besuch wieder mit zappeligen Pupillen");
        g_dev.lid_open = false; g_dev.lid_animal = false; run_ms(1500);
        run_ms(800);
        check(s_eye[0].brow == 0 && s_eye[1].brow == 0, "Oberlid wieder gerade");
        g_dev.left_g = 0; g_dev.right_g = 52; g_dev.target_l = 40; g_dev.target_r = 0;
    }
    g_dev.online = false; g_dev.decoded = false;
    scene("17_napf_offline", 0, false);
    g_have = false;
    scene("18_nicht_gekoppelt", 0, false);
    scene("19_hub_ohne_napf", HUB_TILE, false);
    on_learn(NULL);                                         // no feeder: nothing starts
    check(hub_learn_remaining() == 0, "Chip anlernen ohne Napf darf nicht starten");
    s_rot = 1; apply_rotation();
    g_have = true; g_dev.online = true; g_dev.decoded = true; g_dev.left_g = 31.4f;
    scene("20_gedreht_augen", 0, true);
    if (getenv("SIM_MEM")) printf("  Auge L cur %.2f goal %.2f, R cur %.2f goal %.2f\n", s_eye[0].cur, s_eye[0].goal, s_eye[1].cur, s_eye[1].goal);

    // since 1.4.0: lock with countdown, a second feeder (dog)
    s_rot = 0; apply_rotation();
    lock_apply(true);                                       // 15 s without touch: locked again
    lv_label_set_text_fmt(s_lock_lbl, T("Halten  %d"), 3);          // finger held for about 2 s
    lv_obj_clear_flag(s_lock_lbl, LV_OBJ_FLAG_HIDDEN);
    lv_obj_center(s_lock_lbl);
    scene("21_sperre_countdown", 0, true);
    lv_obj_add_flag(s_lock_lbl, LV_OBJ_FLAG_HIDDEN);
    g_have2 = true;
    g_pet2 = true;
    g_dev2 = g_dev; g_dev2.ext[0] = 0x51; g_dev2.left_g = 140; g_dev2.right_g = 0; g_dev2.target_l = 250; g_dev2.bowls = 1;
    select_feeder(1);                                       // swipe on the eyes: next feeder, its name for a moment
    scene("23_zweiter_napf_name", 0, true);
    run_ms(3000);                                           // the name disappears again
    scene("24_zweiter_napf_hub", HUB_TILE, false);
    select_feeder(1);
    scene("25_zurueck_napf_1", 0, true);
    run_ms(3000);
    g_aayla_at1 = true;                                      // Aayla also eats at feeder 1
    lock_apply(true);
    select_feeder(1);
    select_feeder(1);                                       // round trip: the name of feeder 1 with both animals
    scene("28_napf1_zwei_tiere_name", 0, true);
    run_ms(3000);
    lock_apply(false);
    g_aayla_at1 = false;

    // since 1.7.0: chip learning and the app switch on the hub page (the board works without the app)
    on_learn(NULL);                                         // tap: 120 s window for animal 1
    check(hub_learn_remaining() == LEARN_S, "Chip anlernen startet nicht");
    scene("30_hub_chip_anlernen", HUB_TILE, false);
    check(!lv_obj_has_flag(s_card_learn, LV_OBJ_FLAG_HIDDEN), "Anleitung zum Anlernen fehlt");
    check(learn_busy(), "Anzeige wuerde waehrend des Anlernens zu den Augen springen");
    on_learn(NULL);                                         // second tap: stops
    check(hub_learn_remaining() == 0, "Zweites Tippen stoppt das Anlernen nicht");
    run_ms(600);
    check(lv_obj_has_flag(s_card_learn, LV_OBJ_FLAG_HIDDEN), "Anleitung bleibt nach dem Stopp stehen");
    run_ms(3000);                                           // toast gone
    snprintf(g_name, sizeof g_name, "%s", "");             // no animal 1 yet: the chip creates "Milow"
    on_learn(NULL);
    scene("30b_hub_chip_anlernen_ohne_tier", HUB_TILE, false);
    sim_learn_chip(0x01);                                   // the animal comes to the feeder
    scene("31_hub_chip_gelernt", HUB_TILE, false);
    check(s_learned_until > 0 && !s_learning, "Chip gelernt wird nicht erkannt");
    run_ms(LEARNED_MS);
    check(lv_obj_has_flag(s_card_learn, LV_OBJ_FLAG_HIDDEN), "\"Chip gelernt\" verschwindet nicht nach 10 s");
    snprintf(g_name, sizeof g_name, "%s", "Prinzessin Schnurrhäschen");   // long name with umlauts
    on_learn(NULL);
    scene("31b_hub_chip_anlernen_langer_name", HUB_TILE, false);
    sim_learn_chip(0x01);                                   // the same chip again: the hub event counts
    scene("31c_hub_chip_gelernt_langer_name", HUB_TILE, false);
    check(s_learned_until > 0, "Derselbe Chip noch einmal gelernt wird nicht erkannt");
    run_ms(LEARNED_MS);
    on_learn(NULL);
    g_learn_until = g_sim_us + 300000;                     // window runs out without a chip
    run_ms(1200);
    check(!s_learning && !s_learned_until && lv_obj_has_flag(s_card_learn, LV_OBJ_FLAG_HIDDEN), "Ablauf ohne Chip wird nicht erkannt");
    run_ms(3000);
    snprintf(g_name, sizeof g_name, "%s", "Milow");

    g_app = false;                                          // app switched off: no Wi-Fi at all
    g_net = NET_OFF;
    scene("32_hub_app_aus", HUB_TILE, false);
    on_wifi_setup(NULL);                                    // long press on the Wi-Fi text: only a hint
    check(g_setup_restarts == 0, "WLAN-Setup startet, obwohl die App aus ist");
    run_ms(3000);
    on_app(NULL);                                           // first tap: asks
    scene("33_hub_app_frage", HUB_TILE, false);
    check(g_app_restarts < 0, "App-Schalter schaltet schon beim ersten Tippen");
    on_app(NULL);                                           // second tap within 4 s: on, restart
    check(g_app_restarts == 1, "App-Schalter schaltet beim zweiten Tippen nicht ein");
    run_ms(3000);
    g_app_restarts = -1;
    on_app(NULL);
    run_ms(4500);                                           // no second tap: the question goes away
    on_app(NULL);
    check(g_app_restarts < 0, "Rueckfrage des App-Schalters laeuft nicht ab");
    g_app = true;
    g_net = NET_CONNECTED;
    s_app_armed_until = 0;
    run_ms(600);
    on_app(NULL);
    scene("33b_hub_app_an_frage", HUB_TILE, false);
    on_app(NULL);
    check(g_app_restarts == 0, "App-Schalter schaltet beim zweiten Tippen nicht aus");
    run_ms(3000);

    printf("%d Bilder in %s, %d Problem(e) (Text, Ablauf), LVGL-Speicher Spitze %zu B (64-Bit-PC, auf dem C6 weniger)\n",
           s_shots, s_out, s_problems, s_mem_max);
    // The board has a fixed 48 KB LVGL pool. Firmware 1.4.0 peaked at 52 693 B here and runs; the first 1.5.0 build
    // peaked at 58 119 B and froze the board at start-up (02.12.2026). 1.6.0 peaked at 53 508 B; 1.7.0 dropped the
    // pages "Statistik" and "Heute" and peaks at 43 784 B. Budget: that peak + 1.5 KB, so a change that needs
    // noticeably more LVGL memory shows up here first (raise it on purpose, never above 54 000 B).
    const size_t budget = 45300;
    if (s_mem_max > budget) printf("  ! LVGL-Speicher ueber dem Budget (%zu > %zu B): auf dem Board droht ein Haenger beim Start\n", s_mem_max, budget);
    return s_problems || s_mem_max > budget ? 1 : 0;
}
