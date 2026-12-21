// Board stand-in for the host tests of the health module (tools/test_health.c, tools/test_weight.c): nvs2 in
// memory, the SD card as a temp folder, animals and profile, web helpers and a small httpd that calls the handlers.
// Definitions, not only declarations: include it in exactly one file per test program.
#pragma once
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
static int fails;
#define CHECK(c, msg) do { if (c) printf("OK   %s\n", msg); else { printf("FEHL %s\n", msg); fails++; } } while (0)

// ---- nvs2 in memory (store2.h)
typedef struct { char k[16]; unsigned char v[2048]; size_t n; bool used; } blob_t;
static blob_t g_st[32];
static bool g_st_ready = true;
static int g_st_reads;
static blob_t *st_find(const char *k, bool make)
{
    for (int i = 0; i < 32; i++) if (g_st[i].used && !strcmp(g_st[i].k, k)) return &g_st[i];
    if (make) for (int i = 0; i < 32; i++) if (!g_st[i].used) { snprintf(g_st[i].k, sizeof g_st[i].k, "%s", k); g_st[i].used = true; return &g_st[i]; }
    return NULL;
}
bool store2_get(const char *k, void *buf, size_t *len)
{
    g_st_reads++;
    blob_t *b = g_st_ready ? st_find(k, false) : NULL;
    if (!b || *len < b->n) return false;   // like nvs_get_blob: missing, or buffer too small
    memcpy(buf, b->v, b->n);
    *len = b->n;
    return true;
}
bool store2_set(const char *k, const void *buf, size_t len)
{
    if (!g_st_ready || !len || len > sizeof g_st[0].v || strlen(k) > 15) return false;
    blob_t *b = st_find(k, true);
    if (!b) return false;
    memcpy(b->v, buf, len);
    b->n = len;
    return true;
}
bool store2_erase(const char *k)
{
    if (!g_st_ready) return false;
    blob_t *b = st_find(k, false);
    if (b) b->used = false;
    return true;
}
static long st_size(const char *k) { blob_t *b = st_find(k, false); return b ? (long)b->n : -1; }
bool store2_get_u8(const char *k, uint8_t *v) { size_t n = 1; return store2_get(k, v, &n) && n == 1; }
bool store2_set_u8(const char *k, uint8_t v) { return store2_set(k, &v, 1); }

// ---- SD card (storage.h): a temp folder
static char g_card[200];
static bool g_card_in;
static int g_card_takes, g_card_held;
const char *storage_card_take(int ms) { (void)ms; if (!g_card_in) return NULL; g_card_takes++; g_card_held++; return g_card; }
void storage_card_release(void) { g_card_held--; }
static bool g_synced = true;
bool net_time_synced(void) { return g_synced; }

