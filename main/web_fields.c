// Request fields and chunked JSON answers for the health handlers (web_fields.h). Split off web_health.c in 1.14.0.
#include "web_fields.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "catinfo.h"
#include "net.h"
#include "pets.h"
#include "web_util.h"

esp_err_t wf_bad(httpd_req_t *req, const char *msg) { return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, msg); }

// ---------------------------------------------------------------- answer in chunks
void jw_begin(jw_t *w, httpd_req_t *req)
{
    w->req = req;
    w->n = 0;
    w->err = false;
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
}

void jw_flush(jw_t *w)
{
    if (w->n && !w->err) w->err = httpd_resp_send_chunk(w->req, w->buf, (ssize_t)w->n) != ESP_OK;
    w->n = 0;
}

void jw_put(jw_t *w, const char *s, size_t n)
{
    while (n--) {
        if (w->n == sizeof w->buf) jw_flush(w);
        w->buf[w->n++] = *s++;
    }
}

void jw_raw(jw_t *w, const char *s) { jw_put(w, s, strlen(s)); }

void jw_fmt(jw_t *w, const char *fmt, ...)
{
    char t[128];
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(t, sizeof t, fmt, ap);
    va_end(ap);
    if (n > 0) jw_put(w, t, (size_t)n < sizeof t ? (size_t)n : sizeof t - 1);
}

void jw_str(jw_t *w, const char *s)   // JSON string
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

esp_err_t jw_end(jw_t *w)
{
    jw_flush(w);
    if (!w->err) w->err = httpd_resp_send_chunk(w->req, NULL, 0) != ESP_OK;
    return w->err ? ESP_FAIL : ESP_OK;
}

// ---------------------------------------------------------------- request fields
const cJSON *wf_item(const cJSON *o, const char *k)   // NULL also for JSON null
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
    return cJSON_IsNull(v) ? NULL : v;
}

// Animal: "pet" in the body, else ?pet=N, else (need false) the first animal. -1 = missing or no such animal.
int wf_pet(httpd_req_t *req, const cJSON *in, bool need)
{
    const cJSON *p = wf_item(in, "pet");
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
bool wf_text(const cJSON *o, const char *k, char *out, size_t field, bool need)
{
    const cJSON *s = wf_item(o, k);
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
bool wf_num(const cJSON *o, const char *k, double lo, double hi, double *out)
{
    const cJSON *v = wf_item(o, k);
    if (!v) return true;
    if (!cJSON_IsNumber(v) || !(v->valuedouble >= lo && v->valuedouble <= hi)) return false;
    *out = v->valuedouble;
    return true;
}

int wf_hhmm(const char *s)   // "HH:MM" or "H:MM" -> minute of the day, -1 = invalid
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
const char *wf_time(const cJSON *in, uint32_t *t)
{
    const cJSON *v = wf_item(in, "t");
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

