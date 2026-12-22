// HTTP API of the web app, Home Assistant and curl - full description: docs/API.md (the list moved there in 1.13.6).
// Writes (non-GET) need the same origin and, when access protection is on, the token: web_marked().
#include "diary.h"
#include "health.h"
#include "web_util.h"
#include "guard.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "ui_hub.h"
#include "fill.h"
#include "lang.h"
#include "store2.h"
#include "nvs.h"
#include "memwatch.h"
#include "esp_heap_caps.h"
#include "web.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "cJSON.h"
#include "esp_app_desc.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "hub.h"
#include "catlog.h"
#include "settings.h"
#include "net.h"
#include "catinfo.h"
#include "pets.h"
#include "mqtt_ha.h"
#include "lwip/sockets.h"
#include "storage.h"
#include "ota.h"
#include "radio.h"

static const char *TAG = "web";
#ifndef OCF_VARIANT
#define OCF_VARIANT "milow"   // the light builds set "light-c5" / "light-c6"
#endif

#define EMBED(name) \
    extern const uint8_t name##_start[] asm("_binary_" #name "_start"); \
    extern const uint8_t name##_end[] asm("_binary_" #name "_end");
EMBED(index_html_gz)   // the app, gzip only since 1.15.0 (tools/web_pack.py, called by main/CMakeLists.txt)
EMBED(app_tag)         // 8 hex digits, tag of that app (NUL-terminated)
EMBED(manifest_webmanifest)
EMBED(icon_180_png)
EMBED(icon_512_png)

// ---------------------------------------------------------------- helpers
static esp_err_t send_json(httpd_req_t *req, cJSON *j)
{
    char *s = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (!s) return httpd_resp_send_500(req);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t r = httpd_resp_sendstr(req, s);
    free(s);
    return r;
}

// Reads the whole request body into buf (NUL-terminated). false when it is longer than n-1 bytes
// or the connection breaks - never silently cut.
static bool read_body(httpd_req_t *req, char *buf, size_t n)
{
    if (req->content_len >= n) return false;
    size_t got = 0;
    int timeouts = 0;
    const int64_t until = esp_timer_get_time() + 30000000;   // a byte every 14 s must not hold httpd for minutes
    while (got < req->content_len) {
        int r = httpd_req_recv(req, buf + got, req->content_len - got);
        if (esp_timer_get_time() > until) return false;
        if (r == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 3) continue;
        if (r <= 0) return false;
        got += (size_t)r;
    }
    buf[got] = 0;
    return true;
}

// cJSON parses recursively (deep nesting overflows the 6 KB httpd stack), and a flat 2 KB "[0,0,...]" makes ~1000 nodes
// (~48 KB heap). Ours: <= 3 levels, ~90 values (6 med plans); deeper than 8 or over 192 values is refused unparsed.
static bool too_deep(const char *s)
{
    int d = 0, n = 0;
    bool str = false;
    for (; *s; s++) {
        if (str) { if (*s == '\\' && s[1]) s++; else if (*s == '"') str = false; continue; }
        if (*s == '"') str = true;
        else if (*s == '{' || *s == '[') { if (++d > 8 || ++n > 192) return true; }
        else if (*s == '}' || *s == ']') d--;
        else if (*s == ',' && ++n > 192) return true;
    }
    return false;
}

static cJSON *read_json(httpd_req_t *req)
{
    char buf[256];
    return read_body(req, buf, sizeof buf) && !too_deep(buf) ? cJSON_Parse(buf) : NULL;
}

static char s_io[1024];   // shared transfer buffer: httpd runs one request at a time, RAM is tight

// ---- exported for the modules with their own handlers (web_util.h)
esp_err_t web_send_json(httpd_req_t *req, cJSON *j) { return send_json(req, j); }
bool web_read_body(httpd_req_t *req, char *buf, size_t n) { return read_body(req, buf, n); }
cJSON *web_read_json(httpd_req_t *req, size_t max)
{
    if (max > 2048) max = 2048;
    if (req->content_len >= max) return NULL;
    char *buf = malloc(req->content_len + 1);   // what came, not the maximum: RAM is tight
    if (!buf) return NULL;
    cJSON *j = read_body(req, buf, req->content_len + 1) && !too_deep(buf) ? cJSON_Parse(buf) : NULL;
    free(buf);
    return j;
}
int web_query_int(httpd_req_t *req, const char *key, int def)
{
    char q[96], v[16];
    if (httpd_req_get_url_query_str(req, q, sizeof q) == ESP_OK && httpd_query_key_value(q, key, v, sizeof v) == ESP_OK)
        return atoi(v);
    return def;
}

// Feeder of a request: ?dev=N (0-based), else the first paired feeder (0 if none)
static int query_dev(httpd_req_t *req)
{
    char q[64], v[8];
    if (httpd_req_get_url_query_str(req, q, sizeof q) == ESP_OK && httpd_query_key_value(q, "dev", v, sizeof v) == ESP_OK) {
        int d = atoi(v);
        if (d >= 0 && d < HUB_MAX_DEVS) return d;
    }
    int f = hub_dev_next(HUB_MAX_DEVS - 1, 1);
    return f < 0 ? 0 : f;
}

// Animal of a request: ?pet=N (0-based), else the first animal (0 if none)
int web_query_pet(httpd_req_t *req)
{
    char q[64], v[8];
    if (httpd_req_get_url_query_str(req, q, sizeof q) == ESP_OK && httpd_query_key_value(q, "pet", v, sizeof v) == ESP_OK) {
        int p = atoi(v);
        if (p >= 0 && p < PETS_MAX) return p;
    }
    for (int i = 0; i < PETS_MAX; i++) if (catinfo_pet_exists(i)) return i;
    return 0;
}

static bool kcal_on(void)
{
    settings_t s;
    settings_get(&s);
    return s.kcal_on;
}

// Feeder in a JSON body ("dev"), else as query_dev
static int body_dev(httpd_req_t *req, cJSON *in)
{
    cJSON *d = in ? cJSON_GetObjectItem(in, "dev") : NULL;
    if (cJSON_IsNumber(d) && d->valueint >= 0 && d->valueint < HUB_MAX_DEVS) return d->valueint;
    return query_dev(req);
}

static const char *species_name(uint8_t s) { return s == PET_DOG ? "dog" : "cat"; }

static double round1(float v) { return ((int)(v * 10.0f + (v < 0 ? -0.5f : 0.5f))) / 10.0; }

static const char *delay_name(uint16_t ms)
{
    switch (ms) {
    case 0: return "fast";
    case 4000: return "normal";
    case 20000: return "slow";
    default: return "unknown";
    }
}

// ---------------------------------------------------------------- static files
static esp_err_t send_blob(httpd_req_t *req, const char *type, const uint8_t *start, const uint8_t *end, bool cache)
{
    httpd_resp_set_type(req, type);
    httpd_resp_set_hdr(req, "Cache-Control", cache ? "max-age=86400" : "no-cache");
    // EMBED_TXTFILES appends a NUL byte; binary files do not
    size_t len = end - start;
    if (strcmp(type, "image/png") != 0 && len && start[len - 1] == 0) len--;
    return httpd_resp_send(req, (const char *)start, len);
}

static esp_err_t h_setup_page(httpd_req_t *req);

// Did this request come in over the setup network (access point)? Then "/" is the Wi-Fi page.
static bool via_setup_net(httpd_req_t *req)
{
    if (net_state() == NET_SETUP) return true;
    uint32_t ap = net_setup_ip();
    if (!ap) return false;
    struct sockaddr_storage a;
    socklen_t n = sizeof a;
    if (getsockname(httpd_req_to_sockfd(req), (struct sockaddr *)&a, &n) != 0) return false;
    if (a.ss_family == AF_INET) return ((struct sockaddr_in *)&a)->sin_addr.s_addr == ap;
#if LWIP_IPV6
    if (a.ss_family == AF_INET6) {   // the server listens on IPv6, IPv4 clients appear as ::ffff:a.b.c.d
        const struct sockaddr_in6 *s6 = (const struct sockaddr_in6 *)&a;
        uint32_t v4;
        memcpy(&v4, &s6->sin6_addr.s6_addr[12], 4);
        return s6->sin6_addr.s6_addr[10] == 0xff && s6->sin6_addr.s6_addr[11] == 0xff && v4 == ap;
    }
#endif
    return false;
}

static esp_err_t h_index(httpd_req_t *req)
{
    if (via_setup_net(req)) return h_setup_page(req);
    // since 1.15.0 the browser keeps the app for a week and starts without the board; after an update the app sees another
    // `app` in /api/state and renews itself. A reload asks with If-None-Match: 304 instead of 90 KB.
    char etag[12], have[64] = "";
    snprintf(etag, sizeof etag, "\"%.8s\"", (const char *)app_tag_start);
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "max-age=604800");
    httpd_resp_set_hdr(req, "ETag", etag);
    if (httpd_req_get_hdr_value_str(req, "If-None-Match", have, sizeof have) == ESP_OK && strstr(have, etag)) {
        httpd_resp_set_status(req, "304 Not Modified");
        return httpd_resp_send(req, NULL, 0);
    }
    httpd_resp_set_hdr(req, "Content-Encoding", "gzip");   // every browser takes it
    return httpd_resp_send(req, (const char *)index_html_gz_start, index_html_gz_end - index_html_gz_start);
}
static esp_err_t h_manifest(httpd_req_t *req)
{
    return send_blob(req, "application/manifest+json", manifest_webmanifest_start, manifest_webmanifest_end, true);
}
static esp_err_t h_icon180(httpd_req_t *req) { return send_blob(req, "image/png", icon_180_png_start, icon_180_png_end, true); }
static esp_err_t h_icon512(httpd_req_t *req) { return send_blob(req, "image/png", icon_512_png_start, icon_512_png_end, true); }

