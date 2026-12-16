/* Management page and its small JSON API.
 *
 *   GET  /             the page
 *   GET  /api/state    devices, rules, addresses
 *   POST /api/toggle   body: entity id
 *   POST /api/forget   body: entity id
 *   POST /api/rules    body: JSON array replacing all rules
 */
#include <stdlib.h>
#include <string.h>

#include "esp_http_server.h"
#include "esp_log.h"

#include "app.h"

#define MAX_BODY 4096

extern const char index_html_start[] asm("_binary_index_html_start");
extern const char index_html_end[] asm("_binary_index_html_end");

static esp_err_t index_get(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, index_html_start, index_html_end - index_html_start - 1);   /* embedded text carries a trailing NUL */
}

static esp_err_t state_get(httpd_req_t *req)
{
    char *json = hub_state_json();
    if (!json) {
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "out of memory");
    }
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t err = httpd_resp_sendstr(req, json);
    free(json);
    return err;
}

/* Read the whole request body as a string. Caller frees. */
static char *read_body(httpd_req_t *req)
{
    if (req->content_len == 0 || req->content_len > MAX_BODY) {
        return NULL;
    }
    char *body = malloc(req->content_len + 1);
    size_t got = 0;
    while (body && got < req->content_len) {
        int n = httpd_req_recv(req, body + got, req->content_len - got);
        if (n <= 0) {
            free(body);
            return NULL;
        }
        got += n;
    }
    if (body) {
        body[got] = '\0';
    }
    return body;
}

static esp_err_t action_post(httpd_req_t *req)
{
    char *body = read_body(req);
    if (!body) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "missing or oversized body");
    }
    bool ok;
    const char *what = req->user_ctx;
    if (strcmp(what, "toggle") == 0) {
        ok = hub_toggle(body);
    } else if (strcmp(what, "forget") == 0) {
        ok = hub_forget(body);
    } else {
        ok = hub_set_rules(body);
    }
    free(body);
    if (!ok) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "not accepted");
    }
    return httpd_resp_sendstr(req, "ok");
}

void web_start(void)
{
    httpd_handle_t server = NULL;
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.stack_size = 8192;
    if (httpd_start(&server, &cfg) != ESP_OK) {
        ESP_LOGE("web", "web server did not start");
        return;
    }
    const httpd_uri_t routes[] = {
        { .uri = "/", .method = HTTP_GET, .handler = index_get },
        { .uri = "/api/state", .method = HTTP_GET, .handler = state_get },
        { .uri = "/api/toggle", .method = HTTP_POST, .handler = action_post, .user_ctx = "toggle" },
        { .uri = "/api/forget", .method = HTTP_POST, .handler = action_post, .user_ctx = "forget" },
        { .uri = "/api/rules", .method = HTTP_POST, .handler = action_post, .user_ctx = "rules" },
    };
    for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); i++) {
        httpd_register_uri_handler(server, &routes[i]);
    }
}
