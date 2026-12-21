// HTTP API of the health module (docs/KONZEPT_TIER_GESUNDHEIT.md, "API-Vertrag"):
//   GET/POST /api/extras?pet=N   extras per day          {pet, v, extras: [{name, amount, unit, note}]}
//   GET/POST /api/meds?pet=N     medication plans        {pet, v, med_on, next, due, meds: [{name, dose, times,
//                                                          every_days, active, start, end}]}
//   litter and weight days: web_weight.c; request fields and chunked answers: web_fields.c (both since 1.14.0)
// Errors: HTTP 400 with a short German text. Answers are written in chunks from small buffers; requests are parsed
// with cJSON.
#include "health.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "cJSON.h"
#include "catinfo.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "memwatch.h"
#include "net.h"
#include "pets.h"
#include "settings.h"
#include "web_fields.h"
#include "web_util.h"

static const char *TAG = "web_health";

// Units of extras (health.h HU_*), UTF-8. "ug", Greek mu and "Stueck" are taken as well.
static const char *const UNITS[HU_N] = {"g", "mg", "\xc2\xb5g", "ml", "St\xc3\xbc" "ck", "Tropfen", "IE"};

static int unit_parse(const char *s)
{
    for (int i = 0; i < HU_N; i++) if (!strcmp(s, UNITS[i])) return i;
    if (!strcmp(s, "ug") || !strcmp(s, "\xce\xbcg")) return HU_UG;
    if (!strcmp(s, "Stueck")) return HU_PIECE;
    return -1;
}

// ---------------------------------------------------------------- extras
static esp_err_t send_extras(httpd_req_t *req, int pet)
{
    health_extra_t ex[HEALTH_EXTRAS];
    const int n = health_extras_get(pet, ex);
    jw_t w;
    jw_begin(&w, req);
    jw_fmt(&w, "{\"pet\":%d,\"v\":%lu,\"extras\":[", pet, (unsigned long)health_extras_version());
    for (int i = 0; i < n; i++) {
        jw_raw(&w, i ? ",{\"name\":" : "{\"name\":");
        jw_str(&w, ex[i].name);
        if (ex[i].amount10 % 10) jw_fmt(&w, ",\"amount\":%u.%u", ex[i].amount10 / 10u, ex[i].amount10 % 10u);
        else jw_fmt(&w, ",\"amount\":%u", ex[i].amount10 / 10u);
        jw_raw(&w, ",\"unit\":");
        jw_str(&w, UNITS[ex[i].unit < HU_N ? ex[i].unit : HU_G]);
        jw_raw(&w, ",\"note\":");
        jw_str(&w, ex[i].note);
        jw_raw(&w, "}");
    }
    jw_raw(&w, "]}");
    return jw_end(&w);
}

static const char *extra_parse(const cJSON *e, health_extra_t *x)
{
    if (!cJSON_IsObject(e)) return "Zusatz: Objekt erwartet";
    if (!wf_text(e, "name", x->name, sizeof x->name, true)) return "Zusatz: Name fehlt oder zu lang (hoechstens 23 Byte)";
    double a = -1;
    if (!wf_num(e, "amount", 0, 6553.5, &a) || a < 0) return "Zusatz: Menge fehlt oder ungueltig (0 bis 6553,5)";
    x->amount10 = (uint16_t)lround(a * 10);
    const cJSON *u = wf_item(e, "unit");
    const int unit = cJSON_IsString(u) ? unit_parse(u->valuestring) : -1;
    if (unit < 0) return "Zusatz: Einheit unbekannt (g, mg, \xc2\xb5g, ml, St\xc3\xbc" "ck, Tropfen, IE)";
    x->unit = (uint8_t)unit;
    if (!wf_text(e, "note", x->note, sizeof x->note, false)) return "Zusatz: Notiz zu lang (hoechstens 31 Byte)";
    return NULL;
}

static esp_err_t h_extras_get(httpd_req_t *req)
{
    const int pet = wf_pet(req, NULL, false);
    return pet < 0 ? wf_bad(req, "Tier unbekannt") : send_extras(req, pet);
}

static esp_err_t h_extras_set(httpd_req_t *req)
{
    cJSON *in = web_read_json(req, 2048);
    if (!in) return wf_bad(req, "JSON ungueltig oder zu lang");
    const int pet = wf_pet(req, in, false);
    const char *err = pet < 0 ? "Tier unbekannt" : NULL;
    const cJSON *arr = cJSON_GetObjectItemCaseSensitive(in, "extras");
    if (!err && (!cJSON_IsArray(arr) || cJSON_GetArraySize(arr) > HEALTH_EXTRAS))
        err = "extras: Liste mit hoechstens 6 Eintraegen erwartet";
    health_extra_t ex[HEALTH_EXTRAS];
    memset(ex, 0, sizeof ex);
    int n = 0;
    const cJSON *e;
    if (!err) cJSON_ArrayForEach(e, arr) {
        if ((err = extra_parse(e, &ex[n])) != NULL) break;
        n++;
    }
    cJSON_Delete(in);
    if (err) return wf_bad(req, err);
    if (!health_extras_set(pet, ex, n)) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Speichern fehlgeschlagen");
    return send_extras(req, pet);
}