// ---------------------------------------------------------------- API
static esp_err_t h_state(httpd_req_t *req)
{
    const int dev = query_dev(req);
    hub_dev_info_t d;
    bool have = hub_get_dev(dev, &d);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "dev", dev);
    pets_summary_t sum;
    pets_summary(&sum);
    cJSON *list = cJSON_AddArrayToObject(j, "devs");   // all paired feeders with the animals that eat there
    for (int i = 0; i < HUB_MAX_DEVS; i++) {
        hub_dev_info_t x;
        if (!hub_get_dev(i, &x)) continue;
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "dev", i);
        cJSON_AddBoolToObject(o, "online", x.online);
        cJSON *pa = cJSON_AddArrayToObject(o, "pets");   // animals that ate here in the last 14 days
        for (int p = 0; p < PETS_MAX; p++)
            if ((sum.dev[i].pets & sum.pets) >> p & 1) cJSON_AddItemToArray(pa, cJSON_CreateNumber(p));
        cJSON_AddItemToArray(list, o);
    }
    cJSON *pl = cJSON_AddArrayToObject(j, "pets");   // all animals with today's figures
    const bool kon = kcal_on();
    for (int p = 0; p < PETS_MAX; p++) {
        if (!(sum.pets >> p & 1)) continue;
        char name[CATINFO_NAME_MAX];
        catinfo_get_name(p, name, sizeof name);
        pet_t pp;
        pets_get(p, &pp);
        const pets_day_t *pd = &sum.pet[p];
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "pet", p);
        cJSON_AddStringToObject(o, "name", name);
        cJSON_AddStringToObject(o, "species", species_name(pp.species));
        cJSON_AddBoolToObject(o, "photo", catinfo_photo_len(p, CATINFO_JPG) > 0);
        cJSON_AddNumberToObject(o, "g_today", pd->g10 / 10.0);
        cJSON_AddNumberToObject(o, "meals_today", pd->meals);
        cJSON_AddNumberToObject(o, "last_t", pd->last_t);
        cJSON_AddNumberToObject(o, "last_dev", pd->last_dev);
        if (kon) {
            cJSON_AddNumberToObject(o, "kcal_today", pd->kcal10 / 10.0);
            cJSON_AddBoolToObject(o, "kcal_known", pd->known);
            cJSON_AddNumberToObject(o, "kcal_goal", pets_goal(p));
        }
        cJSON_AddItemToArray(pl, o);
    }
    cJSON_AddBoolToObject(j, "kcal_on", kon);
    // changes with every change of names, photos, profiles, food, own sorts or chips: the app reloads /api/cat and /api/food only then
    cJSON_AddNumberToObject(j, "v", catinfo_version() + pets_version() + catinfo_chips_version() + health_extras_version() +
                                       health_med_version() + health_litter_version());
    cJSON_AddStringToObject(j, "app", (const char *)app_tag_start);   // tag of the embedded app (h_index)
    cJSON_AddBoolToObject(j, "paired", have);
    cJSON_AddBoolToObject(j, "online", have && d.online);
    cJSON_AddBoolToObject(j, "decoded", have && d.decoded);
    cJSON_AddBoolToObject(j, "need_restart", have && d.need_restart);
    cJSON_AddNumberToObject(j, "battery_v", have ? round1(d.battery_v) : 0);
    cJSON_AddNumberToObject(j, "fw", have ? d.fw : 0);
    const bool big = have && d.bowls == 1;   // one big bowl: weight of both load cells
    const float lg = have ? fmaxf(0, d.left_g - d.zero_l) : 0, rg = have ? fmaxf(0, d.right_g - d.zero_r) : 0;
    cJSON_AddNumberToObject(j, "bowls", have && d.bowls ? d.bowls : 2);
    cJSON_AddNumberToObject(j, "left_g", round1(big ? lg + rg : lg));
    cJSON_AddNumberToObject(j, "right_g", big ? 0 : round1(rg));
    cJSON_AddNumberToObject(j, "target_l", have ? d.target_l : 0);
    cJSON_AddNumberToObject(j, "target_r", have ? d.target_r : 0);
    cJSON_AddBoolToObject(j, "lid_open", have && d.lid_open);
    cJSON_AddStringToObject(j, "close_delay", have ? delay_name(d.close_delay_ms) : "unknown");
    cJSON_AddNumberToObject(j, "tare_acks", hub_tare_acks());
    cJSON_AddNumberToObject(j, "pairing", hub_pairing_remaining());
    if (kon) {   // this feeder: all own animals together
        cJSON_AddNumberToObject(j, "kcal_today", sum.dev[dev].kcal10 / 10.0);
        cJSON_AddBoolToObject(j, "kcal_known", sum.dev[dev].known);
    }
    cJSON_AddNumberToObject(j, "now", (double)time(NULL));
    cJSON_AddStringToObject(j, "version", ota_version());   // firmware of the hub
    return send_json(req, j);
}

// Streams the persistent history (newest first) as a JSON array, in chunks.
// Optional ?limit=N (default 3000, about a year of normal use).
static esp_err_t h_events(httpd_req_t *req)
{
    float zero[HUB_MAX_DEVS][2] = {0};   // tara per feeder
    for (int i = 0; i < HUB_MAX_DEVS; i++) {
        hub_dev_info_t d;
        if (hub_get_dev(i, &d)) { zero[i][0] = d.zero_l; zero[i][1] = d.zero_r; }
    }
    int limit = 3000;
    char q[32], v[12];
    if (httpd_req_get_url_query_str(req, q, sizeof q) == ESP_OK && httpd_query_key_value(q, "limit", v, sizeof v) == ESP_OK)
        limit = atoi(v) > 0 && atoi(v) < 3000 ? atoi(v) : limit;

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    static catlog_entry_t batch[16];   // static: httpd stack (6 KB); text out through s_io (1.13.6: no 9.6 KB buffer)
    uint32_t skip = 0, sent = 0;   // skip: places consumed, sent: entries written (comma)
    size_t pos = 1;
    s_io[0] = '[';
    while (skip < (uint32_t)limit) {
        int want = limit - skip < 16 ? limit - skip : 16;
        uint32_t used;
        int n = storage_read(batch, want, skip, &used);
        if (!used) break;   // the SD archive gives at most 16 at a time: only "nothing consumed" is the end
        for (int i = 0; i < n; i++) {
            const catlog_entry_t *e = &batch[i];
            const int di = e->dev < HUB_MAX_DEVS ? e->dev : 0;
            const float zl = zero[di][0], zr = zero[di][1];
            float lf = fmaxf(0, e->l_from - zl), lt = fmaxf(0, e->l_to - zl);
            float rf = fmaxf(0, e->r_from - zr), rt = fmaxf(0, e->r_to - zr);
            if (e->big_bowl) { lf += rf; lt += rt; rf = rt = 0; }   // one big bowl on both load cells
            char refill[16] = "";   // since 1.10.4: refilled during the visit (bits, see catlog_entry_t.refill)
            if (e->refill) snprintf(refill, sizeof refill, ",\"refill\":%u", e->refill);
            char chip[32] = "";
            if (e->chip[0] | e->chip[1] | e->chip[2] | e->chip[3] | e->chip[4] | e->chip[5] | e->chip[6])
                snprintf(chip, sizeof chip, ",\"chip\":\"%02x%02x%02x%02x%02x%02x%02x\"", e->chip[0], e->chip[1],
                         e->chip[2], e->chip[3], e->chip[4], e->chip[5], e->chip[6]);
            if (pos + 200 > sizeof s_io && httpd_resp_send_chunk(req, s_io, pos) != ESP_OK) return ESP_FAIL;   // <= ~170 B
            if (pos + 200 > sizeof s_io) pos = 0;                                                               // each
            pos += snprintf(s_io + pos, sizeof s_io - pos,
                            "%s{\"t\":%lld,\"dev\":%d,\"pet\":%d,\"action\":%u,\"secs\":%u,\"l_from\":%.1f,\"l_to\":%.1f,\"r_from\":%.1f,\"r_to\":%.1f%s%s%s}",
                            sent++ ? "," : "", (long long)e->unix_t, di, pets_meal_pet(e), e->action, e->secs, lf, lt, rf, rt,
                            e->big_bowl ? ",\"big\":1" : "", chip, refill);
        }
        skip += used;
    }
    s_io[pos++] = ']';
    if (httpd_resp_send_chunk(req, s_io, pos) != ESP_OK) return ESP_FAIL;
    return httpd_resp_send_chunk(req, NULL, 0);
}

static esp_err_t h_tare(httpd_req_t *req)
{
    uint32_t before = hub_tare_acks();
    cJSON *in = read_json(req);
    bool ok = hub_cmd_zero(body_dev(req, in), 3);
    cJSON_Delete(in);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ok", ok);
    cJSON_AddNumberToObject(j, "tare_acks", before);
    return send_json(req, j);
}

static esp_err_t h_target(httpd_req_t *req)
{
    cJSON *in = read_json(req);
    cJSON *bowl = in ? cJSON_GetObjectItem(in, "bowl") : NULL;
    cJSON *grams = in ? cJSON_GetObjectItem(in, "grams") : NULL;
    bool ok = false;
    if (cJSON_IsNumber(bowl) && cJSON_IsNumber(grams) && grams->valuedouble >= 0 && grams->valuedouble <= 500)
        ok = hub_cmd_target(body_dev(req, in), bowl->valueint ? 1 : 0, (float)grams->valuedouble);
    cJSON_Delete(in);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ok", ok);
    return send_json(req, j);
}

// Fill targets from the daily goal (since 1.10.0): GET/POST /api/fill?dev=N, POST {on, can_g}
static esp_err_t send_fill(httpd_req_t *req, int dev)
{
    fill_cfg_t c;
    fill_cfg_get(dev, &c);
    fill_plan_t p;
    const bool ok = fill_plan(dev, &p);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "dev", dev);
    cJSON_AddBoolToObject(j, "on", c.on);
    cJSON_AddNumberToObject(j, "can_g", c.can_g);
    cJSON_AddBoolToObject(j, "ok", ok);
    if (!ok) cJSON_AddStringToObject(j, "why", p.why ? p.why : "");
    cJSON_AddNumberToObject(j, "pet", p.pet);
    cJSON_AddNumberToObject(j, "wet_bowl", p.wet_bowl);
    cJSON_AddNumberToObject(j, "goal", p.goal);
    if (ok) {
        cJSON_AddNumberToObject(j, "wet_g", p.wet_g);
        cJSON_AddNumberToObject(j, "wet_kcal", p.wet_kcal);
        cJSON_AddNumberToObject(j, "dry_g", p.dry_g);
        cJSON_AddNumberToObject(j, "dry_kcal", p.dry_kcal);
        cJSON_AddNumberToObject(j, "wet_now", p.wet_now);       // since 1.10.5: targets for now (what is sent)
        cJSON_AddNumberToObject(j, "dry_now", p.dry_now);
        cJSON_AddNumberToObject(j, "eaten_kcal", (p.eaten_kcal10 + 5) / 10);
    }
    return send_json(req, j);
}

static esp_err_t h_fill_get(httpd_req_t *req) { return send_fill(req, query_dev(req)); }

static esp_err_t h_fill_set(httpd_req_t *req)
{
    cJSON *in = read_json(req);
    const int dev = body_dev(req, in);
    fill_cfg_t c;
    fill_cfg_get(dev, &c);
    cJSON *on = in ? cJSON_GetObjectItem(in, "on") : NULL, *can = in ? cJSON_GetObjectItem(in, "can_g") : NULL;
    bool ok = in && (on || can);
    if (ok && on) { ok = cJSON_IsBool(on); if (ok) c.on = cJSON_IsTrue(on); }
    if (ok && can) { ok = cJSON_IsNumber(can) && can->valuedouble >= FILL_CAN_MIN && can->valuedouble <= FILL_CAN_MAX; if (ok) c.can_g = (uint16_t)can->valuedouble; }
    ok = ok && fill_cfg_set(dev, &c);
    cJSON_Delete(in);
    if (!ok) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Angaben ungueltig (on, can_g 20...500)");
    fill_tick();   // send right away (on) / show the plain target again (off)
    return send_fill(req, dev);
}

// Test of the web guard at the failure case (since 1.10.0): POST {"secs": 1...300} blocks the web server that long.
// Only while firmware updates over Wi-Fi are allowed (the same people may restart the board anyway).
static esp_err_t h_selftest_hang(httpd_req_t *req)
{
    cJSON *in = read_json(req);
    cJSON *v = in ? cJSON_GetObjectItem(in, "secs") : NULL;
    const int secs = cJSON_IsNumber(v) ? v->valueint : 0;
    cJSON_Delete(in);
    settings_t st;
    settings_get(&st);
    if (!st.ota_allowed || secs < 1 || secs > 300) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "secs 1...300, nur mit Updates erlaubt");
    ESP_LOGW(TAG, "self test: web server blocked for %d s", secs);
    vTaskDelay(pdMS_TO_TICKS(secs * 1000));
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ok", true);
    return send_json(req, j);
}

static esp_err_t h_bowls(httpd_req_t *req)
{
    cJSON *in = read_json(req);
    cJSON *b = in ? cJSON_GetObjectItem(in, "bowls") : NULL;
    bool ok = cJSON_IsNumber(b) && hub_cmd_bowls(body_dev(req, in), (uint8_t)b->valueint);
    cJSON_Delete(in);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ok", ok);
    return send_json(req, j);
}

// Diagnosis: recent hub events, and asking the feeder for a message type (POST {"type": 9})
static esp_err_t h_log(httpd_req_t *req)
{
    cJSON *j = cJSON_CreateArray();
    char line[96];
    const int n = hub_log_get(0, NULL, 0);
    for (int i = 0; i < n; i++) {
        hub_log_get(i, line, sizeof line);
        cJSON_AddItemToArray(j, cJSON_CreateString(line));
    }
    return send_json(req, j);
}

