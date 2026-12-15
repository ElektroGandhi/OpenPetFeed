// HTTP API of the diary (docs/KONZEPT_TIER_GESUNDHEIT.md, "API-Vertrag"); the data lives on the SD card (diary.c).
//   GET  /api/diary?pet=N&before=ID&limit=K  {ready, entries: [{id, t, pet, kind, cat, text, dose, photo}], more}
//                                            newest first; pet omitted = all animals; limit 1..30 (default 20)
//   POST /api/diary          {pet, kind: "obs"|"med", t?, cat, text?, dose?} -> the entry (t omitted = now)
//   POST /api/diary/delete   {id} -> {ok}  (the photo goes too; 404 if there is no such entry)
//   GET  /api/diary/photo?id=ID   JPEG (404 without)
//   POST /api/diary/photo?id=ID   raw JPEG (starts with FF D8, at most 300 KB) -> {ok}
// Without a card GET /api/diary answers {ready: false, more: false, entries: []}, everything else HTTP 409
// "Keine SD-Karte". The list is sent in pieces (chunked) while it is read, so no response is built in RAM.
#include "diary.h"
#include "web_util.h"

#include <string.h>
#include <time.h>
#include "catinfo.h"
#include "memwatch.h"
#include "pets.h"

#define LIMIT_DEFAULT 20
#define LIMIT_MAX 30
#define BATCH 3   // entries read from the card per call

static char s_io[1024];                 // photo transfer, JSON of one entry; httpd runs one request at a time
static diary_entry_t s_page[BATCH];

static esp_err_t no_card(httpd_req_t *req)
{
    httpd_resp_set_status(req, "409 Conflict");
    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    return httpd_resp_sendstr(req, "Keine SD-Karte");
}

static esp_err_t failed(httpd_req_t *req)   // answer for the last failed diary call
{
    switch (diary_error()) {
    case DIARY_E_CARD: return no_card(req);
    case DIARY_E_NOENT: return httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "Eintrag nicht gefunden");
    case DIARY_E_ARG: return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Angaben ungueltig");
    default: return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "SD-Karte: Fehler beim Lesen/Schreiben");
    }
}

static esp_err_t send_ok(httpd_req_t *req)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ok", true);
    return web_send_json(req, j);
}

// One entry as a chunk of the list (with a comma before all but the first)
static esp_err_t send_entry(httpd_req_t *req, const diary_entry_t *e, bool first)
{
    s_io[0] = ',';
    size_t n = diary_entry_json(e, s_io + 1, sizeof s_io - 1);
    if (!n) return ESP_OK;   // can not happen: an entry is at most ~650 bytes
    return first ? httpd_resp_send_chunk(req, s_io + 1, n) : httpd_resp_send_chunk(req, s_io, n + 1);
}

static esp_err_t h_list(httpd_req_t *req)
{
    const int pet = web_query_int(req, "pet", -1);
    const int before = web_query_int(req, "before", 0);
    int limit = web_query_int(req, "limit", LIMIT_DEFAULT);
    if (pet < -1 || pet >= PETS_MAX || before < 0) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Angaben ungueltig");
    if (limit < 1) limit = 1;
    if (limit > LIMIT_MAX) limit = LIMIT_MAX;
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    int ask = limit < BATCH ? limit : BATCH;
    int n = diary_list(pet, (uint32_t)before, s_page, ask);
    if (n < 0) return httpd_resp_sendstr(req, "{\"ready\":false,\"more\":false,\"entries\":[]}");
    if (httpd_resp_send_chunk(req, "{\"ready\":true,\"entries\":[", HTTPD_RESP_USE_STRLEN) != ESP_OK) return ESP_FAIL;
    int sent = 0;
    bool more = false;
    for (;;) {
        for (int i = 0; i < n; i++, sent++)
            if (send_entry(req, &s_page[i], sent == 0) != ESP_OK) return ESP_FAIL;
        if (n < ask) break;   // the start of the diary
        const uint32_t last = s_page[n - 1].id;
        if (sent >= limit) {  // one more behind this page? (does not move the scan position for the next page)
            more = diary_list_peek(pet, last, s_page, 1) > 0;
            break;
        }
        ask = limit - sent < BATCH ? limit - sent : BATCH;
        n = diary_list(pet, last, s_page, ask);
        if (n < 0) break;     // card gone in between: what was sent stays valid
    }
    if (httpd_resp_send_chunk(req, more ? "],\"more\":true}" : "],\"more\":false}", HTTPD_RESP_USE_STRLEN) != ESP_OK)
        return ESP_FAIL;
    return httpd_resp_send_chunk(req, NULL, 0);
}

// String field of the request: absent = "" if optional; must fit into a field of n bytes (UTF-8 as it is)
static bool str_field(const cJSON *in, const char *key, char *dst, size_t n, bool required)
{
    const cJSON *j = cJSON_GetObjectItemCaseSensitive(in, key);
    if (!j) {
        dst[0] = 0;
        return !required;
    }
    if (!cJSON_IsString(j) || strlen(j->valuestring) >= n) return false;
    strcpy(dst, j->valuestring);
    return true;
}

