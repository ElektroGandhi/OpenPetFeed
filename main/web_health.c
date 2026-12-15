// HTTP API of the health module (docs/KONZEPT_TIER_GESUNDHEIT.md, "API-Vertrag"):
//   GET/POST /api/extras?pet=N   extras per day          {pet, v, extras: [{name, amount, unit, note}]}
//   GET/POST /api/meds?pet=N     medication plans        {pet, v, med_on, next, due, meds: [{name, dose, times,
//                                                          every_days, active, start, end}]}
//   GET /api/litter?pet=N        litter/weight days      {pet, v, days: [{day, weight_g, visits, urine, feces, secs, src}]}
//   POST /api/litter             one visit {pet, t?, weight_g?, secs?, kind?}           -> like GET /api/litter
//   POST /api/weight             weight by hand {pet, weight_g, t?}, also the profile  -> like GET /api/litter
// Errors: HTTP 400 with a short German text. Answers are written in chunks from small buffers (180 litter days as
// a cJSON tree would need tens of KB of heap); requests are parsed with cJSON.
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

static esp_err_t bad(httpd_req_t *req, const char *msg) { return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, msg); }

// ---------------------------------------------------------------- answer in chunks
typedef struct {
    httpd_req_t *req;
    size_t n;
    bool err;
    char buf[480];
} jw_t;

static void jw_begin(jw_t *w, httpd_req_t *req)
{
    w->req = req;
    w->n = 0;
    w->err = false;
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
}

static void jw_flush(jw_t *w)
{
    if (w->n && !w->err) w->err = httpd_resp_send_chunk(w->req, w->buf, (ssize_t)w->n) != ESP_OK;
    w->n = 0;
}

static void jw_put(jw_t *w, const char *s, size_t n)
{
    while (n--) {
        if (w->n == sizeof w->buf) jw_flush(w);
        w->buf[w->n++] = *s++;
    }
}

static void jw_raw(jw_t *w, const char *s) { jw_put(w, s, strlen(s)); }

static void __attribute__((format(printf, 2, 3))) jw_fmt(jw_t *w, const char *fmt, ...)
{
    char t[128];
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(t, sizeof t, fmt, ap);
    va_end(ap);
    if (n > 0) jw_put(w, t, (size_t)n < sizeof t ? (size_t)n : sizeof t - 1);
}

static void jw_str(jw_t *w, const char *s)   // JSON string
{
    jw_put(w, "\"", 1);
    for (; *s; s++) {
        const unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') {
            const char e[2] = {'\\', (char)c};
            jw_put(w, e, 2);
        } else if (c < 0x20) {
            char e[8];
            snprintf(e, sizeof e, "\\u%04x", c);
            jw_put(w, e, 6);
        } else jw_put(w, s, 1);
    }
    jw_put(w, "\"", 1);
}

static esp_err_t jw_end(jw_t *w)
{
    jw_flush(w);
    if (!w->err) w->err = httpd_resp_send_chunk(w->req, NULL, 0) != ESP_OK;
    return w->err ? ESP_FAIL : ESP_OK;
}

// ---------------------------------------------------------------- request fields
static const cJSON *item(const cJSON *o, const char *k)   // NULL also for JSON null
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
    return cJSON_IsNull(v) ? NULL : v;
}

// Animal: "pet" in the body, else ?pet=N, else (need false) the first animal. -1 = missing or no such animal.
static int req_pet(httpd_req_t *req, const cJSON *in, bool need)
{
    const cJSON *p = item(in, "pet");
    int pet;
    if (p) {
        if (!cJSON_IsNumber(p) || p->valuedouble != (double)p->valueint) return -1;
        pet = p->valueint;
    } else {
        pet = web_query_int(req, "pet", -1000);
        if (pet == -1000) {
            if (need) return -1;
            pet = web_query_pet(req);
        }
    }
    return pet >= 0 && pet < PETS_MAX && catinfo_pet_exists(pet) ? pet : -1;
}

// Text: missing = "" (need: invalid); must fit `field` with its NUL, no control characters
static bool text_get(const cJSON *o, const char *k, char *out, size_t field, bool need)
{
    const cJSON *s = item(o, k);
    out[0] = 0;
    if (!s) return !need;
    if (!cJSON_IsString(s)) return false;
    const size_t n = strlen(s->valuestring);
    if (n >= field || (need && !n)) return false;
    for (size_t i = 0; i < n; i++) if ((unsigned char)s->valuestring[i] < 0x20 || s->valuestring[i] == 0x7f) return false;
    memcpy(out, s->valuestring, n + 1);
    return true;
}