static esp_err_t h_get(httpd_req_t *req)
{
    cJSON *in = read_json(req);
    cJSON *t = in ? cJSON_GetObjectItem(in, "type") : NULL;
    cJSON *sub = in ? cJSON_GetObjectItem(in, "sub") : NULL;
    bool ok = cJSON_IsNumber(t) && t->valueint > 0 && t->valueint < 0x40 &&
              (cJSON_IsNumber(sub) ? hub_cmd_get_sub(body_dev(req, in), (uint8_t)t->valueint, sub->valueint & 0xff)
                                   : hub_cmd_get(body_dev(req, in), (uint8_t)t->valueint));
    cJSON_Delete(in);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ok", ok);
    return send_json(req, j);
}

static esp_err_t h_close_delay(httpd_req_t *req)
{
    cJSON *in = read_json(req);
    cJSON *mode = in ? cJSON_GetObjectItem(in, "mode") : NULL;
    int ms = -1;
    if (cJSON_IsString(mode)) {
        if (!strcmp(mode->valuestring, "fast")) ms = 0;
        else if (!strcmp(mode->valuestring, "normal")) ms = 4000;
        else if (!strcmp(mode->valuestring, "slow")) ms = 20000;
    }
    const int dev = body_dev(req, in);
    cJSON_Delete(in);
    bool ok = ms >= 0 && hub_cmd_close_delay(dev, (uint16_t)ms);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ok", ok);
    return send_json(req, j);
}

// ---------------------------------------------------------------- display settings
static void add_hhmm(cJSON *j, const char *k, uint16_t m)
{
    char b[12];
    snprintf(b, sizeof b, "%02u:%02u", (m / 60) % 24, m % 60);
    cJSON_AddStringToObject(j, k, b);
}

static void get_hhmm(cJSON *in, const char *k, uint16_t *m)
{
    cJSON *v = cJSON_GetObjectItem(in, k);
    unsigned h, mi;
    if (cJSON_IsString(v) && sscanf(v->valuestring, "%u:%u", &h, &mi) == 2 && h < 24 && mi < 60) *m = h * 60 + mi;
}

static void get_bool(cJSON *in, const char *k, bool *b)
{
    cJSON *v = cJSON_GetObjectItem(in, k);
    if (cJSON_IsBool(v)) *b = cJSON_IsTrue(v);
}

static esp_err_t send_settings(httpd_req_t *req)
{
    settings_t s;
    settings_get(&s);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "brightness", s.brightness);
    cJSON_AddBoolToObject(j, "night_on", s.night_on);
    add_hhmm(j, "night_from", s.night_from);
    add_hhmm(j, "night_to", s.night_to);
    cJSON_AddBoolToObject(j, "wet_l", s.wet[0]);
    cJSON_AddBoolToObject(j, "wet_r", s.wet[1]);
    cJSON_AddBoolToObject(j, "sd_archive", s.sd_archive);
    cJSON_AddBoolToObject(j, "ota_allowed", s.ota_allowed);
    cJSON_AddBoolToObject(j, "kcal_on", s.kcal_on);
    cJSON_AddBoolToObject(j, "med_on", settings_med_on());   // since 1.7.0 (nvs2)
    cJSON_AddBoolToObject(j, "app_on", net_app_on());
    cJSON_AddBoolToObject(j, "display_flip", ui_hub_flipped());   // since 1.10.1
    cJSON_AddStringToObject(j, "lang", lang_code());               // since 1.13.0: display + MQTT names
    return send_json(req, j);
}

static esp_err_t h_settings_get(httpd_req_t *req) { return send_settings(req); }

static esp_err_t h_settings_set(httpd_req_t *req)
{
    cJSON *in = read_json(req);
    if (!in) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "JSON ungueltig");   // not "saved" when nothing was
    {
        settings_t s;
        settings_get(&s);
        cJSON *b = cJSON_GetObjectItem(in, "brightness");
        if (cJSON_IsNumber(b)) s.brightness = b->valueint < 5 ? 5 : b->valueint > 100 ? 100 : b->valueint;
        get_bool(in, "night_on", &s.night_on);
        get_hhmm(in, "night_from", &s.night_from);
        get_hhmm(in, "night_to", &s.night_to);
        get_bool(in, "wet_l", &s.wet[0]);
        get_bool(in, "wet_r", &s.wet[1]);
        get_bool(in, "sd_archive", &s.sd_archive);
        get_bool(in, "ota_allowed", &s.ota_allowed);
        get_bool(in, "kcal_on", &s.kcal_on);
        cJSON *df = cJSON_GetObjectItem(in, "display_flip");
        if (cJSON_IsBool(df)) ui_hub_set_flipped(cJSON_IsTrue(df));
        cJSON *lg = cJSON_GetObjectItem(in, "lang");   // since 1.13.0: stored, applied by a restart
        if (cJSON_IsString(lg) && strcmp(lg->valuestring, lang_code()) && lang_set_code(lg->valuestring)) ota_restart_soon();
        cJSON *mo = cJSON_GetObjectItem(in, "med_on");
        if (cJSON_IsBool(mo)) settings_set_med_on(cJSON_IsTrue(mo));
        settings_set(&s);
        storage_settings_changed();
        cJSON_Delete(in);
    }
    return send_settings(req);
}

// ---------------------------------------------------------------- SD card, firmware
static esp_err_t h_storage(httpd_req_t *req)
{
    storage_info_t si;
    storage_info(&si);
    settings_t s;
    settings_get(&s);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "sd", si.mounted);
    cJSON_AddNumberToObject(j, "sd_total_mb", (double)(si.total_bytes / (1024 * 1024)));
    cJSON_AddNumberToObject(j, "sd_free_mb", (double)(si.free_bytes / (1024 * 1024)));
    cJSON_AddStringToObject(j, "sd_error", T(si.error));
    cJSON_AddBoolToObject(j, "archive_on", si.archive_on);
    cJSON_AddBoolToObject(j, "archive_active", si.archive_active);
    cJSON_AddNumberToObject(j, "archived", si.archived);
    cJSON_AddNumberToObject(j, "pending", si.pending);
    cJSON_AddNumberToObject(j, "flash_records", si.flash_records);
    cJSON_AddNumberToObject(j, "flash_capacity", 1024 * 1024 / CATLOG_REC_SIZE - 4096 / CATLOG_REC_SIZE);
    cJSON_AddStringToObject(j, "version", ota_version());
    cJSON_AddStringToObject(j, "build", ota_build_id());
    cJSON_AddNumberToObject(j, "heap_free", (double)esp_get_free_heap_size());       // diagnosis: RAM is tight
    cJSON_AddNumberToObject(j, "heap_min", (double)esp_get_minimum_free_heap_size());
    cJSON_AddNumberToObject(j, "heap_block", (double)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
    {   // why the board started last (since 1.8.0): a hang or crash shows up here after the restart
        static const char *const R[] = {N_("unbekannt"), N_("Strom an"), N_("extern"), N_("Software"), N_("Absturz"),
                                        N_("Interrupt-Watchdog"), N_("Task-Watchdog (Haenger)"), N_("Watchdog"),
                                        N_("Tiefschlaf"), N_("Unterspannung"), N_("SDIO")};
        const esp_reset_reason_t r = esp_reset_reason();
        const char *g = guard_reset_note();   // since 1.10.0: the guard restarted the board and says why
        cJSON_AddStringToObject(j, "reset", g[0] ? g : T((unsigned)r < sizeof R / sizeof R[0] ? R[r] : N_("anderer")));
        cJSON_AddNumberToObject(j, "uptime_s", (double)(esp_timer_get_time() / 1000000));
        {   // since 1.12.0: Wi-Fi link (15.12.2026: connections took 3 s or failed - with 1.11.0 as well)
            int8_t rssi;
            uint8_t ch;
            if (net_wifi_link(&rssi, &ch)) { cJSON_AddNumberToObject(j, "wifi_rssi", rssi); cJSON_AddNumberToObject(j, "wifi_channel", ch); }
            cJSON_AddNumberToObject(j, "wifi_drops", net_wifi_drops());
        }
    }
    {   // NVS fill level (24 KB main area, 64 KB nvs2 since 1.7.0): entries of 32 bytes
        nvs_stats_t ns = {0};
        if (nvs_get_stats(NULL, &ns) == ESP_OK) {
            cJSON_AddNumberToObject(j, "nvs_used", (double)ns.used_entries);
            cJSON_AddNumberToObject(j, "nvs_free", (double)ns.free_entries);
        }
        uint32_t u2, f2;
        store2_stats(&u2, &f2);
        cJSON_AddNumberToObject(j, "nvs2_used", u2);
        cJSON_AddNumberToObject(j, "nvs2_free", f2);
    }
    memwatch_t mw;
    memwatch_get(&mw);   // when RAM was lowest and what ran then
    cJSON *m = cJSON_AddObjectToObject(j, "heap_low");
    cJSON_AddNumberToObject(m, "min", mw.min);
    cJSON_AddNumberToObject(m, "block", mw.block);
    cJSON_AddNumberToObject(m, "up_s", mw.up_s);
    cJSON_AddNumberToObject(m, "at", mw.at);
    cJSON_AddStringToObject(m, "what", mw.what);
    cJSON_AddNumberToObject(m, "below16k", mw.below16k);
    cJSON_AddNumberToObject(m, "block_min", mw.block_min);
    cJSON_AddNumberToObject(j, "radio_dropped", radio_dropped());   // since 1.13.6: the receive queue is 16 deep
    cJSON *sf = cJSON_AddObjectToObject(j, "stack_free");   // least free stack per task since boot, bytes
    for (const char *const *t = (const char *const[]){"main", "taskLVGL", "httpd", "mqtt_ha", "storage", "guard", NULL}; *t; t++)
        if (xTaskGetHandle(*t)) cJSON_AddNumberToObject(sf, *t, uxTaskGetStackHighWaterMark(xTaskGetHandle(*t)));
    cJSON_AddBoolToObject(j, "ota_allowed", s.ota_allowed);
    return send_json(req, j);
}

// Format the SD card: POST {"confirm": "FORMATIEREN"} -> {ok, error}. Everything on the card is gone.
static esp_err_t h_storage_format(httpd_req_t *req)
{
    cJSON *in = read_json(req);
    cJSON *c = in ? cJSON_GetObjectItem(in, "confirm") : NULL;
    bool asked = cJSON_IsString(c) && !strcmp(c->valuestring, "FORMATIEREN");
    cJSON_Delete(in);
    if (!asked) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Bestaetigung fehlt");
    char err[48];
    bool ok = storage_format(err, sizeof err);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ok", ok);
    cJSON_AddStringToObject(j, "error", err);
    return send_json(req, j);
}

static esp_err_t h_update(httpd_req_t *req)
{
    char err[64] = "";
    settings_t s;
    settings_get(&s);
    bool ok = false;
    if (!s.ota_allowed) {
        snprintf(err, sizeof err, "Updates ueber WLAN sind ausgeschaltet");
    } else {
        ota_job_t *jb = ota_begin(req->content_len, err, sizeof err);
        if (jb) {
            size_t left = req->content_len;
            int timeouts = 0;
            ok = true;
            while (ok && left > 0) {
                int r = httpd_req_recv(req, s_io, left < sizeof s_io ? left : sizeof s_io);
                if (r == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 4) continue;   // stalled for a minute: give up
                if (r <= 0) { ok = false; snprintf(err, sizeof err, "Verbindung abgebrochen"); break; }
                timeouts = 0;
                ok = ota_write(jb, s_io, (size_t)r, err, sizeof err);
                left -= (size_t)r;
            }
            if (ok) ok = ota_finish(jb, err, sizeof err);
            else ota_abort(jb);
        }
    }
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ok", ok);
    cJSON_AddStringToObject(j, "error", err);
    esp_err_t r = send_json(req, j);
    if (ok) ota_restart_soon();
    return r;
}

