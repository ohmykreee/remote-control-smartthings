#include "config.h"

#include <string.h>

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "util.h"

static const char *TAG = "config";
static const char *NVS_NS = "rc_cfg";

static app_config_t s_cfg;

static void set_defaults(void)
{
    memset(&s_cfg, 0, sizeof(s_cfg));
    s_cfg.port = 38765;
    s_cfg.tls = 1;
    s_cfg.auto_rotate = 1;
    s_cfg.brightness = 80;
    s_cfg.rotation = 0;
    utf8_copy(s_cfg.device_name, sizeof(s_cfg.device_name), "RC-Companion");
}

static void load_str(nvs_handle_t h, const char *key, char *dst, size_t size)
{
    size_t len = size;
    if (nvs_get_str(h, key, dst, &len) != ESP_OK) {
        dst[0] = '\0';
    }
}

esp_err_t config_init(void)
{
    set_defaults();
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READONLY, &h);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;

    load_str(h, "ssid", s_cfg.wifi_ssid, sizeof(s_cfg.wifi_ssid));
    load_str(h, "pass", s_cfg.wifi_pass, sizeof(s_cfg.wifi_pass));
    load_str(h, "host", s_cfg.host, sizeof(s_cfg.host));
    load_str(h, "token", s_cfg.token, sizeof(s_cfg.token));
    load_str(h, "name", s_cfg.device_name, sizeof(s_cfg.device_name));

    uint16_t port = 0;
    if (nvs_get_u16(h, "port", &port) == ESP_OK && port > 0) s_cfg.port = port;
    uint8_t v = 0;
    if (nvs_get_u8(h, "tls", &v) == ESP_OK) s_cfg.tls = v ? 1 : 0;
    if (nvs_get_u8(h, "tlsv", &v) == ESP_OK) s_cfg.tls_verify = v ? 1 : 0;
    if (nvs_get_u8(h, "autorot", &v) == ESP_OK) s_cfg.auto_rotate = v ? 1 : 0;
    if (nvs_get_u8(h, "bright", &v) == ESP_OK && v >= 5 && v <= 100) s_cfg.brightness = v;
    if (nvs_get_u8(h, "rot", &v) == ESP_OK && v <= 3) s_cfg.rotation = v;
    nvs_close(h);

    ESP_LOGI(TAG, "config: ssid='%s' host='%s:%u' tls=%u token=%s",
             s_cfg.wifi_ssid, s_cfg.host, s_cfg.port, s_cfg.tls,
             s_cfg.token[0] ? "set" : "none");
    return ESP_OK;
}

const app_config_t *config_get(void)
{
    return &s_cfg;
}

app_config_t *config_mut(void)
{
    return &s_cfg;
}

bool config_has_wifi(void)
{
    return s_cfg.wifi_ssid[0] != '\0';
}

esp_err_t config_save(void)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    nvs_set_str(h, "ssid", s_cfg.wifi_ssid);
    nvs_set_str(h, "pass", s_cfg.wifi_pass);
    nvs_set_str(h, "host", s_cfg.host);
    nvs_set_str(h, "token", s_cfg.token);
    nvs_set_str(h, "name", s_cfg.device_name);
    nvs_set_u16(h, "port", s_cfg.port);
    nvs_set_u8(h, "tls", s_cfg.tls);
    nvs_set_u8(h, "tlsv", s_cfg.tls_verify);
    nvs_set_u8(h, "autorot", s_cfg.auto_rotate);
    nvs_set_u8(h, "bright", s_cfg.brightness);
    nvs_set_u8(h, "rot", s_cfg.rotation);
    err = nvs_commit(h);
    nvs_close(h);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "saved ssid='%s' host='%s:%u'", s_cfg.wifi_ssid, s_cfg.host, s_cfg.port);
    }
    return err;
}

esp_err_t config_set_token(const char *token)
{
    if (!token) return ESP_ERR_INVALID_ARG;
    utf8_copy(s_cfg.token, sizeof(s_cfg.token), token);
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    nvs_set_str(h, "token", s_cfg.token);
    err = nvs_commit(h);
    nvs_close(h);
    return err;
}

void config_reset(void)
{
    set_defaults();
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_erase_all(h);
        nvs_commit(h);
        nvs_close(h);
    }
    ESP_LOGW(TAG, "configuration erased");
}
