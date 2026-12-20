// Helpers of the web server for the modules that register their own handlers (since 1.7.0: web_health.c,
// web_diary.c). httpd runs one request at a time.
#pragma once
#include <stdbool.h>
#include "cJSON.h"
#include "esp_http_server.h"

esp_err_t web_send_json(httpd_req_t *req, cJSON *j);   // frees j
// since 1.12.0 (API v1): access protection for changes. With the token switched on, every request that is not a GET
// needs it - as "Authorization: Bearer <token>" or as cookie "ocf_token" (the web app sets both). Requests over the
// setup network are always allowed. false: the caller answers 401 (web_send_401).
bool web_auth_ok(httpd_req_t *req);
esp_err_t web_send_401(httpd_req_t *req);
// Wrapper for every handler (user_ctx = the real one): non-GET needs the same origin (CSRF) and the token,
// and every request goes through the memory watch.
esp_err_t web_marked(httpd_req_t *req);
void web_token_clear(void);   // forget the token (Wi-Fi setup on the device: the way back if it is lost)
cJSON *web_read_json(httpd_req_t *req, size_t max);    // body up to max bytes (<= 2048), NULL = too long or not JSON
bool web_read_body(httpd_req_t *req, char *buf, size_t n);   // whole body, NUL-terminated; false = longer than n-1
int web_query_int(httpd_req_t *req, const char *key, int def);
int web_query_pet(httpd_req_t *req);                   // ?pet=N, else the first animal
void web_health_register(httpd_handle_t srv);   // web_health.c, web_diary.c: their handlers
void web_diary_register(httpd_handle_t srv);
