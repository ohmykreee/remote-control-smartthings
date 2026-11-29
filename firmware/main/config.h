/** Persistent device configuration (NVS). */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#define CFG_SSID_MAX 33
#define CFG_PASS_MAX 65
#define CFG_HOST_MAX 64
#define CFG_TOKEN_MAX 96
#define CFG_NAME_MAX 32

typedef struct {
    char wifi_ssid[CFG_SSID_MAX];
    char wifi_pass[CFG_PASS_MAX];
    char host[CFG_HOST_MAX];
    uint16_t port;
    char token[CFG_TOKEN_MAX];
    uint8_t tls;        /* 1 = wss://, 0 = ws:// */
    uint8_t tls_verify; /* 1 = check the certificate against the CA bundle */
    uint8_t auto_rotate;/* 1 = use the IMU */
    uint8_t brightness; /* 5..100 */
    uint8_t rotation;   /* base rotation, 0..3 */
    char device_name[CFG_NAME_MAX];
} app_config_t;

esp_err_t config_init(void);
const app_config_t *config_get(void);
app_config_t *config_mut(void);
esp_err_t config_save(void);
esp_err_t config_set_token(const char *token);
void config_reset(void);
bool config_has_wifi(void);