// Number: missing leaves *out; present must lie within lo..hi
static bool num_get(const cJSON *o, const char *k, double lo, double hi, double *out)
{
    const cJSON *v = item(o, k);
    if (!v) return true;
    if (!cJSON_IsNumber(v) || !(v->valuedouble >= lo && v->valuedouble <= hi)) return false;
    *out = v->valuedouble;
    return true;
}

static int hhmm_parse(const char *s)   // "HH:MM" or "H:MM" -> minute of the day, -1 = invalid
{
    const size_t n = strlen(s);
    if ((n != 4 && n != 5) || s[n - 3] != ':') return -1;
    int h = 0;
    for (size_t i = 0; i < n - 3; i++) {
        if (s[i] < '0' || s[i] > '9') return -1;
        h = h * 10 + (s[i] - '0');
    }
    if (s[n - 2] < '0' || s[n - 2] > '5' || s[n - 1] < '0' || s[n - 1] > '9' || h > 23) return -1;
    return h * 60 + (s[n - 2] - '0') * 10 + (s[n - 1] - '0');
}

// Time of a value: "t" (unix seconds) or now; NULL = ok
static const char *time_get(const cJSON *in, uint32_t *t)
{
    const cJSON *v = item(in, "t");
    const uint32_t now = (uint32_t)time(NULL);
    if (!v) {
        if (!net_time_synced()) return "Uhr nicht gestellt: Zeit t angeben";
        *t = now;
        return NULL;
    }
    if (!cJSON_IsNumber(v) || !(v->valuedouble >= 1577836800.0 && v->valuedouble <= 4294967295.0) ||
        (net_time_synced() && v->valuedouble > (double)now + 86400.0))
        return "Zeit t ungueltig (Unixzeit in Sekunden)";
    *t = (uint32_t)v->valuedouble;
    return NULL;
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
    if (!text_get(e, "name", x->name, sizeof x->name, true)) return "Zusatz: Name fehlt oder zu lang (hoechstens 23 Byte)";
    double a = -1;
    if (!num_get(e, "amount", 0, 6553.5, &a) || a < 0) return "Zusatz: Menge fehlt oder ungueltig (0 bis 6553,5)";
    x->amount10 = (uint16_t)lround(a * 10);
    const cJSON *u = item(e, "unit");
    const int unit = cJSON_IsString(u) ? unit_parse(u->valuestring) : -1;
    if (unit < 0) return "Zusatz: Einheit unbekannt (g, mg, \xc2\xb5g, ml, St\xc3\xbc" "ck, Tropfen, IE)";
    x->unit = (uint8_t)unit;
    if (!text_get(e, "note", x->note, sizeof x->note, false)) return "Zusatz: Notiz zu lang (hoechstens 31 Byte)";
    return NULL;
}

static esp_err_t h_extras_get(httpd_req_t *req)
{
    const int pet = req_pet(req, NULL, false);
    return pet < 0 ? bad(req, "Tier unbekannt") : send_extras(req, pet);
}

static esp_err_t h_extras_set(httpd_req_t *req)
{
    cJSON *in = web_read_json(req, 2048);
    if (!in) return bad(req, "JSON ungueltig oder zu lang");
    const int pet = req_pet(req, in, false);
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
    if (err) return bad(req, err);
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
    const cJSON *v = item(o, k);
    *day = def;
    if (!v || (cJSON_IsString(v) && !v->valuestring[0])) return true;
    if (!cJSON_IsString(v)) return false;
    *day = health_day_parse(v->valuestring);
    return *day >= 0;
}