// ---------------------------------------------------------------- animals (name, photo, profile, chips) and food per feeder
static void add_chip_hex(cJSON *arr, const uint8_t chip[7])
{
    char hex[15];
    for (int b = 0; b < 7; b++) snprintf(hex + 2 * b, 3, "%02x", chip[b]);
    cJSON_AddItemToArray(arr, cJSON_CreateString(hex));
}

static esp_err_t send_cat_pet(httpd_req_t *req, int pet)
{
    char name[CATINFO_NAME_MAX];
    catinfo_get_name(pet, name, sizeof name);
    pet_t p;
    pets_get(pet, &p);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "pet", pet);
    cJSON_AddStringToObject(j, "name", name);
    cJSON_AddBoolToObject(j, "photo", catinfo_photo_len(pet, CATINFO_JPG) > 0);
    cJSON_AddNumberToObject(j, "photo_v", catinfo_photo_tag(pet));   // another number with every new photo, also after a restart
    cJSON_AddBoolToObject(j, "thumb", catinfo_photo_len(pet, CATINFO_THUMB) > 0);
    cJSON_AddNumberToObject(j, "v", catinfo_version() + pets_version() + catinfo_chips_version());
    cJSON_AddNumberToObject(j, "jpg_max", (double)catinfo_jpg_max(pet));
    cJSON_AddStringToObject(j, "species", species_name(p.species));
    cJSON_AddNumberToObject(j, "weight_g", p.weight_g);
    cJSON_AddNumberToObject(j, "factor_pct", p.factor_pct);
    cJSON_AddNumberToObject(j, "goal_set", p.goal_kcal);          // 0 = computed
    cJSON_AddNumberToObject(j, "goal", pets_goal(pet));
    {   // profile details, ideal weight and the goal from them (since 1.8.0)
        pet_ext_t x;
        pets_ext_get(pet, &x);
        kcal_profile_t k;
        pets_profile_of(pet, &k);
        static const char *const ACT[] = {"traege", "normal", "aktiv"};
        cJSON_AddBoolToObject(j, "details", x.ext);
        if (x.sex) cJSON_AddStringToObject(j, "sex", x.sex == 1 ? "m" : "f"); else cJSON_AddNullToObject(j, "sex");
        if (x.ext && x.neutered < 2) cJSON_AddBoolToObject(j, "neutered", x.neutered); else cJSON_AddNullToObject(j, "neutered");
        if (x.birth_ym) {
            char b[8];
            snprintf(b, sizeof b, "%04u-%02u", x.birth_ym / 12, x.birth_ym % 12 + 1);
            cJSON_AddStringToObject(j, "birth", b);
        } else cJSON_AddNullToObject(j, "birth");
        cJSON_AddStringToObject(j, "activity", ACT[x.ext && x.activity < 3 ? x.activity : 1]);
        cJSON_AddBoolToObject(j, "outdoor", x.outdoor);
        if (x.bcs) cJSON_AddNumberToObject(j, "bcs", x.bcs); else cJSON_AddNullToObject(j, "bcs");
        cJSON_AddStringToObject(j, "conditions", x.cond);
        cJSON_AddBoolToObject(j, "weight_auto", !(x.flags & PET_X_WEIGHT_MANUAL));   // since 1.9.0
        cJSON_AddNumberToObject(j, "rib_mm", x.rib_mm);
        cJSON_AddNumberToObject(j, "leg_mm", x.leg_mm);
        const uint16_t id = kcal_ideal_g(p.weight_g, &k);
        const int f10 = k.species == 0 ? kcal_fat10(x.rib_mm, x.leg_mm) : -1;
        cJSON_AddNumberToObject(j, "ideal_g", id);
        if (f10 >= 0) cJSON_AddNumberToObject(j, "fat_pct", f10 / 10.0); else cJSON_AddNullToObject(j, "fat_pct");
        cJSON_AddNumberToObject(j, "factor_auto", kcal_factor_pct(&k, p.weight_g, id));
        cJSON_AddNumberToObject(j, "goal_auto", kcal_goal_auto(p.weight_g, &k));
        if (k.age_m >= 0) cJSON_AddNumberToObject(j, "age_m", k.age_m); else cJSON_AddNullToObject(j, "age_m");
    }
    cJSON *ch = cJSON_AddArrayToObject(j, "chips");
    catinfo_chip_t c[CATINFO_CHIPS];
    int n = catinfo_chips(c);
    for (int i = 0; i < n; i++) if (c[i].pet == pet) add_chip_hex(ch, c[i].chip);
    return send_json(req, j);
}

static esp_err_t send_cat(httpd_req_t *req) { return send_cat_pet(req, web_query_pet(req)); }

static esp_err_t h_cat_get(httpd_req_t *req) { return send_cat(req); }

// Name of a new animal without one: Aayla (dog) or Milow (cat), "Milow 2" ... when the name is taken
static void default_name(bool dog, char *out, size_t n)
{
    const char *base = dog ? "Aayla" : "Milow";
    for (int k = 1; k <= PETS_MAX + 1; k++) {
        if (k == 1) snprintf(out, n, "%s", base); else snprintf(out, n, "%s %d", base, k);
        bool taken = false;
        for (int i = 0; i < PETS_MAX && !taken; i++) {
            char other[CATINFO_NAME_MAX];
            if (!catinfo_pet_exists(i)) continue;
            catinfo_get_name(i, other, sizeof other);
            taken = !strcmp(other, out);
        }
        if (!taken) return;
    }
}

// POST /api/cat?pet=N  {pet? (-1 = new animal in the first free place), name?, species? ("cat"/"dog"), weight_g?,
//                       factor_pct?, goal_set?}
static esp_err_t h_cat_set(httpd_req_t *req)
{
    cJSON *in = web_read_json(req, 1024);   // profile details with conditions: longer than 256 bytes
    bool ok = in != NULL;
    cJSON *pj = in ? cJSON_GetObjectItem(in, "pet") : NULL;
    int pet = web_query_pet(req);
    cJSON *n = in ? cJSON_GetObjectItem(in, "name") : NULL;
    if (ok && cJSON_IsNumber(pj)) {
        pet = pj->valueint;
        if (pet == -1) {   // new animal in the first free place; without a name: Aayla (dog) or Milow (cat)
            pet = -2;
            for (int i = 0; i < PETS_MAX && pet < 0; i++) if (!catinfo_pet_exists(i)) pet = i;
            ok = pet >= 0 && (!n || cJSON_IsString(n));
            if (ok && (!n || !n->valuestring[0])) {
                cJSON *s0 = cJSON_GetObjectItem(in, "species");
                char dn[CATINFO_NAME_MAX];
                default_name(cJSON_IsString(s0) && !strcmp(s0->valuestring, "dog"), dn, sizeof dn);
                ok = catinfo_set_name(pet, dn);
                n = NULL;
            }
            if (ok) pets_clear(pet);
        } else ok = pet >= 0 && pet < PETS_MAX;
    }
    if (ok && n) ok = cJSON_IsString(n) && n->valuestring[0] && catinfo_set_name(pet, n->valuestring);
    cJSON *sp = in ? cJSON_GetObjectItem(in, "species") : NULL, *w = in ? cJSON_GetObjectItem(in, "weight_g") : NULL;
    cJSON *fa = in ? cJSON_GetObjectItem(in, "factor_pct") : NULL, *go = in ? cJSON_GetObjectItem(in, "goal_set") : NULL;
    if (ok && (sp || w || fa || go)) {
        pet_t p;
        pets_get(pet, &p);
        if (sp) { ok = cJSON_IsString(sp) && (!strcmp(sp->valuestring, "cat") || !strcmp(sp->valuestring, "dog")); if (ok) p.species = !strcmp(sp->valuestring, "dog") ? PET_DOG : PET_CAT; }
        if (ok && w) { ok = cJSON_IsNumber(w) && w->valuedouble >= 0 && w->valuedouble <= 65000; if (ok) p.weight_g = (uint16_t)w->valuedouble; }
        if (ok && fa) { ok = cJSON_IsNumber(fa); if (ok) p.factor_pct = (uint8_t)(fa->valuedouble < 0 ? 0 : fa->valuedouble > 255 ? 255 : fa->valuedouble); }
        if (ok && go) { ok = cJSON_IsNumber(go) && go->valuedouble >= 0 && go->valuedouble <= 9000; if (ok) p.goal_kcal = (uint16_t)go->valuedouble; }
        ok = ok && pets_set_profile(pet, p.species, p.weight_g, p.factor_pct, p.goal_kcal);
    }
    // profile details (since 1.8.0): sex "m"/"f"/null, neutered bool/null, birth "YYYY-MM"/null, activity, outdoor, bcs 1..9/null,
    // rib_mm, leg_mm (0 = not measured)
    static const char *const DK[] = {"sex", "neutered", "birth", "activity", "outdoor", "bcs", "rib_mm", "leg_mm", "conditions", "weight_auto"};
    bool any = false;
    for (size_t i = 0; in && i < sizeof DK / sizeof DK[0]; i++) any = any || cJSON_GetObjectItem(in, DK[i]);
    if (ok && any) {
        pet_ext_t x;
        pets_ext_get(pet, &x);
        if (!x.ext) { x.neutered = 2; x.activity = 1; }
        cJSON *v;
        if ((v = cJSON_GetObjectItem(in, "sex"))) {
            if (cJSON_IsNull(v)) x.sex = 0;
            else if (cJSON_IsString(v) && (!strcmp(v->valuestring, "m") || !strcmp(v->valuestring, "f"))) x.sex = v->valuestring[0] == 'm' ? 1 : 2;
            else ok = false;
        }
        if (ok && (v = cJSON_GetObjectItem(in, "neutered"))) { if (cJSON_IsNull(v)) x.neutered = 2; else if (cJSON_IsBool(v)) x.neutered = cJSON_IsTrue(v); else ok = false; }
        if (ok && (v = cJSON_GetObjectItem(in, "birth"))) {
            unsigned y, m;
            if (cJSON_IsNull(v) || (cJSON_IsString(v) && !v->valuestring[0])) x.birth_ym = 0;
            else if (cJSON_IsString(v) && sscanf(v->valuestring, "%4u-%2u", &y, &m) == 2 && y >= 1980 && y <= 2100 && m >= 1 && m <= 12)
                x.birth_ym = (uint16_t)(y * 12 + m - 1);
            else ok = false;
        }
        if (ok && (v = cJSON_GetObjectItem(in, "activity"))) {
            if (!cJSON_IsString(v)) ok = false;
            else if (!strcmp(v->valuestring, "traege")) x.activity = 0;
            else if (!strcmp(v->valuestring, "normal")) x.activity = 1;
            else if (!strcmp(v->valuestring, "aktiv")) x.activity = 2;
            else ok = false;
        }
        if (ok && (v = cJSON_GetObjectItem(in, "outdoor"))) { if (cJSON_IsBool(v)) x.outdoor = cJSON_IsTrue(v); else ok = false; }
        if (ok && (v = cJSON_GetObjectItem(in, "bcs"))) {
            if (cJSON_IsNull(v)) x.bcs = 0;
            else if (cJSON_IsNumber(v) && v->valueint >= 1 && v->valueint <= 9 && v->valuedouble == v->valueint) x.bcs = (uint8_t)v->valueint;
            else ok = false;
        }
        if (ok && (v = cJSON_GetObjectItem(in, "rib_mm"))) { if (cJSON_IsNumber(v) && v->valuedouble >= 0 && v->valuedouble <= 1500) x.rib_mm = (uint16_t)v->valuedouble; else ok = false; }
        if (ok && (v = cJSON_GetObjectItem(in, "leg_mm"))) { if (cJSON_IsNumber(v) && v->valuedouble >= 0 && v->valuedouble <= 600) x.leg_mm = (uint16_t)v->valuedouble; else ok = false; }
        if (ok && (v = cJSON_GetObjectItem(in, "weight_auto"))) {
            if (cJSON_IsBool(v)) x.flags = cJSON_IsTrue(v) ? x.flags & ~PET_X_WEIGHT_MANUAL : x.flags | PET_X_WEIGHT_MANUAL; else ok = false;
        }
        if (ok && (v = cJSON_GetObjectItem(in, "conditions"))) {   // free text, no control characters
            ok = cJSON_IsString(v) && strlen(v->valuestring) < sizeof x.cond;
            for (const unsigned char *c = ok ? (const unsigned char *)v->valuestring : (const unsigned char *)""; ok && *c; c++) ok = *c >= 0x20 && *c != 0x7f;
            if (ok) snprintf(x.cond, sizeof x.cond, "%s", v->valuestring);
        }
        ok = ok && pets_ext_set(pet, &x);
    }
    cJSON_Delete(in);
    if (!ok) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Angaben ungueltig");
    return send_cat_pet(req, pet);
}

