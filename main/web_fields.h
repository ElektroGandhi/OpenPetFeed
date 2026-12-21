// Request fields and chunked JSON answers for the handlers of the health module (web_health.c, web_weight.c).
// Split off web_health.c in 1.14.0. httpd runs one request at a time.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "cJSON.h"
#include "esp_http_server.h"

esp_err_t wf_bad(httpd_req_t *req, const char *msg);   // HTTP 400 with a short German text

// Answer in chunks from a small buffer (180 litter days as a cJSON tree would need tens of KB of heap)
typedef struct {
    httpd_req_t *req;
    size_t n;
    bool err;
    char buf[480];
} jw_t;
void jw_begin(jw_t *w, httpd_req_t *req);
void jw_flush(jw_t *w);
void jw_put(jw_t *w, const char *s, size_t n);
void jw_raw(jw_t *w, const char *s);
void jw_fmt(jw_t *w, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void jw_str(jw_t *w, const char *s);   // JSON string
esp_err_t jw_end(jw_t *w);

const cJSON *wf_item(const cJSON *o, const char *k);   // NULL also for JSON null
// Animal: "pet" in the body, else ?pet=N, else (need false) the first animal. -1 = missing or no such animal.
int wf_pet(httpd_req_t *req, const cJSON *in, bool need);
// Text: missing = "" (need: invalid); must fit `field` with its NUL, no control characters
bool wf_text(const cJSON *o, const char *k, char *out, size_t field, bool need);
// Number: missing leaves *out; present must lie within lo..hi
bool wf_num(const cJSON *o, const char *k, double lo, double hi, double *out);
int wf_hhmm(const char *s);   // "HH:MM" or "H:MM" -> minute of the day, -1 = invalid
// Time of a value: "t" (unix seconds) or now; NULL = ok, else the error text
const char *wf_time(const cJSON *in, uint32_t *t);

// Handlers of web_weight.c, registered by web_health_register (one table, web.c reserves 10 places)
esp_err_t web_litter_get(httpd_req_t *req);
esp_err_t web_litter_add(httpd_req_t *req);
esp_err_t web_weight_set(httpd_req_t *req);
esp_err_t web_weight_mark(httpd_req_t *req);
esp_err_t web_weight_check(httpd_req_t *req);
