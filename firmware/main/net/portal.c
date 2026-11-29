/**
 * Settings HTTP server, on the station address.
 *
 * Opened automatically once the board has joined a network, so the address the
 * setup screen shows is already live. Saving applies the change in place -- the
 * WebSocket client is restarted, brightness and rotation take effect at once --
 * rather than rebooting, because a reboot would drop the page the user is
 * holding.
 */

#include "portal.h"

#include <stdio.h>
#include <string.h>

#include "app_state.h"
#include "cJSON.h"
#include "config.h"
#include "display.h"
#include "dsh_client.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_system.h"
#include "imu.h"
#include "portal_page.h"
#include "touch.h"
#include "util.h"
#include "wifi_manager.h"

static const char *TAG = "portal";
static httpd_handle_t s_server;

static void json_ok(httpd_req_t *req, const char *extra)
{
    char body[96];
    snprintf(body, sizeof(body), "{\"ok\":true%s}", extra ? extra : "");
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_sendstr(req, body);
}

static void json_error(httpd_req_t *req, const char *message)
{
    char body[160];
    snprintf(body, sizeof(body), "{\"ok\":false,\"error\":\"%s\"}", message ? message : "");
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, body);
}

static esp_err_t root_get(httpd_req_t *req)
{
    portal_send_index(req);
    return ESP_OK;
}

static void apply_live(void)
{
    const app_config_t *cfg = config_get();
    display_set_brightness(cfg->brightness);
    display_set_rotation(cfg->rotation);
    touch_set_rotation(cfg->rotation);
    /* the page's auto-rotate switch has to reach the IMU task too, otherwise
     * it only takes effect after a reboot */
    imu_set_auto_rotate(cfg->auto_rotate != 0);
    app_state_lock();
    app_state_mut()->brightness = cfg->brightness;
    app_state_mut()->auto_rotate = cfg->auto_rotate;
    app_state_mut()->rotation = cfg->rotation;
    app_state_unlock();

    dsh_client_stop();
    if (cfg->host[0]) dsh_client_start();
}

static esp_err_t save_post(httpd_req_t *req)
{
    char body[1024];
    if (req->content_len >= (int)sizeof(body)) {
        json_error(req, "内容过长");
        return ESP_OK;
    }
    int received = 0;
    while (received < req->content_len) {
        const int r = httpd_req_recv(req, body + received, req->content_len - received);
        if (r <= 0) {
            json_error(req, "读取失败");
            return ESP_OK;
        }
        received += r;
    }
    body[received] = '\0';

    cJSON *root = cJSON_Parse(body);
    if (!root) {
        json_error(req, "JSON 无效");
        return ESP_OK;
    }

    app_config_t *cfg = config_mut();
    char host[CFG_HOST_MAX] = {0};
    char token[CFG_TOKEN_MAX] = {0};
    char ssid[CFG_SSID_MAX] = {0};
    char pass[CFG_PASS_MAX] = {0};
    cJSON *v = cJSON_GetObjectItemCaseSensitive(root, "host");
    if (v && cJSON_IsString(v) && v->valuestring) utf8_copy(host, sizeof(host), v->valuestring);
    v = cJSON_GetObjectItemCaseSensitive(root, "token");
    if (v && cJSON_IsString(v) && v->valuestring) utf8_copy(token, sizeof(token), v->valuestring);
    v = cJSON_GetObjectItemCaseSensitive(root, "ssid");
    if (v && cJSON_IsString(v) && v->valuestring) utf8_copy(ssid, sizeof(ssid), v->valuestring);
    v = cJSON_GetObjectItemCaseSensitive(root, "pass");
    if (v && cJSON_IsString(v) && v->valuestring) utf8_copy(pass, sizeof(pass), v->valuestring);
    const cJSON *port = cJSON_GetObjectItemCaseSensitive(root, "port");
    const cJSON *tls = cJSON_GetObjectItemCaseSensitive(root, "tls");
    const cJSON *tlsv = cJSON_GetObjectItemCaseSensitive(root, "tlsverify");
    const cJSON *bright = cJSON_GetObjectItemCaseSensitive(root, "bright");
    const cJSON *rot = cJSON_GetObjectItemCaseSensitive(root, "autorot");
    cJSON_Delete(root);

    if (strlen(host) < 3) {
        json_error(req, "请填写主机地址");
        return ESP_OK;
    }

    utf8_copy(cfg->host, sizeof(cfg->host), host);
    utf8_copy(cfg->token, sizeof(cfg->token), token);
    if (port && cJSON_IsNumber(port) && port->valueint > 0 && port->valueint < 65536) {
        cfg->port = (uint16_t)port->valueint;
    }
    if (tls && cJSON_IsNumber(tls)) cfg->tls = tls->valueint ? 1 : 0;
    if (tlsv && cJSON_IsNumber(tlsv)) cfg->tls_verify = tlsv->valueint ? 1 : 0;
    if (bright && cJSON_IsNumber(bright)) {
        int b = bright->valueint;
        if (b < 5) b = 5;
        if (b > 100) b = 100;
        cfg->brightness = (uint8_t)b;
    }
    if (rot && cJSON_IsBool(rot)) cfg->auto_rotate = cJSON_IsTrue(rot) ? 1 : 0;

    const esp_err_t err = config_save();
    if (err != ESP_OK) {
        char msg[64];
        snprintf(msg, sizeof(msg), "写入失败 %s", esp_err_to_name(err));
        json_error(req, msg);
        return ESP_OK;
    }
    app_state_lock();
    utf8_copy(app_state_mut()->host, sizeof(app_state_mut()->host), cfg->host);
    app_state_mut()->port = cfg->port;
    app_state_mut()->tls = cfg->tls;
    app_state_unlock();
    ESP_LOGI(TAG, "saved host='%s:%u' tls=%u verify=%u", cfg->host, cfg->port, cfg->tls, cfg->tls_verify);

    /* A different network is joined after the reply, because the address this
     * page is served on may disappear with the old one. */
    const bool switching = ssid[0] && strcmp(ssid, cfg->wifi_ssid) != 0;
    json_ok(req, switching ? ",\"restart\":true" : NULL);
    apply_live();
    if (switching) {
        ESP_LOGW(TAG, "switching to '%s'", ssid);
        wifi_manager_join(ssid, pass);
    }
    return ESP_OK;
}