static const char *med_parse(const cJSON *e, health_med_t *m)
{
    if (!cJSON_IsObject(e)) return "Plan: Objekt erwartet";
    if (!text_get(e, "name", m->name, sizeof m->name, true)) return "Plan: Name fehlt oder zu lang (hoechstens 23 Byte)";
    if (!text_get(e, "dose", m->dose, sizeof m->dose, false)) return "Plan: Dosis zu lang (hoechstens 15 Byte)";
    const cJSON *ts = item(e, "times");
    const int nt = cJSON_IsArray(ts) ? cJSON_GetArraySize(ts) : 0;
    const cJSON *od = item(e, "on_demand");
    if (od && !cJSON_IsBool(od)) return "Plan: on_demand ungueltig";
    m->flags = cJSON_IsTrue(od) ? HEALTH_MED_ON_DEMAND : 0;
    if (nt < (m->flags ? 0 : 1) || nt > 4) return "Plan: 1 bis 4 Uhrzeiten erwartet (bei Bedarf 0 bis 4)";
    for (int j = 0; j < 4; j++) m->times[j] = 0xFFFF;
    int j = 0;
    const cJSON *t;
    cJSON_ArrayForEach(t, ts) {
        const int min = cJSON_IsString(t) ? hhmm_parse(t->valuestring) : -1;
        if (min < 0) return "Plan: Uhrzeit ungueltig (HH:MM)";
        m->times[j++] = (uint16_t)min;
    }
    double ed = 1;
    if (!num_get(e, "every_days", 1, 255, &ed) || ed != floor(ed)) return "Plan: every_days ungueltig (1 bis 255)";
    m->every_days = (uint8_t)ed;
    const cJSON *a = item(e, "active");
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
    const int pet = req_pet(req, NULL, false);
    return pet < 0 ? bad(req, "Tier unbekannt") : send_meds(req, pet);
}

static esp_err_t h_meds_set(httpd_req_t *req)
{
    cJSON *in = web_read_json(req, 2048);
    if (!in) return bad(req, "JSON ungueltig oder zu lang");
    const int pet = req_pet(req, in, false);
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
    if (err) return bad(req, err);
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
    if (!in) return bad(req, "JSON ungueltig oder zu lang");
    const int pet = req_pet(req, in, false);
    const cJSON *t = cJSON_GetObjectItemCaseSensitive(in, "t");
    uint32_t when = (uint32_t)time(NULL);
    const bool ok_t = !t || (cJSON_IsNumber(t) && t->valuedouble >= 1577836800.0 && t->valuedouble < 4294967296.0);
    if (ok_t && t) when = (uint32_t)t->valuedouble;
    cJSON_Delete(in);
    if (pet < 0) return bad(req, "Tier unbekannt");
    if (!ok_t) return bad(req, "Zeit ungueltig");
    health_med_given(pet, when);
    return send_meds(req, pet);
}

// ---------------------------------------------------------------- litter and weight
static esp_err_t send_litter(httpd_req_t *req, int pet)
{
    enum { CHUNK = 15 };
    health_day_t d[CHUNK];
    char ds[11];
    jw_t w;
    jw_begin(&w, req);
    jw_fmt(&w, "{\"pet\":%d,\"v\":%lu,\"days\":[", pet, (unsigned long)health_litter_version());
    int skip = 0, n;
    do {
        n = health_days_from(pet, skip, d, CHUNK);
        for (int i = 0; i < n; i++) {
            health_day_str(d[i].day, ds);
            jw_fmt(&w, "%s{\"day\":\"%s\",\"weight_g\":%u,\"visits\":%u,\"urine\":%u,\"feces\":%u,\"secs\":%u,\"src\":%u}",
                   skip + i ? "," : "", ds, d[i].weight_g, d[i].visits, d[i].urine, d[i].feces, d[i].secs, d[i].src);
        }
        skip += n;
    } while (n == CHUNK && !w.err);
    jw_raw(&w, "]}");
    return jw_end(&w);
}

const char *health_litter_json(int pet, const cJSON *in)
{
    if (!cJSON_IsObject(in)) return "JSON-Objekt erwartet";
    uint32_t t;
    const char *err = time_get(in, &t);
    if (err) return err;
    double wg = 0, kg = -1, secs = 0;
    if (!num_get(in, "weight_g", 0, 65000, &wg)) return "Gewicht ungueltig (0 bis 65000 g)";
    if (!item(in, "weight_g")) {
        if (!num_get(in, "weight_kg", 0, 65, &kg)) return "Gewicht ungueltig (0 bis 65 kg)";
        if (kg >= 0) wg = kg * 1000;
    }
    if (!num_get(in, "secs", 0, 65535, &secs)) return "Dauer ungueltig (0 bis 65535 s)";
    int kind = 0;
    const cJSON *k = item(in, "kind");
    if (cJSON_IsString(k)) {
        const char *s = k->valuestring;
        kind = !s[0] ? 0 : !strcmp(s, "urine") ? 1 : !strcmp(s, "feces") ? 2 : !strcmp(s, "both") ? 3 : -1;
    } else if (k) kind = cJSON_IsNumber(k) && k->valuedouble == (double)k->valueint && k->valueint >= 0 && k->valueint <= 3 ? k->valueint : -1;
    if (kind < 0) return "Art ungueltig (urine, feces, both)";
    const cJSON *vi = item(in, "visit");   // since 1.10.3: {"visit": false} = a late weight of a visit already counted
    if (vi && !cJSON_IsBool(vi)) return "visit ist true oder false";
    if (cJSON_IsFalse(vi)) {
        if (wg < 1) return "Gewicht fehlt";
        if (!health_litter_weight(pet, t, (uint16_t)lround(wg))) return "Nicht gespeichert (Tag zu alt oder Speicher voll)";
        if (wg >= 500 && t + 86400 >= (double)time(NULL)) pets_weight_from_scale(pet, health_scale_weight(pet, (uint32_t)t));
        return NULL;
    }
    if (!health_litter_visit(pet, t, (uint16_t)lround(wg), (uint16_t)lround(secs), (uint8_t)kind))
        return "Nicht gespeichert (Tag zu alt oder Speicher voll)";
    if (wg >= 500 && t + 86400 >= (double)time(NULL)) pets_weight_from_scale(pet, health_scale_weight(pet, (uint32_t)t));   // recent, not by hand
    return NULL;
}

