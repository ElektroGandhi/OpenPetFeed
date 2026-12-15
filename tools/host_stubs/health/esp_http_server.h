// esp_http_server for the host test of main/web_health.c (tools/test_health.c): a request is a function call,
// the answer (status, chunks) is collected by the test
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL (-1)
typedef enum { HTTP_DELETE = 0, HTTP_GET = 1, HTTP_POST = 3 } httpd_method_t;
typedef enum { HTTPD_400_BAD_REQUEST = 400, HTTPD_404_NOT_FOUND = 404, HTTPD_500_INTERNAL_SERVER_ERROR = 500 } httpd_err_code_t;
typedef struct httpd_req {
    const char *uri;
    void *user_ctx;
    const char *query;   // test only: "pet=1"
    const char *body;    // test only
    int method;          // since 1.12.0: web_auth_ok checks it (marked())
} httpd_req_t;
typedef void *httpd_handle_t;
typedef struct {
    const char *uri;
    httpd_method_t method;
    esp_err_t (*handler)(httpd_req_t *r);
    void *user_ctx;
} httpd_uri_t;
esp_err_t httpd_register_uri_handler(httpd_handle_t h, const httpd_uri_t *u);
esp_err_t httpd_resp_send_err(httpd_req_t *r, httpd_err_code_t code, const char *msg);
esp_err_t httpd_resp_set_type(httpd_req_t *r, const char *type);
esp_err_t httpd_resp_set_hdr(httpd_req_t *r, const char *field, const char *value);
esp_err_t httpd_resp_send_chunk(httpd_req_t *r, const char *buf, ssize_t len);
