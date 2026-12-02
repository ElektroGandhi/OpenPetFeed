// Helpers of the web server for the modules that register their own handlers (since 1.7.0: web_health.c,
// web_diary.c). httpd runs one request at a time.
#pragma once
#include <stdbool.h>
#include "cJSON.h"
#include "esp_http_server.h"

esp_err_t web_send_json(httpd_req_t *req, cJSON *j);   // frees j
cJSON *web_read_json(httpd_req_t *req, size_t max);    // body up to max bytes (<= 2048), NULL = too long or not JSON
bool web_read_body(httpd_req_t *req, char *buf, size_t n);   // whole body, NUL-terminated; false = longer than n-1
int web_query_int(httpd_req_t *req, const char *key, int def);
int web_query_pet(httpd_req_t *req);                   // ?pet=N, else the first animal