// Delete an animal: POST {"pet": N}. Name, photo, profile and its chips go; the history stays.
static esp_err_t h_pet_delete(httpd_req_t *req)
{
    cJSON *in = read_json(req);
    cJSON *p = in ? cJSON_GetObjectItem(in, "pet") : NULL;
    bool ok = cJSON_IsNumber(p) && p->valueint >= 0 && p->valueint < PETS_MAX;
    if (ok) {
        catinfo_chips_drop_pet(p->valueint);
        pets_clear(p->valueint);
        health_clear(p->valueint);   // extras, plans, litter days (since 1.7.0)
        diary_forget_pet(p->valueint);   // its diary entries stay on the card but are hidden
        catinfo_photo_clear(p->valueint);
        ok = catinfo_set_name(p->valueint, "");
    }
    cJSON_Delete(in);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ok", ok);
    return send_json(req, j);
}

// ---- food and own sorts. Constituents: % x 10 inside, in JSON % with one decimal, null = unknown (keys p, f, fi, a, m).
// The answers are streamed element by element: 16 sorts with 4 additives each would be about 400 cJSON items (~22 KB).
static const char *const NUTR_KEY[PETS_NUTR] = {"p", "f", "fi", "a", "m"};

static void nutr_to_json(cJSON *o, const uint16_t nutr[PETS_NUTR])
{
    for (int i = 0; i < PETS_NUTR; i++)
        if (nutr[i] == PETS_NUTR_UNKNOWN) cJSON_AddNullToObject(o, NUTR_KEY[i]);
        else cJSON_AddNumberToObject(o, NUTR_KEY[i], nutr[i] / 10.0);
}

// left out: nutr stays; null: unknown; 0..100: taken. false = anything else
static bool nutr_from_json(const cJSON *in, uint16_t nutr[PETS_NUTR])
{
    for (int i = 0; i < PETS_NUTR; i++) {
        const cJSON *x = cJSON_GetObjectItem(in, NUTR_KEY[i]);
        if (!x) continue;
        if (cJSON_IsNull(x)) nutr[i] = PETS_NUTR_UNKNOWN;
        else if (cJSON_IsNumber(x) && x->valuedouble >= 0 && x->valuedouble <= 100) nutr[i] = (uint16_t)lround(x->valuedouble * 10);
        else return false;
    }
    return true;
}

static bool int_in(const cJSON *x, int lo, int hi)
{
    return cJSON_IsNumber(x) && x->valuedouble >= lo && x->valuedouble <= hi && x->valuedouble == (double)x->valueint;
}

static esp_err_t stream_start(httpd_req_t *req, const char *head)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr_chunk(req, head);
}

// One element of a streamed array (frees o), with a comma before it unless it is the first. false = no memory or
// connection gone (the caller ends the request with ESP_FAIL: the client sees a broken answer, not a wrong one)
static bool stream_item(httpd_req_t *req, cJSON *o, bool comma)
{
    bool ok = false;
    s_io[0] = ',';
    if (o && cJSON_PrintPreallocated(o, s_io + 1, (int)sizeof s_io - 1, false)) {
        ok = httpd_resp_sendstr_chunk(req, comma ? s_io : s_io + 1) == ESP_OK;
    } else if (o) {   // longer than the shared buffer
        char *t = cJSON_PrintUnformatted(o);
        ok = t && (!comma || httpd_resp_send_chunk(req, ",", 1) == ESP_OK) && httpd_resp_sendstr_chunk(req, t) == ESP_OK;
        free(t);
    }
    cJSON_Delete(o);
    return ok;
}

static esp_err_t stream_end(httpd_req_t *req, bool ok, const char *tail)
{
    if (!ok || httpd_resp_sendstr_chunk(req, tail) != ESP_OK) return ESP_FAIL;
    return httpd_resp_send_chunk(req, NULL, 0);
}

// GET /api/food?dev=N -> {dev, v, food: [[left], [right]]}, per bowl oldest first:
//   {since, kcal (per 100 g), name, p, f, fi, a, m (at fill time, null = unknown), parts: [{id, pct}] (a mix)}
static esp_err_t send_food(httpd_req_t *req, int dev)
{
    feeder_food_t *f = malloc(sizeof *f);
    if (!f) return httpd_resp_send_500(req);
    pets_food_get(dev, f);
    char head[64];
    snprintf(head, sizeof head, "{\"dev\":%d,\"v\":%lu,\"food\":[", dev, (unsigned long)pets_version());
    bool ok = stream_start(req, head) == ESP_OK;
    for (int b = 0; b < 2 && ok; b++) {
        ok = httpd_resp_sendstr_chunk(req, b ? ",[" : "[") == ESP_OK;
        for (int i = 0; i < PETS_FOOD_HIST && f->food[b][i].since && ok; i++) {
            const pet_food_t *e = &f->food[b][i];
            cJSON *o = cJSON_CreateObject();
            cJSON_AddNumberToObject(o, "since", e->since);
            cJSON_AddNumberToObject(o, "kcal", e->kcal10 / 10.0);
            cJSON_AddStringToObject(o, "name", e->name);
            nutr_to_json(o, e->nutr);
            cJSON *parts = cJSON_AddArrayToObject(o, "parts");
            for (int k = 0; k < PETS_PARTS && e->parts[k].id; k++) {
                cJSON *pt = cJSON_CreateObject();
                cJSON_AddNumberToObject(pt, "id", e->parts[k].id);
                cJSON_AddNumberToObject(pt, "pct", e->parts[k].pct);
                cJSON_AddItemToArray(parts, pt);
            }
            ok = stream_item(req, o, i > 0);
        }
        ok = ok && httpd_resp_sendstr_chunk(req, "]") == ESP_OK;
    }
    free(f);
    return stream_end(req, ok, "]}");
}

static esp_err_t h_food_get(httpd_req_t *req) { return send_food(req, query_dev(req)); }

// [{id 1..255, pct 1..100}] (at most 4) -> parts; left out, null or [] = none. The sum (100) is checked by pets.c.
static bool parts_from_json(const cJSON *a, pets_part_t parts[PETS_PARTS])
{
    memset(parts, 0, sizeof *parts * PETS_PARTS);
    if (!a || cJSON_IsNull(a)) return true;
    if (!cJSON_IsArray(a) || cJSON_GetArraySize(a) > PETS_PARTS) return false;
    int k = 0;
    const cJSON *x;
    cJSON_ArrayForEach(x, a) {
        const cJSON *id = cJSON_GetObjectItem(x, "id"), *pct = cJSON_GetObjectItem(x, "pct");
        if (!int_in(id, 1, 255) || !int_in(pct, 1, 100)) return false;
        parts[k].id = (uint8_t)id->valueint;
        parts[k++].pct = (uint8_t)pct->valueint;
    }
    return true;
}

// POST /api/food?dev=N  {bowl, kcal, name, since?, p?, f?, fi?, a?, m?, parts?}  new food (or correction within 10 min of
//                       an entry); constituents at fill time (left out or null = unknown), parts of a mix
//                       {bowl, delete: since}        removes a wrong entry of the history
static esp_err_t h_food_set(httpd_req_t *req)
{
    cJSON *in = web_read_json(req, 2048);
    const int dev = body_dev(req, in);
    cJSON *b = in ? cJSON_GetObjectItem(in, "bowl") : NULL, *del = in ? cJSON_GetObjectItem(in, "delete") : NULL;
    bool ok = cJSON_IsNumber(b);
    if (ok && del) ok = cJSON_IsNumber(del) && pets_food_delete(dev, b->valueint, (uint32_t)del->valuedouble);
    else if (ok) {
        cJSON *k = cJSON_GetObjectItem(in, "kcal"), *fn = cJSON_GetObjectItem(in, "name"), *si = cJSON_GetObjectItem(in, "since");
        uint16_t nutr[PETS_NUTR];
        pets_part_t parts[PETS_PARTS];
        for (int i = 0; i < PETS_NUTR; i++) nutr[i] = PETS_NUTR_UNKNOWN;
        ok = cJSON_IsNumber(k) && k->valuedouble >= 0 && k->valuedouble <= 900 && cJSON_IsString(fn) && nutr_from_json(in, nutr) &&
             parts_from_json(cJSON_GetObjectItem(in, "parts"), parts) &&
             pets_set_food_ex(dev, b->valueint, cJSON_IsNumber(si) ? (uint32_t)si->valuedouble : 0,
                              (uint16_t)(k->valuedouble * 10 + 0.5), fn->valuestring, nutr, parts);
    }
    cJSON_Delete(in);
    if (!ok) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Futter ungueltig");
    return send_food(req, dev);
}

// GET /api/sorts -> {v, max, sorts: [{id, name, kcal, p, f, fi, a, m, add: [{n, v, u}]}]} in the order they were saved
static esp_err_t send_sorts(httpd_req_t *req)
{
    pets_sort_t *s = malloc(sizeof *s * PETS_SORTS);   // 2.4 KB, only during the request
    const int n = s ? pets_sorts_get(s) : -1;
    if (n < 0) { free(s); return httpd_resp_send_500(req); }
    char head[64];
    snprintf(head, sizeof head, "{\"v\":%lu,\"max\":%d,\"sorts\":[", (unsigned long)pets_version(), PETS_SORTS);
    bool ok = stream_start(req, head) == ESP_OK;
    for (int i = 0; i < n && ok; i++) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "id", s[i].id);
        cJSON_AddStringToObject(o, "name", s[i].name);
        cJSON_AddNumberToObject(o, "kcal", s[i].kcal10 / 10.0);
        nutr_to_json(o, s[i].nutr);
        cJSON *add = cJSON_AddArrayToObject(o, "add");
        for (int k = 0; k < PETS_ADDS && s[i].add[k].n[0]; k++) {
            const char *u = pets_unit_name(s[i].add[k].u);
            cJSON *a = cJSON_CreateObject();
            cJSON_AddStringToObject(a, "n", s[i].add[k].n);
            cJSON_AddNumberToObject(a, "v", s[i].add[k].v100 / 100.0);
            cJSON_AddStringToObject(a, "u", u ? u : "");
            cJSON_AddItemToArray(add, a);
        }
        ok = stream_item(req, o, i > 0);
    }
    free(s);
    return stream_end(req, ok, "]}");
}

static esp_err_t h_sorts_get(httpd_req_t *req) { return send_sorts(req); }