// ---- the rest of the board for web_health.c: animals, profile, settings, memory watch, web helpers, httpd
static uint8_t g_mask = 0x7;   // animals 1..3 exist, animal 4 does not
bool catinfo_pet_exists(int p) { return p >= 0 && p < 4 && (g_mask >> p & 1); }
static pet_t g_pet[4] = {{.species = PET_CAT, .factor_pct = 100, .weight_g = 4000}};
static int g_profile_sets;
void pets_get(int pet, pet_t *out) { *out = g_pet[pet]; }
static int g_scale_n, g_scale_pet = -1, g_scale_g;   // litter box weight handed to the profile (since 1.9.0)
bool pets_weight_from_scale(int pet, uint16_t g) { g_scale_n++; g_scale_pet = pet; g_scale_g = g; return true; }
static bool g_weight_manual;   // since 1.14.0: profile "weight only by hand" (PET_X_WEIGHT_MANUAL)
void pets_ext_get(int pet, pet_ext_t *out) { (void)pet; memset(out, 0, sizeof *out); out->flags = g_weight_manual ? PET_X_WEIGHT_MANUAL : 0; }
bool pets_set_profile(int pet, uint8_t sp, uint16_t w, uint8_t f, uint16_t goal)
{
    if (pet < 0 || pet > 3) return false;
    g_pet[pet] = (pet_t){.species = sp, .factor_pct = f, .weight_g = w, .goal_kcal = goal};
    g_profile_sets++;
    return true;
}
static bool g_med_on = true;
bool settings_med_on(void) { return g_med_on; }
static int g_mw;
void memwatch_begin(mw_act_t a, const char *d) { (void)a; (void)d; g_mw++; }
void memwatch_end(mw_act_t a) { (void)a; g_mw--; }
static bool g_auth = true;   // since 1.12.0: access token (web_auth_ok) - the test switches it off once
static int g_401;
bool web_auth_ok(httpd_req_t *req) { (void)req; return g_auth; }
esp_err_t web_send_401(httpd_req_t *req) { (void)req; g_401++; return ESP_OK; }
esp_err_t web_marked(httpd_req_t *req)   // like web.c (since 1.13.6 shared): token for non-GET, memory watch
{
    esp_err_t (*h)(httpd_req_t *) = (esp_err_t (*)(httpd_req_t *))req->user_ctx;
    if (req->method != HTTP_GET && !web_auth_ok(req)) return web_send_401(req);
    memwatch_begin(MW_WEB, req->uri);
    const esp_err_t r = h(req);
    memwatch_end(MW_WEB);
    return r;
}
cJSON *web_read_json(httpd_req_t *req, size_t max) { return req->body && strlen(req->body) < max ? cJSON_Parse(req->body) : NULL; }
int web_query_int(httpd_req_t *req, const char *key, int def)
{
    const size_t n = strlen(key);
    for (const char *q = req->query; q && *q;) {
        if (!strncmp(q, key, n) && q[n] == '=') return atoi(q + n + 1);
        q = strchr(q, '&');
        if (q) q++;
    }
    return def;
}
int web_query_pet(httpd_req_t *req)
{
    const int p = web_query_int(req, "pet", -1);
    if (p >= 0 && p < 4) return p;
    for (int i = 0; i < 4; i++) if (catinfo_pet_exists(i)) return i;
    return 0;
}
static httpd_uri_t g_uris[12];
static int g_nuris, g_status, g_chunks;
static bool g_done;
static char g_body[24000];
static size_t g_blen;
esp_err_t httpd_register_uri_handler(httpd_handle_t h, const httpd_uri_t *u)
{
    (void)h;
    if (g_nuris >= 12) return ESP_FAIL;
    g_uris[g_nuris++] = *u;
    return ESP_OK;
}
esp_err_t httpd_resp_send_err(httpd_req_t *r, httpd_err_code_t c, const char *m)
{
    (void)r;
    g_status = (int)c;
    g_blen = (size_t)snprintf(g_body, sizeof g_body, "%s", m);
    g_done = true;
    return ESP_OK;
}
esp_err_t httpd_resp_set_type(httpd_req_t *r, const char *t) { (void)r; (void)t; return ESP_OK; }
esp_err_t httpd_resp_set_hdr(httpd_req_t *r, const char *f, const char *v) { (void)r; (void)f; (void)v; return ESP_OK; }
esp_err_t httpd_resp_send_chunk(httpd_req_t *r, const char *b, ssize_t n)
{
    (void)r;
    if (!b) { g_done = true; return ESP_OK; }
    if (g_done || n < 0 || g_blen + (size_t)n >= sizeof g_body) return ESP_FAIL;
    memcpy(g_body + g_blen, b, (size_t)n);
    g_blen += (size_t)n;
    g_body[g_blen] = 0;
    g_chunks++;
    return ESP_OK;
}
esp_err_t web_send_json(httpd_req_t *r, cJSON *j)   // like web.c: whole answer at once, frees j
{
    (void)r;
    char *t = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    g_blen = (size_t)snprintf(g_body, sizeof g_body, "%s", t ? t : "");
    free(t);
    g_done = true;
    return ESP_OK;
}
static cJSON *g_ans;
static cJSON *call(httpd_method_t m, const char *uri, const char *query, const char *body)   // parsed answer, NULL = error
{
    cJSON_Delete(g_ans);
    g_ans = NULL;
    g_status = 404; g_chunks = 0; g_done = false; g_blen = 0; g_body[0] = 0;
    for (int i = 0; i < g_nuris; i++) {
        if (g_uris[i].method != m || strcmp(g_uris[i].uri, uri)) continue;
        httpd_req_t req = {.uri = uri, .user_ctx = g_uris[i].user_ctx, .query = query, .body = body, .method = (int)m};
        g_status = 200;
        g_uris[i].handler(&req);
        if (g_status == 200 && g_done) g_ans = cJSON_Parse(g_body);
        break;
    }
    return g_ans;
}
static double num(const cJSON *o, const char *k) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsNumber(v) ? v->valuedouble : -999; }
static const char *str(const cJSON *o, const char *k) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(v) ? v->valuestring : "-"; }
static const cJSON *elem(const cJSON *o, const char *k, int i) { return cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(o, k), i); }
static int count(const cJSON *o, const char *k) { return cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(o, k)); }
static bool refused(const char *part)   // HTTP 400 with this text
{
    const bool ok = g_status == 400 && strstr(g_body, part);
    if (!ok) printf("     Antwort %d: %.120s\n", g_status, g_body);
    return ok;
}
static char g_q[600];
static const char *jf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static const char *jf(const char *fmt, ...)   // request body with numbers filled in
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_q, sizeof g_q, fmt, ap);
    va_end(ap);
    return g_q;
}

static int klo_lines(void)
{
    char p[256];
    snprintf(p, sizeof p, "%s/klo.jsonl", g_card);
    FILE *f = fopen(p, "r");
    if (!f) return 0;
    int n = 0, c;
    while ((c = fgetc(f)) != EOF) n += c == '\n';
    fclose(f);
    return n;
}