static esp_err_t h_litter_get(httpd_req_t *req)
{
    const int pet = req_pet(req, NULL, false);
    return pet < 0 ? bad(req, "Tier unbekannt") : send_litter(req, pet);
}

static esp_err_t h_litter_add(httpd_req_t *req)
{
    cJSON *in = web_read_json(req, 512);
    if (!in) return bad(req, "JSON ungueltig oder zu lang");
    const int pet = req_pet(req, in, true);
    const char *err = pet < 0 ? "Tier fehlt oder unbekannt" : health_litter_json(pet, in);
    cJSON_Delete(in);
    return err ? bad(req, err) : send_litter(req, pet);
}

static esp_err_t h_weight(httpd_req_t *req)
{
    cJSON *in = web_read_json(req, 512);
    if (!in) return bad(req, "JSON ungueltig oder zu lang");
    const int pet = req_pet(req, in, true);
    const char *err = pet < 0 ? "Tier fehlt oder unbekannt" : NULL;
    uint32_t t = 0;
    double wg = -1, kg = -1;
    if (!err) err = time_get(in, &t);
    if (!err && (!num_get(in, "weight_g", 1, 65000, &wg) || (!item(in, "weight_g") && !num_get(in, "weight_kg", 0.001, 65, &kg))))
        err = "Gewicht ungueltig (1 bis 65000 g)";
    if (!err && wg < 0) {
        if (kg < 0) err = "Gewicht fehlt (weight_g)";
        else wg = kg * 1000;
    }
    cJSON_Delete(in);
    if (err) return bad(req, err);
    const uint16_t g = (uint16_t)lround(wg);
    if (!health_weight_manual(pet, t, g)) return bad(req, "Nicht gespeichert (Tag zu alt oder Speicher voll)");
    // the profile (daily goal) follows unless a newer day already has a weight
    uint16_t day;
    if (health_last_weight(pet, &day) && day == health_day_of(t)) {
        pet_t p;
        pets_get(pet, &p);
        if (p.weight_g != g && !pets_set_profile(pet, p.species, g, p.factor_pct, p.goal_kcal))
            ESP_LOGW(TAG, "profile weight of animal %d not taken", pet);
    }
    return send_litter(req, pet);
}

// ---------------------------------------------------------------- registration
static esp_err_t marked(httpd_req_t *req)   // like web.c: every request goes through the memory watch
{
    esp_err_t (*h)(httpd_req_t *) = (esp_err_t (*)(httpd_req_t *))req->user_ctx;
    if (req->method != HTTP_GET && !web_auth_ok(req)) return web_send_401(req);   // since 1.12.0
    memwatch_begin(MW_WEB, req->uri);
    const esp_err_t r = h(req);
    memwatch_end(MW_WEB);
    return r;
}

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
        {"/api/litter", HTTP_GET, h_litter_get},
        {"/api/litter", HTTP_POST, h_litter_add},
        {"/api/weight", HTTP_POST, h_weight},
        {"/api/meds/given", HTTP_POST, h_med_given},
    };
    _Static_assert(sizeof uris / sizeof uris[0] <= 10, "web.c reserves 10 handlers for the health module");
    for (size_t i = 0; i < sizeof uris / sizeof uris[0]; i++) {
        const httpd_uri_t u = {.uri = uris[i].uri, .method = uris[i].method, .handler = marked,
                               .user_ctx = (void *)uris[i].handler};
        if (httpd_register_uri_handler(srv, &u) != ESP_OK) ESP_LOGW(TAG, "cannot register %s", uris[i].uri);
    }
}