static esp_err_t scan_get(httpd_req_t *req)
{
    portal_send_scan(req);
    return ESP_OK;
}

static esp_err_t reset_post(httpd_req_t *req)
{
    /* the network stays: the panel owns it, and this page cannot type it */
    const app_config_t *old = config_get();
    char ssid[CFG_SSID_MAX];
    char pass[CFG_PASS_MAX];
    utf8_copy(ssid, sizeof(ssid), old->wifi_ssid);
    utf8_copy(pass, sizeof(pass), old->wifi_pass);

    config_reset();
    app_config_t *cfg = config_mut();
    utf8_copy(cfg->wifi_ssid, sizeof(cfg->wifi_ssid), ssid);
    utf8_copy(cfg->wifi_pass, sizeof(cfg->wifi_pass), pass);
    config_save();

    json_ok(req, NULL);
    dsh_client_stop();
    return ESP_OK;
}

static esp_err_t forget_post(httpd_req_t *req)
{
    json_ok(req, NULL);
    ESP_LOGW(TAG, "forgetting the network, restarting into setup");
    wifi_manager_forget();
    portal_stop();
    vTaskDelay(pdMS_TO_TICKS(600));
    esp_restart();
    return ESP_OK;
}

static esp_err_t catch_all(httpd_req_t *req)
{
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "/");
    httpd_resp_send(req, NULL, 0);
    return ESP_OK;
}

esp_err_t portal_start(void)
{
    if (s_server) return ESP_OK;

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = PORTAL_PORT;
    config.ctrl_port = 32768;
    config.max_uri_handlers = 8;
    config.stack_size = 8192;
    config.lru_purge_enable = true;
    config.uri_match_fn = httpd_uri_match_wildcard;
    if (httpd_start(&s_server, &config) != ESP_OK) {
        ESP_LOGE(TAG, "httpd start failed");
        s_server = NULL;
        return ESP_FAIL;
    }

    static const httpd_uri_t uris[] = {
        {.uri = "/", .method = HTTP_GET, .handler = root_get},
        {.uri = "/index.html", .method = HTTP_GET, .handler = root_get},
        {.uri = "/save", .method = HTTP_POST, .handler = save_post},
        {.uri = "/scan", .method = HTTP_GET, .handler = scan_get},
        {.uri = "/reset", .method = HTTP_POST, .handler = reset_post},
        {.uri = "/forget", .method = HTTP_POST, .handler = forget_post},
        {.uri = "/*", .method = HTTP_GET, .handler = catch_all},
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        httpd_register_uri_handler(s_server, &uris[i]);
    }

    ESP_LOGI(TAG, "settings page at http://%s/", wifi_manager_ip());
    return ESP_OK;
}

void portal_stop(void)
{
    if (s_server) {
        httpd_stop(s_server);
        s_server = NULL;
    }
}

bool portal_running(void)
{
    return s_server != NULL;
}