// ---------------------------------------------------------------- medication plans
static esp_err_t send_meds(httpd_req_t *req, int pet)
{
    health_med_t m[HEALTH_MEDS];
    const int n = health_meds_get(pet, m);
    bool due;
    const uint32_t next = health_med_next(pet, &due);
    char ds[11];
    jw_t w;
    jw_begin(&w, req);
    jw_fmt(&w, "{\"pet\":%d,\"v\":%lu,\"med_on\":%s,\"next\":%lu,\"due\":%s,\"last\":%lu,\"meds\":[", pet,
           (unsigned long)health_med_version(), settings_med_on() ? "true" : "false", (unsigned long)next,
           due ? "true" : "false", (unsigned long)health_med_given_last(pet));
    for (int i = 0; i < n; i++) {
        jw_raw(&w, i ? ",{\"name\":" : "{\"name\":");
        jw_str(&w, m[i].name);
        jw_raw(&w, ",\"dose\":");
        jw_str(&w, m[i].dose);
        jw_raw(&w, ",\"times\":[");
        for (int j = 0; j < 4 && m[i].times[j] < 1440; j++)
            jw_fmt(&w, "%s\"%02u:%02u\"", j ? "," : "", m[i].times[j] / 60u, m[i].times[j] % 60u);
        health_day_str(health_day_of(m[i].start), ds);
        jw_fmt(&w, "],\"every_days\":%u,\"active\":%s,\"on_demand\":%s,\"start\":\"%s\",\"end\":", m[i].every_days,
               m[i].active ? "true" : "false", (m[i].flags & HEALTH_MED_ON_DEMAND) ? "true" : "false", ds);
        if (m[i].end) {
            health_day_str(health_day_of(m[i].end), ds);
            jw_fmt(&w, "\"%s\"}", ds);
        } else jw_raw(&w, "null}");
    }
    jw_raw(&w, "]}");
    return jw_end(&w);
}

// Date field "JJJJ-MM-TT" -> local day; missing/"" = def
static bool date_get(const cJSON *o, const char *k, int def, int *day)
{
    const cJSON *v = wf_item(o, k);
    *day = def;
    if (!v || (cJSON_IsString(v) && !v->valuestring[0])) return true;
    if (!cJSON_IsString(v)) return false;
    *day = health_day_parse(v->valuestring);
    return *day >= 0;
}

static const char *med_parse(const cJSON *e, health_med_t *m)
{
    if (!cJSON_IsObject(e)) return "Plan: Objekt erwartet";
    if (!wf_text(e, "name", m->name, sizeof m->name, true)) return "Plan: Name fehlt oder zu lang (hoechstens 23 Byte)";
    if (!wf_text(e, "dose", m->dose, sizeof m->dose, false)) return "Plan: Dosis zu lang (hoechstens 15 Byte)";
    const cJSON *ts = wf_item(e, "times");
    const int nt = cJSON_IsArray(ts) ? cJSON_GetArraySize(ts) : 0;
    const cJSON *od = wf_item(e, "on_demand");
    if (od && !cJSON_IsBool(od)) return "Plan: on_demand ungueltig";
    m->flags = cJSON_IsTrue(od) ? HEALTH_MED_ON_DEMAND : 0;
    if (nt < (m->flags ? 0 : 1) || nt > 4) return "Plan: 1 bis 4 Uhrzeiten erwartet (bei Bedarf 0 bis 4)";
    for (int j = 0; j < 4; j++) m->times[j] = 0xFFFF;
    int j = 0;
    const cJSON *t;
    cJSON_ArrayForEach(t, ts) {
        const int min = cJSON_IsString(t) ? wf_hhmm(t->valuestring) : -1;
        if (min < 0) return "Plan: Uhrzeit ungueltig (HH:MM)";
        m->times[j++] = (uint16_t)min;
    }
    double ed = 1;
    if (!wf_num(e, "every_days", 1, 255, &ed) || ed != floor(ed)) return "Plan: every_days ungueltig (1 bis 255)";
    m->every_days = (uint8_t)ed;
    const cJSON *a = wf_item(e, "active");
    if (!a) m->active = 1;
    else if (cJSON_IsBool(a)) m->active = cJSON_IsTrue(a) ? 1 : 0;
    else if (cJSON_IsNumber(a) && (a->valuedouble == 0 || a->valuedouble == 1)) m->active = (uint8_t)a->valueint;
    else return "Plan: active ungueltig";
    const int today = net_time_synced() ? health_day_of((uint32_t)time(NULL)) : -1;
    int sd, end;
    if (!date_get(e, "start", today, &sd)) return "Plan: Beginn ungueltig (JJJJ-MM-TT)";
    if (sd < 0) return "Uhr nicht gestellt: Beginn angeben";
    if (!date_get(e, "end", -1, &end)) return "Plan: Ende ungueltig (JJJJ-MM-TT)";
    if (end >= 0 && end < sd) return "Plan: Ende vor Beginn";
    m->start = health_day_time(sd, 0);
    m->end = end >= 0 ? health_day_time(end, 0) : 0;
    return NULL;
}