// The sort a POST describes: with id that sort, else the one of the same name, else a new one. Fields left out stay as
// they are (a new sort: unknown, no additives); null = unknown / no additives. false = invalid or unknown id.
static bool sort_from_json(const cJSON *in, pets_sort_t *s)
{
    const cJSON *id = cJSON_GetObjectItem(in, "id"), *fn = cJSON_GetObjectItem(in, "name"), *k = cJSON_GetObjectItem(in, "kcal");
    const bool by_id = id && !cJSON_IsNull(id);
    if ((by_id && !int_in(id, 1, 255)) || !cJSON_IsString(fn) || strlen(fn->valuestring) >= sizeof s->name ||
        !cJSON_IsNumber(k) || k->valuedouble <= 0 || k->valuedouble > 900)
        return false;
    if (!pets_sort_find(by_id ? id->valueint : 0, fn->valuestring, s)) {
        if (by_id) return false;
        memset(s, 0, sizeof *s);
        for (int i = 0; i < PETS_NUTR; i++) s->nutr[i] = PETS_NUTR_UNKNOWN;
    }
    memset(s->name, 0, sizeof s->name);
    strcpy(s->name, fn->valuestring);
    s->kcal10 = (uint16_t)(k->valuedouble * 10 + 0.5);
    if (!nutr_from_json(in, s->nutr)) return false;
    const cJSON *add = cJSON_GetObjectItem(in, "add"), *x;
    if (!add) return true;
    memset(s->add, 0, sizeof s->add);
    if (cJSON_IsNull(add)) return true;
    if (!cJSON_IsArray(add) || cJSON_GetArraySize(add) > PETS_ADDS) return false;
    int i = 0;
    cJSON_ArrayForEach(x, add) {
        const cJSON *n = cJSON_GetObjectItem(x, "n"), *v = cJSON_GetObjectItem(x, "v"), *u = cJSON_GetObjectItem(x, "u");
        const int unit = cJSON_IsString(u) ? pets_unit_parse(u->valuestring) : -1;
        if (!cJSON_IsString(n) || !n->valuestring[0] || strlen(n->valuestring) >= PETS_ADD_NAME || !cJSON_IsNumber(v) ||
            v->valuedouble < 0 || v->valuedouble * 100 > PETS_ADD_MAX100 || unit < 0)
            return false;
        strcpy(s->add[i].n, n->valuestring);
        s->add[i].v100 = (uint32_t)llround(v->valuedouble * 100);
        s->add[i++].u = (uint8_t)unit;
    }
    return true;
}

// POST /api/sorts  {id?, name, kcal, p?, f?, fi?, a?, m?, add?} saves (see sort_from_json; checks in pets_sort_ok);
//                  {delete: id} deletes (also {delete: name}, as 1.6.0) -> like GET; 400: invalid, unknown or list full
static esp_err_t h_sorts_set(httpd_req_t *req)
{
    cJSON *in = web_read_json(req, 2048);   // 4 additives make the body longer than 256 bytes
    cJSON *del = in ? cJSON_GetObjectItem(in, "delete") : NULL;
    bool ok = in != NULL;
    if (ok && del) ok = cJSON_IsNumber(del) ? int_in(del, 1, 255) && pets_sort_delete_id(del->valueint)
                                            : cJSON_IsString(del) && pets_sort_delete(del->valuestring);
    else if (ok) {
        pets_sort_t s;
        ok = sort_from_json(in, &s) && pets_sort_put(&s, NULL);
    }
    cJSON_Delete(in);
    if (!ok) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Sorte ungueltig oder Liste voll");
    return send_sorts(req);
}

// Pairing a further feeder from the app: POST {"seconds": 120} (0 = close)
static esp_err_t h_pair(httpd_req_t *req)
{
    cJSON *in = read_json(req);
    cJSON *s = in ? cJSON_GetObjectItem(in, "seconds") : NULL;
    int secs = cJSON_IsNumber(s) ? s->valueint : 120;
    cJSON_Delete(in);
    if (secs < 0 || secs > 600) secs = 120;
    hub_pairing_open((uint32_t)secs);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ok", true);
    cJSON_AddNumberToObject(j, "pairing", hub_pairing_remaining());
    return send_json(req, j);
}

// Unpair one feeder: POST {"dev": N}. Its history stays; its food list is cleared (the animals stay).
static esp_err_t h_forget(httpd_req_t *req)
{
    cJSON *in = read_json(req);
    cJSON *d = in ? cJSON_GetObjectItem(in, "dev") : NULL;
    bool ok = cJSON_IsNumber(d) && d->valueint >= 0 && d->valueint < HUB_MAX_DEVS;
    if (ok) {
        hub_forget(d->valueint);
        pets_food_clear(d->valueint);
    }
    cJSON_Delete(in);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ok", ok);
    return send_json(req, j);
}

// Chips: GET -> [{chip, name, pet}], POST {chip: "14 hex digits", pet: N (-1 = remove)} or {chip, name: ""=remove}
static esp_err_t send_chips(httpd_req_t *req)
{
    catinfo_chip_t c[CATINFO_CHIPS];
    int n = catinfo_chips(c);
    cJSON *j = cJSON_CreateArray();
    for (int i = 0; i < n; i++) {
        char hex[15];
        for (int b = 0; b < 7; b++) snprintf(hex + 2 * b, 3, "%02x", c[i].chip[b]);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "chip", hex);
        cJSON_AddStringToObject(o, "name", c[i].name);
        cJSON_AddNumberToObject(o, "pet", c[i].pet);
        cJSON_AddItemToArray(j, o);
    }
    return send_json(req, j);
}

static esp_err_t h_chips_get(httpd_req_t *req) { return send_chips(req); }

static esp_err_t h_chips_set(httpd_req_t *req)
{
    cJSON *in = read_json(req);
    cJSON *c = in ? cJSON_GetObjectItem(in, "chip") : NULL, *n = in ? cJSON_GetObjectItem(in, "name") : NULL;
    cJSON *pj = in ? cJSON_GetObjectItem(in, "pet") : NULL;
    uint8_t chip[7];
    bool ok = cJSON_IsString(c) && strlen(c->valuestring) == 14 && strspn(c->valuestring, "0123456789abcdefABCDEF") == 14 &&
              (cJSON_IsString(n) || cJSON_IsNumber(pj));   // %2x alone would take "-1" or " 1"
    for (int b = 0; ok && b < 7; b++) {
        unsigned v;
        ok = sscanf(c->valuestring + 2 * b, "%2x", &v) == 1;
        chip[b] = (uint8_t)v;
    }
    if (ok && cJSON_IsNumber(pj))
        ok = pj->valueint < PETS_MAX && (pj->valueint < 0 || catinfo_pet_exists(pj->valueint)) &&
             catinfo_chip_assign(chip, pj->valueint);
    else ok = ok && catinfo_chip_set(chip, n->valuestring);
    cJSON_Delete(in);
    if (!ok) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Chip/Name ungueltig");
    return send_chips(req);
}

static esp_err_t h_photo_get(httpd_req_t *req)
{
    const int dev = web_query_pet(req);
    size_t len = catinfo_photo_len(dev, CATINFO_JPG);
    if (!len) return httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "kein Foto");
    char q[48], t[12];   // since 1.15.0: ?t=<photo_v> names this very photo, the browser may keep it
    const bool keep = httpd_req_get_url_query_str(req, q, sizeof q) == ESP_OK && httpd_query_key_value(q, "t", t, sizeof t) == ESP_OK &&
                      strtoul(t, NULL, 10) == catinfo_photo_tag(dev);
    httpd_resp_set_type(req, "image/jpeg");
    httpd_resp_set_hdr(req, "Cache-Control", keep ? "max-age=2592000" : "no-cache");
    char *buf = s_io;
    for (size_t off = 0; off < len;) {
        size_t n = len - off < sizeof s_io ? len - off : sizeof s_io;
        if (!catinfo_photo_read(dev, CATINFO_JPG, off, buf, n)) return httpd_resp_send_chunk(req, NULL, 0);
        if (httpd_resp_send_chunk(req, buf, n) != ESP_OK) return ESP_FAIL;
        off += n;
    }
    return httpd_resp_send_chunk(req, NULL, 0);
}

static esp_err_t h_photo_set(httpd_req_t *req)
{
    char q[48], kind[8] = "jpg";
    if (httpd_req_get_url_query_str(req, q, sizeof q) == ESP_OK) httpd_query_key_value(q, "kind", kind, sizeof kind);
    const int dev = web_query_pet(req);
    catinfo_kind_t k = strcmp(kind, "thumb") == 0 ? CATINFO_THUMB : CATINFO_JPG;
    if (!catinfo_photo_begin(dev, k, req->content_len))
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Foto zu gross oder falsches Format");
    char *buf = s_io;
    size_t left = req->content_len;
    int timeouts = 0;
    while (left > 0) {
        int r = httpd_req_recv(req, buf, left < sizeof s_io ? left : sizeof s_io);
        if (r == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 3) continue;   // the phone stalls: give up after ~15 s
        if (r <= 0 || !catinfo_photo_write(buf, (size_t)r)) {
            catinfo_photo_abort();   // the previous photo stays
            return httpd_resp_send_500(req);
        }
        timeouts = 0;
        left -= (size_t)r;
    }
    if (!catinfo_photo_end()) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Foto ungueltig");
    return send_cat(req);
}

static esp_err_t h_photo_delete(httpd_req_t *req)
{
    if (!catinfo_photo_clear(web_query_pet(req))) return httpd_resp_send_500(req);
    return send_cat(req);
}

// ---------------------------------------------------------------- small pages (Wi-Fi, MQTT) in the app's look
static const char PAGE_HEAD[] =
    "<!doctype html><html lang=de><head><meta charset=utf-8>"
    "<meta name=viewport content='width=device-width,initial-scale=1'>"
    "<meta name=theme-color content='#fbf5ec' media='(prefers-color-scheme: light)'>"
    "<meta name=theme-color content='#12131f' media='(prefers-color-scheme: dark)'>"
    "<link rel=icon href=/icon-180.png><title>OpenCatFeed</title><style>"
    ":root{color-scheme:light;--bg:#fbf5ec;--card:#fffdf9;--line:#e6d6c0;--text:#2b1d12;--muted:#6f5b49;"
    "--accent:#a8550f;--on:#fff;--bad:#b3261e}"
    "@media(prefers-color-scheme:dark){:root{color-scheme:dark;--bg:#12131f;--card:#1c1e2e;--line:#363a55;"
    "--text:#f3ecff;--muted:#b4aed0;--accent:#ffa255;--on:#21140a;--bad:#ff8a80}}"
    "*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);"
    "font:18px/1.4 ui-rounded,'SF Pro Rounded',-apple-system,BlinkMacSystemFont,Nunito,'Segoe UI',Roboto,sans-serif}"
    "main{max-width:520px;margin:0 auto;padding:12px 16px 32px}h1{font-size:1.8rem;margin:16px 4px 12px}"
    ".card{background:var(--card);border:1px solid var(--line);border-radius:26px;padding:18px;margin-bottom:14px}"
    "label{display:block;margin:16px 0 6px;font-weight:650}"
    "input{width:100%;font:inherit;font-size:1.1rem;padding:14px;border-radius:14px;border:1px solid var(--line);"
    "background:var(--bg);color:var(--text);min-height:52px}"
    "button{width:100%;margin-top:22px;padding:16px;font:inherit;font-size:1.1rem;font-weight:700;border:0;"
    "border-radius:16px;background:var(--accent);color:var(--on);min-height:54px;cursor:pointer}"
    "p{color:var(--muted);margin:8px 4px}.card p{margin:0 0 6px}a{color:var(--accent);font-weight:650}"
    ".msg{padding:12px 14px;border-radius:14px;margin:0 0 12px;font-weight:650;border:2px solid var(--bad);color:var(--bad)}"
    ".msg.ok{border-color:var(--line);color:var(--text)}.links a{display:inline-block;padding:12px 4px}"
    "</style></head><body><main>";