static esp_err_t h_add(httpd_req_t *req)
{
    if (!diary_ready()) return no_card(req);
    cJSON *in = web_read_json(req, 2048);
    diary_entry_t *e = &s_page[0];
    memset(e, 0, sizeof *e);
    const cJSON *pet = cJSON_GetObjectItemCaseSensitive(in, "pet"), *kind = cJSON_GetObjectItemCaseSensitive(in, "kind"),
                *t = cJSON_GetObjectItemCaseSensitive(in, "t");
    bool ok = cJSON_IsObject(in) && cJSON_IsNumber(pet) && pet->valuedouble == pet->valueint && pet->valueint >= 0 &&
              pet->valueint < PETS_MAX && catinfo_pet_exists(pet->valueint) && cJSON_IsString(kind) &&
              (!strcmp(kind->valuestring, "obs") || !strcmp(kind->valuestring, "med")) &&
              (!t || cJSON_IsNull(t) || (cJSON_IsNumber(t) && t->valuedouble >= 0 && t->valuedouble < 4294967296.0)) &&
              str_field(in, "cat", e->cat, sizeof e->cat, true) && str_field(in, "text", e->text, sizeof e->text, false) &&
              str_field(in, "dose", e->dose, sizeof e->dose, false);
    if (ok) {
        e->pet = (int8_t)pet->valueint;
        e->kind = strcmp(kind->valuestring, "med") ? DIARY_OBS : DIARY_MED;
        e->t = cJSON_IsNumber(t) ? (uint32_t)t->valuedouble : 0;
        if (!e->t) e->t = (uint32_t)time(NULL);
    }
    cJSON_Delete(in);
    if (!ok) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Eintrag ungueltig");
    if (!diary_add(e)) return failed(req);
    size_t n = diary_entry_json(e, s_io, sizeof s_io);
    if (!n) return httpd_resp_send_500(req);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, s_io, (ssize_t)n);
}

static esp_err_t h_delete(httpd_req_t *req)
{
    if (!diary_ready()) return no_card(req);
    cJSON *in = web_read_json(req, 256);
    const cJSON *id = cJSON_GetObjectItemCaseSensitive(in, "id");
    const bool ok = cJSON_IsNumber(id) && id->valuedouble >= 1 && id->valuedouble <= 0x7FFFFFFF;
    const uint32_t v = ok ? (uint32_t)id->valuedouble : 0;
    cJSON_Delete(in);
    if (!ok) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "id fehlt");
    if (!diary_delete(v)) return failed(req);
    return send_ok(req);
}

static esp_err_t h_photo_get(httpd_req_t *req)
{
    const int id = web_query_int(req, "id", 0);
    uint32_t size;
    if (id <= 0) return httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "kein Foto");
    if (!diary_photo_open((uint32_t)id, &size))
        return diary_error() == DIARY_E_CARD ? no_card(req) : httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "kein Foto");
    httpd_resp_set_type(req, "image/jpeg");
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    esp_err_t r = ESP_OK;
    for (;;) {
        int n = diary_photo_read(s_io, sizeof s_io);
        if (n == 0) break;
        // a card error in the middle: drop the connection, so the browser does not keep half a picture
        if (n < 0 || httpd_resp_send_chunk(req, s_io, n) != ESP_OK) { r = ESP_FAIL; break; }
    }
    diary_photo_close();
    return r == ESP_OK ? httpd_resp_send_chunk(req, NULL, 0) : r;
}

static esp_err_t h_photo_set(httpd_req_t *req)
{
    if (!diary_ready()) return no_card(req);
    const int id = web_query_int(req, "id", 0);
    if (id <= 0) return httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "Eintrag nicht gefunden");
    if (req->content_len < 2 || req->content_len > DIARY_PHOTO_MAX)
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Foto zu gross oder falsches Format");
    if (!diary_photo_begin((uint32_t)id, (uint32_t)req->content_len)) return failed(req);
    size_t left = req->content_len;
    int timeouts = 0;
    while (left > 0) {
        int r = httpd_req_recv(req, s_io, left < sizeof s_io ? left : sizeof s_io);
        if (r == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 3) continue;   // the phone stalls: give up after three timeouts
        if (r <= 0) {
            diary_photo_abort();
            return httpd_resp_send_err(req, HTTPD_408_REQ_TIMEOUT, "Foto unvollstaendig");
        }
        if (!diary_photo_write(s_io, (size_t)r)) {
            diary_photo_abort();
            if (diary_error() == DIARY_E_ARG) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "kein JPEG");
            return failed(req);
        }
        timeouts = 0;
        left -= (size_t)r;
    }
    if (!diary_photo_end()) return failed(req);
    return send_ok(req);
}

// every request is marked for the memory watch (as in web.c)
static esp_err_t marked(httpd_req_t *req)
{
    esp_err_t (*h)(httpd_req_t *) = (esp_err_t (*)(httpd_req_t *))req->user_ctx;
    if (req->method != HTTP_GET && !web_auth_ok(req)) return web_send_401(req);   // since 1.12.0
    memwatch_begin(MW_WEB, req->uri);
    esp_err_t r = h(req);
    memwatch_end(MW_WEB);
    return r;
}

void web_diary_register(httpd_handle_t srv)
{
    static const httpd_uri_t uris[] = {
        {.uri = "/api/diary", .method = HTTP_GET, .handler = h_list},
        {.uri = "/api/diary", .method = HTTP_POST, .handler = h_add},
        {.uri = "/api/diary/delete", .method = HTTP_POST, .handler = h_delete},
        {.uri = "/api/diary/photo", .method = HTTP_GET, .handler = h_photo_get},
        {.uri = "/api/diary/photo", .method = HTTP_POST, .handler = h_photo_set},
    };
    _Static_assert(sizeof uris / sizeof uris[0] <= 8, "at most 8 handlers (web.c max_uri_handlers)");
    for (size_t i = 0; i < sizeof uris / sizeof uris[0]; i++) {
        httpd_uri_t u = uris[i];
        u.user_ctx = (void *)u.handler;
        u.handler = marked;
        httpd_register_uri_handler(srv, &u);
    }
}