static esp_err_t h_meds_get(httpd_req_t *req)
{
    const int pet = wf_pet(req, NULL, false);
    return pet < 0 ? wf_bad(req, "Tier unbekannt") : send_meds(req, pet);
}

static esp_err_t h_meds_set(httpd_req_t *req)
{
    cJSON *in = web_read_json(req, 2048);
    if (!in) return wf_bad(req, "JSON ungueltig oder zu lang");
    const int pet = wf_pet(req, in, false);
    const char *err = pet < 0 ? "Tier unbekannt" : NULL;
    const cJSON *arr = cJSON_GetObjectItemCaseSensitive(in, "meds");
    if (!err && (!cJSON_IsArray(arr) || cJSON_GetArraySize(arr) > HEALTH_MEDS))
        err = "meds: Liste mit hoechstens 6 Plaenen erwartet";
    health_med_t m[HEALTH_MEDS];
    memset(m, 0, sizeof m);
    int n = 0;
    const cJSON *e;
    if (!err) cJSON_ArrayForEach(e, arr) {
        if ((err = med_parse(e, &m[n])) != NULL) break;
        n++;
    }
    cJSON_Delete(in);
    if (err) return wf_bad(req, err);
    // a new plan starting today counts from now on (not from midnight: else the morning dose is due at once)
    if (net_time_synced()) {
        static health_med_t old[HEALTH_MEDS];
        const int no = health_meds_get(pet, old);
        const uint32_t now = (uint32_t)time(NULL), midnight = health_day_time(health_day_of(now), 0);
        for (int i = 0; i < n; i++) {
            bool known = false;
            for (int k = 0; k < no && !known; k++) known = !strcmp(old[k].name, m[i].name);
            if (!known && m[i].start == midnight) m[i].start = now;
        }
    }
    if (!health_meds_set(pet, m, n)) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Speichern fehlgeschlagen");
    return send_meds(req, pet);
}

// A dose given without the diary (no SD card): POST /api/meds/given {pet, t?} -> like GET /api/meds
static esp_err_t h_med_given(httpd_req_t *req)
{
    cJSON *in = web_read_json(req, 256);
    if (!in) return wf_bad(req, "JSON ungueltig oder zu lang");
    const int pet = wf_pet(req, in, false);
    const cJSON *t = cJSON_GetObjectItemCaseSensitive(in, "t");
    uint32_t when = (uint32_t)time(NULL);
    const bool ok_t = !t || (cJSON_IsNumber(t) && t->valuedouble >= 1577836800.0 && t->valuedouble < 4294967296.0);
    if (ok_t && t) when = (uint32_t)t->valuedouble;
    cJSON_Delete(in);
    if (pet < 0) return wf_bad(req, "Tier unbekannt");
    if (!ok_t) return wf_bad(req, "Zeit ungueltig");
    health_med_given(pet, when);
    return send_meds(req, pet);
}

// ---------------------------------------------------------------- registration
void web_health_register(httpd_handle_t srv)
{
    static const struct {
        const char *uri;
        httpd_method_t method;
        esp_err_t (*handler)(httpd_req_t *);
    } uris[] = {
        {"/api/extras", HTTP_GET, h_extras_get},
        {"/api/extras", HTTP_POST, h_extras_set},
        {"/api/meds", HTTP_GET, h_meds_get},
        {"/api/meds", HTTP_POST, h_meds_set},
        {"/api/litter", HTTP_GET, web_litter_get},
        {"/api/litter", HTTP_POST, web_litter_add},
        {"/api/weight", HTTP_POST, web_weight_set},
        {"/api/weight/mark", HTTP_POST, web_weight_mark},
        {"/api/weight/check", HTTP_POST, web_weight_check},
        {"/api/meds/given", HTTP_POST, h_med_given},
    };
    _Static_assert(sizeof uris / sizeof uris[0] <= 10, "web.c reserves 10 handlers for the health module");
    for (size_t i = 0; i < sizeof uris / sizeof uris[0]; i++) {
        const httpd_uri_t u = {.uri = uris[i].uri, .method = uris[i].method, .handler = web_marked,
                               .user_ctx = (void *)uris[i].handler};
        if (httpd_register_uri_handler(srv, &u) != ESP_OK) ESP_LOGW(TAG, "cannot register %s", uris[i].uri);
    }
}