static const char PAGE_TAIL[] = "</main></body></html>";

static void html_escape(const char *in, char *out, size_t n)
{
    size_t o = 0;
    for (; *in && o + 7 < n; in++) {
        const char *r = *in == '<' ? "&lt;" : *in == '>' ? "&gt;" : *in == '&' ? "&amp;" : *in == '\'' ? "&#39;" : *in == '"' ? "&quot;" : NULL;
        if (r) { strcpy(out + o, r); o += strlen(r); }
        else out[o++] = *in;
    }
    out[o] = 0;
}

static void url_decode(char *s)
{
    char *o = s;
    for (; *s; s++, o++) {
        if (*s == '+') *o = ' ';
        else if (*s == '%' && isxdigit((unsigned char)s[1]) && isxdigit((unsigned char)s[2]) && (s[1] != '0' || s[2] != '0')) {
            char hex[3] = {s[1], s[2], 0};   // "%zz" and "%00" stay as they are: never a silent cut
            *o = (char)strtol(hex, NULL, 16);
            s += 2;
        } else *o = *s;
    }
    *o = 0;
}

// One field of an application/x-www-form-urlencoded body, decoded. Missing field = "".
// false when the value does not fit into out (n-1 bytes after decoding) - never cut silently.
static bool form_field(const char *body, const char *key, char *out, size_t n)
{
    char enc[300];   // a field may come %-encoded: up to 3 bytes per character
    esp_err_t e = httpd_query_key_value(body, key, enc, sizeof enc);
    if (e == ESP_ERR_NOT_FOUND) { out[0] = 0; return true; }
    if (e != ESP_OK) return false;
    url_decode(enc);
    if (strlen(enc) >= n) return false;
    strcpy(out, enc);
    return true;
}

static void page_msg(httpd_req_t *req, const char *msg, bool ok)
{
    if (!msg) return;
    httpd_resp_sendstr_chunk(req, ok ? "<div class='msg ok'>" : "<div class=msg role=alert>");
    httpd_resp_sendstr_chunk(req, msg);
    httpd_resp_sendstr_chunk(req, "</div>");
}

// ---------------------------------------------------------------- Wi-Fi setup
static esp_err_t send_wifi_page(httpd_req_t *req, const char *err, const char *ssid_value)
{
    bool setup = via_setup_net(req);
    if (err) httpd_resp_set_status(req, "400 Bad Request");
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_sendstr_chunk(req, PAGE_HEAD);
    httpd_resp_sendstr_chunk(req, "<h1>WLAN einrichten</h1><div class=card>"
                                  "<p>Das Heim-WLAN, in dem OpenCatFeed erreichbar sein soll (2,4&nbsp;GHz).</p>");
    page_msg(req, err, false);
    char esc[200];
    html_escape(ssid_value ? ssid_value : net_ssid(), esc, sizeof esc);
    httpd_resp_sendstr_chunk(req, "<form method=post action=/wifi><label for=s>WLAN-Name</label>"
                                  "<input id=s name=ssid required maxlength=32 autocapitalize=none autocorrect=off "
                                  "autocomplete=off spellcheck=false list=nets value='");
    httpd_resp_sendstr_chunk(req, esc);
    httpd_resp_sendstr_chunk(req, "'><datalist id=nets>");
    static char nets[16][33];   // httpd handles one request at a time
    int n = net_scan_results(nets, 16);
    for (int i = 0; i < n; i++) {
        html_escape(nets[i], esc, sizeof esc);
        httpd_resp_sendstr_chunk(req, "<option value='");
        httpd_resp_sendstr_chunk(req, esc);
        httpd_resp_sendstr_chunk(req, "'>");
    }
    httpd_resp_sendstr_chunk(req, "</datalist><label for=p>Passwort</label>"
                                  "<input id=p name=pass type=password maxlength=64 autocomplete=off>"
                                  "<button>Speichern und verbinden</button></form></div>"
                                  "<p>Danach startet OpenCatFeed neu und ist im Heim-WLAN unter <b>http://opencatfeed.local</b> "
                                  "erreichbar &ndash; oder unter der IP-Adresse, die das Display auf der Hub-Seite zeigt.</p>");
    httpd_resp_sendstr_chunk(req, setup ? "<p class=links><a href=/mqtt>Home Assistant (MQTT)</a></p>"
                                        : "<p class=links><a href=/>&larr; Zur App</a> &nbsp; <a href=/mqtt>Home Assistant (MQTT)</a></p>");
    httpd_resp_sendstr_chunk(req, PAGE_TAIL);
    return httpd_resp_sendstr_chunk(req, NULL);
}

static esp_err_t h_setup_page(httpd_req_t *req) { return send_wifi_page(req, NULL, NULL); }

static esp_err_t h_setup_save(httpd_req_t *req)
{
    char body[700];   // ssid (32) and password (64), each up to 3x when %-encoded
    char ssid[33], pass[65];
    if (!read_body(req, body, sizeof body)) return send_wifi_page(req, "Eingabe zu lang oder unvollst&auml;ndig.", NULL);
    if (!form_field(body, "ssid", ssid, sizeof ssid)) return send_wifi_page(req, "Der WLAN-Name ist zu lang (h&ouml;chstens 32 Zeichen).", NULL);
    if (!form_field(body, "pass", pass, sizeof pass)) return send_wifi_page(req, "Das Passwort ist zu lang (h&ouml;chstens 63 Zeichen).", ssid);
    if (!ssid[0]) return send_wifi_page(req, "Bitte den WLAN-Namen eintragen.", NULL);
    size_t pl = strlen(pass);
    if (pl && (pl < 8 || pl > 64 || (pl == 64 && strspn(pass, "0123456789abcdefABCDEF") != 64)))   // 64 = hex key
        return send_wifi_page(req, "WLAN-Passw&ouml;rter haben 8 bis 63 Zeichen (oder 64 Hex-Ziffern).", ssid);
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_sendstr_chunk(req, PAGE_HEAD);
    httpd_resp_sendstr_chunk(req, "<h1>Gespeichert</h1><div class=card><p>OpenCatFeed startet neu und verbindet sich mit "
                                  "dem WLAN.</p><p>Wechsle zur&uuml;ck in dein Heim-WLAN und &ouml;ffne "
                                  "<b>http://opencatfeed.local</b>.</p><p>Klappt es nicht, &ouml;ffnet sich nach etwa einer "
                                  "halben Minute wieder das Einrichtungs-WLAN.</p></div>");
    httpd_resp_sendstr_chunk(req, PAGE_TAIL);
    httpd_resp_sendstr_chunk(req, NULL);
    net_save_and_restart(ssid, pass);
    return ESP_OK;
}

// ---------------------------------------------------------------- MQTT / Home Assistant
static esp_err_t send_mqtt_page(httpd_req_t *req, const char *msg, bool ok, const mqtt_cfg_t *shown)
{
    mqtt_cfg_t c;
    mqtt_ha_load(&c);
    if (!shown) shown = &c;
    char uri[300], user[200];
    html_escape(shown->uri, uri, sizeof uri);
    html_escape(shown->user, user, sizeof user);
    if (msg && !ok) httpd_resp_set_status(req, "400 Bad Request");
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_sendstr_chunk(req, PAGE_HEAD);
    httpd_resp_sendstr_chunk(req, "<h1>Home Assistant</h1><div class=card>");
    page_msg(req, msg, ok);
    char st[200];
    snprintf(st, sizeof st, "<p>Status: <b>%s</b></p>",
             !c.uri[0] ? "aus (kein Broker eingetragen)" : mqtt_ha_connected() ? "verbunden" : "nicht verbunden");
    httpd_resp_sendstr_chunk(req, st);
    httpd_resp_sendstr_chunk(req, "<form method=post action=/mqtt><label for=u>Broker</label>"
                                  "<input id=u name=uri maxlength=95 autocapitalize=none autocorrect=off spellcheck=false "
                                  "placeholder='mqtt://homeassistant.local:1883' value='");
    httpd_resp_sendstr_chunk(req, uri);
    httpd_resp_sendstr_chunk(req, "'><label for=n>Benutzer</label><input id=n name=user maxlength=47 autocapitalize=none "
                                  "autocorrect=off autocomplete=off value='");
    httpd_resp_sendstr_chunk(req, user);
    httpd_resp_sendstr_chunk(req, "'><label for=w>Passwort</label><input id=w name=pass type=password maxlength=63 "
                                  "autocomplete=new-password placeholder='");
    httpd_resp_sendstr_chunk(req, c.pass[0] ? "gespeichert &ndash; leer lassen = unver&auml;ndert (gleicher Broker)" : "");
    httpd_resp_sendstr_chunk(req, "'><button>Speichern und verbinden</button></form></div>"
                                  "<p>Broker leer lassen schaltet MQTT aus. Das Ger&auml;t &bdquo;OpenCatFeed&ldquo; erscheint in "
                                  "Home Assistant von selbst (MQTT-Integration). Verschl&uuml;sselte Verbindungen (mqtts://) "
                                  "werden nicht unterst&uuml;tzt.</p><p class=links><a href=/>&larr; Zur App</a></p>");
    httpd_resp_sendstr_chunk(req, PAGE_TAIL);
    return httpd_resp_sendstr_chunk(req, NULL);
}

static esp_err_t h_mqtt_page(httpd_req_t *req) { return send_mqtt_page(req, NULL, false, NULL); }

static esp_err_t h_mqtt_save(httpd_req_t *req)
{
    char body[700];   // uri (95), user (47), password (63), each up to 3x when %-encoded
    mqtt_cfg_t old, c;
    mqtt_ha_load(&old);
    memset(&c, 0, sizeof c);
    if (!read_body(req, body, sizeof body)) return send_mqtt_page(req, "Eingabe zu lang oder unvollst&auml;ndig.", false, NULL);
    if (!form_field(body, "uri", c.uri, sizeof c.uri)) return send_mqtt_page(req, "Broker-Adresse zu lang (h&ouml;chstens 95 Zeichen).", false, NULL);
    if (!form_field(body, "user", c.user, sizeof c.user)) return send_mqtt_page(req, "Benutzername zu lang (h&ouml;chstens 47 Zeichen).", false, &c);
    if (!form_field(body, "pass", c.pass, sizeof c.pass)) return send_mqtt_page(req, "Passwort zu lang (h&ouml;chstens 63 Zeichen).", false, &c);
    if (!c.pass[0] && c.uri[0] && !strcmp(c.uri, old.uri) && !strcmp(c.user, old.user)) strcpy(c.pass, old.pass);   // same broker+user only
    if (!strncmp(c.uri, "mqtts://", 8))
        return send_mqtt_page(req, "mqtts:// (TLS) wird nicht unterst&uuml;tzt &ndash; bitte mqtt:// verwenden.", false, &c);
    if (c.uri[0] && (strncmp(c.uri, "mqtt://", 7) || !c.uri[7]))
        return send_mqtt_page(req, "Die Broker-Adresse beginnt mit mqtt://, z.&nbsp;B. mqtt://homeassistant.local:1883", false, &c);
    if (!mqtt_ha_save(&c)) return send_mqtt_page(req, "Speichern fehlgeschlagen.", false, &c);
    return send_mqtt_page(req, c.uri[0] ? "Gespeichert &ndash; verbindet sich." : "Gespeichert &ndash; MQTT ist aus.", true, NULL);
}

// ---------------------------------------------------------------- API v1 (since 1.12.0): token, info, learn, Wi-Fi reset
#define TOKEN_LEN 32
static char s_token[TOKEN_LEN + 1];   // "" = protection off
static bool s_token_loaded;

static void token_load(void)
{
    if (s_token_loaded) return;
    s_token_loaded = true;
    size_t n = sizeof s_token;
    if (!store2_get("tok", s_token, &n) || n != sizeof s_token || strlen(s_token) != TOKEN_LEN) s_token[0] = 0;
}

static bool token_save(void) { return store2_set("tok", s_token, sizeof s_token); }

void web_token_clear(void)
{
    token_load();
    s_token[0] = 0;
    token_save();
}

static bool token_eq(const char *a)   // constant time over the token length
{
    if (strlen(a) != TOKEN_LEN) return false;
    unsigned d = 0;
    for (int i = 0; i < TOKEN_LEN; i++) d |= (unsigned)(a[i] ^ s_token[i]);
    return d == 0;
}

bool web_auth_ok(httpd_req_t *req)
{
    token_load();
    if (!s_token[0] || via_setup_net(req)) return true;
    char v[TOKEN_LEN + 16];
    if (httpd_req_get_hdr_value_str(req, "Authorization", v, sizeof v) == ESP_OK && !strncmp(v, "Bearer ", 7) && token_eq(v + 7))
        return true;
    size_t n = sizeof v;
    return httpd_req_get_cookie_val(req, "ocf_token", v, &n) == ESP_OK && token_eq(v);
}

esp_err_t web_send_401(httpd_req_t *req)
{
    httpd_resp_set_status(req, "401 Unauthorized");
    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    return httpd_resp_sendstr(req, "Zugangsschluessel fehlt oder falsch");
}

static void hub_id(char out[8])
{
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(out, 8, "%02x%02x%02x", mac[3], mac[4], mac[5]);   // same as the MQTT base "opencatfeed/<id>"
}

static esp_err_t h_info(httpd_req_t *req)
{
    token_load();
    char id[8];
    hub_id(id);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "api", 1);
    cJSON_AddStringToObject(j, "fw", ota_version());
    cJSON_AddStringToObject(j, "variant", OCF_VARIANT);
    cJSON_AddStringToObject(j, "id", id);
    cJSON_AddStringToObject(j, "name", "OpenCatFeed");
    cJSON_AddBoolToObject(j, "token_on", s_token[0] != 0);
    return send_json(req, j);
}

// GET: {on, token?} - the token only for a request that already carries it. POST {on: true|false, renew?: true}
static esp_err_t send_token(httpd_req_t *req, bool show)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "on", s_token[0] != 0);
    if (show && s_token[0]) cJSON_AddStringToObject(j, "token", s_token);
    return send_json(req, j);
}

static esp_err_t h_token_get(httpd_req_t *req)
{
    token_load();
    return send_token(req, s_token[0] && web_auth_ok(req));
}

static esp_err_t h_token_set(httpd_req_t *req)
{
    token_load();
    cJSON *in = read_json(req);
    cJSON *on = in ? cJSON_GetObjectItem(in, "on") : NULL, *renew = in ? cJSON_GetObjectItem(in, "renew") : NULL;
    const bool want = cJSON_IsBool(on) ? cJSON_IsTrue(on) : s_token[0] != 0;
    const bool new_one = want && (!s_token[0] || cJSON_IsTrue(renew));
    const bool bad = !in || (on && !cJSON_IsBool(on));
    cJSON_Delete(in);
    if (bad) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "on ist true oder false");
    if (new_one) {
        static const char abc[] = "abcdefghijkmnopqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789";
        for (int i = 0; i < TOKEN_LEN; i++) s_token[i] = abc[esp_random() % (sizeof abc - 1)];
        s_token[TOKEN_LEN] = 0;
    } else if (!want) s_token[0] = 0;
    if (!token_save()) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Speichern fehlgeschlagen");
    return send_token(req, true);
}

static esp_err_t send_learn(httpd_req_t *req)
{
    uint8_t c[7];
    cJSON *j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "remaining", hub_learn_remaining());
    if (hub_learn_last(c)) add_chip_hex(cJSON_AddArrayToObject(j, "last"), c);
    return send_json(req, j);
}

static esp_err_t h_learn_get(httpd_req_t *req) { return send_learn(req); }

// POST {seconds: 1..120 | 0}: open the window in which the next chip at the feeder is learned (animal 1), 0 = stop
static esp_err_t h_learn_set(httpd_req_t *req)
{
    cJSON *in = read_json(req);
    cJSON *v = in ? cJSON_GetObjectItem(in, "seconds") : NULL;
    const bool ok = cJSON_IsNumber(v) && v->valueint >= 0 && v->valueint <= 120;
    const int secs = ok ? v->valueint : 0;
    cJSON_Delete(in);
    if (!ok) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "seconds 0...120");
    if (secs && !hub_dev_count()) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Kein Napf gekoppelt");
    hub_learn_start(secs);
    return send_learn(req);
}

static void restart_into_setup(void *arg) { vTaskDelay(pdMS_TO_TICKS(800)); net_open_setup_and_restart(); vTaskDelete(NULL); }

static esp_err_t h_wifi_reset(httpd_req_t *req)   // keeps the stored Wi-Fi, restarts into the setup window
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ok", true);
    esp_err_t r = send_json(req, j);
    xTaskCreate(restart_into_setup, "wifi_reset", 2560, NULL, 3, NULL);   // answer first, then restart
    return r;
}

// ---------------------------------------------------------------- start
// since 1.13.6, CSRF: no foreign web page may write (a form to /wifi, a blob to /api/update). The app's Origin equals Host
// under any name; HA and curl send none. Missing passes; different, "null" or overlong does not (docs/API.md).
static bool same_origin(httpd_req_t *req)
{
    char o[96], h[64];
    esp_err_t e = httpd_req_get_hdr_value_str(req, "Origin", o, sizeof o);
    if (e == ESP_ERR_NOT_FOUND) return true;
    const char *p = e == ESP_OK ? strstr(o, "://") : NULL;
    return p && httpd_req_get_hdr_value_str(req, "Host", h, sizeof h) == ESP_OK && !strcmp(p + 3, h);
}

esp_err_t web_marked(httpd_req_t *req)
{
    esp_err_t (*h)(httpd_req_t *) = (esp_err_t (*)(httpd_req_t *))req->user_ctx;
    if (req->method != HTTP_GET && !same_origin(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "fremde Herkunft");
    if (req->method != HTTP_GET && !web_auth_ok(req)) return web_send_401(req);   // since 1.12.0
    memwatch_begin(MW_WEB, req->uri);
    esp_err_t r = h(req);
    memwatch_end(MW_WEB);
    return r;
}

void web_start(void)
{
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.max_uri_handlers = 68;   // 44 here, the rest for web_health.c and web_diary.c
    cfg.recv_wait_timeout = 15;   // firmware upload over a busy radio
    cfg.stack_size = 6144;
    cfg.lru_purge_enable = true;
    cfg.max_open_sockets = 5;   // since 1.10.0 (was 7): lwIP has 10 sockets; MQTT, SNTP and the guard's probe need some too
    httpd_handle_t srv;
    if (httpd_start(&srv, &cfg) != ESP_OK) {
        ESP_LOGE(TAG, "http server failed");
        return;
    }
    const httpd_uri_t uris[] = {
        {.uri = "/", .method = HTTP_GET, .handler = h_index},
        {.uri = "/index.html", .method = HTTP_GET, .handler = h_index},
        {.uri = "/manifest.webmanifest", .method = HTTP_GET, .handler = h_manifest},
        {.uri = "/icon-180.png", .method = HTTP_GET, .handler = h_icon180},
        {.uri = "/icon-512.png", .method = HTTP_GET, .handler = h_icon512},
        {.uri = "/api/state", .method = HTTP_GET, .handler = h_state},
        {.uri = "/api/events", .method = HTTP_GET, .handler = h_events},
        {.uri = "/api/tare", .method = HTTP_POST, .handler = h_tare},
        {.uri = "/api/target", .method = HTTP_POST, .handler = h_target},
        {.uri = "/api/close_delay", .method = HTTP_POST, .handler = h_close_delay},
        {.uri = "/api/bowls", .method = HTTP_POST, .handler = h_bowls},
        {.uri = "/api/fill", .method = HTTP_GET, .handler = h_fill_get},
        {.uri = "/api/fill", .method = HTTP_POST, .handler = h_fill_set},
        {.uri = "/api/selftest/hang", .method = HTTP_POST, .handler = h_selftest_hang},
        {.uri = "/api/info", .method = HTTP_GET, .handler = h_info},
        {.uri = "/api/token", .method = HTTP_GET, .handler = h_token_get},
        {.uri = "/api/token", .method = HTTP_POST, .handler = h_token_set},
        {.uri = "/api/learn", .method = HTTP_GET, .handler = h_learn_get},
        {.uri = "/api/learn", .method = HTTP_POST, .handler = h_learn_set},
        {.uri = "/api/wifi/reset", .method = HTTP_POST, .handler = h_wifi_reset},
        {.uri = "/api/storage", .method = HTTP_GET, .handler = h_storage},
        {.uri = "/api/storage/format", .method = HTTP_POST, .handler = h_storage_format},
        {.uri = "/api/log", .method = HTTP_GET, .handler = h_log},
        {.uri = "/api/get", .method = HTTP_POST, .handler = h_get},
        {.uri = "/api/update", .method = HTTP_POST, .handler = h_update},
        {.uri = "/api/settings", .method = HTTP_GET, .handler = h_settings_get},
        {.uri = "/api/settings", .method = HTTP_POST, .handler = h_settings_set},
        {.uri = "/api/cat", .method = HTTP_GET, .handler = h_cat_get},
        {.uri = "/api/cat", .method = HTTP_POST, .handler = h_cat_set},
        {.uri = "/api/chips", .method = HTTP_GET, .handler = h_chips_get},
        {.uri = "/api/chips", .method = HTTP_POST, .handler = h_chips_set},
        {.uri = "/api/photo", .method = HTTP_GET, .handler = h_photo_get},
        {.uri = "/api/photo", .method = HTTP_POST, .handler = h_photo_set},
        {.uri = "/api/photo", .method = HTTP_DELETE, .handler = h_photo_delete},
        {.uri = "/api/pair", .method = HTTP_POST, .handler = h_pair},
        {.uri = "/api/forget", .method = HTTP_POST, .handler = h_forget},
        {.uri = "/api/pet/delete", .method = HTTP_POST, .handler = h_pet_delete},
        {.uri = "/api/food", .method = HTTP_GET, .handler = h_food_get},
        {.uri = "/api/food", .method = HTTP_POST, .handler = h_food_set},
        {.uri = "/api/sorts", .method = HTTP_GET, .handler = h_sorts_get},
        {.uri = "/api/sorts", .method = HTTP_POST, .handler = h_sorts_set},
        {.uri = "/mqtt", .method = HTTP_GET, .handler = h_mqtt_page},
        {.uri = "/mqtt", .method = HTTP_POST, .handler = h_mqtt_save},
        {.uri = "/wifi", .method = HTTP_GET, .handler = h_setup_page},
        {.uri = "/wifi", .method = HTTP_POST, .handler = h_setup_save},
    };
    _Static_assert(sizeof uris / sizeof uris[0] <= 46, "raise max_uri_handlers");
    for (size_t i = 0; i < sizeof uris / sizeof uris[0]; i++) {
        httpd_uri_t u = uris[i];   // every request goes through marked() for the memory watch
        u.user_ctx = (void *)u.handler;
        u.handler = web_marked;
        httpd_register_uri_handler(srv, &u);
    }
    web_health_register(srv);   // since 1.7.0: extras, medication plans, litter, weight
    web_diary_register(srv);    // since 1.7.0: diary and its photos (SD card)
    ESP_LOGI(TAG, "http server running");
}
