/**
 * UART0 line console. Kept deliberately small: it is a development aid, not a
 * user interface. `shot` streams the current LVGL frame as base64 RGB565 so the
 * layout can be reviewed without a camera.
 */

#include "console.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app_state.h"
#include "config.h"
#include "display.h"
#include "driver/uart.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "imu.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "ui.h"
#include "ui_shade.h"
#include "util.h"
#include "wifi_manager.h"
#include "provision.h"
#include "esp_wifi.h"
#include "config.h"
#include "app_state.h"

static const char *TAG = "console";
static void (*s_portal_cb)(void);

static const char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static void uart_write_str(const char *s)
{
    uart_write_bytes(UART_NUM_0, s, strlen(s));
}

static void uart_write_b64(const uint8_t *data, size_t len)
{
    char out[512];
    size_t o = 0;
    for (size_t i = 0; i < len; i += 3) {
        const uint32_t v = ((uint32_t)data[i] << 16) | (i + 1 < len ? (uint32_t)data[i + 1] << 8 : 0) |
                           (i + 2 < len ? data[i + 2] : 0);
        out[o++] = kB64[(v >> 18) & 0x3F];
        out[o++] = kB64[(v >> 12) & 0x3F];
        out[o++] = kB64[(v >> 6) & 0x3F];
        out[o++] = kB64[v & 0x3F];
        if (o >= sizeof(out) - 8) {
            uart_write_bytes(UART_NUM_0, out, o);
            o = 0;
        }
    }
    if (o) uart_write_bytes(UART_NUM_0, out, o);
}

static void cmd_shot(void)
{
    uint16_t *frame = heap_caps_malloc(240 * 240 * 2, MALLOC_CAP_SPIRAM);
    if (!frame) {
        uart_write_str("ERR: no memory\r\n");
        return;
    }
    esp_log_level_set("*", ESP_LOG_NONE);
    lv_lock();
    int w = 0, h = 0;
    const uint16_t *got = display_capture(frame, &w, &h);
    lv_unlock();
    if (!got) {
        esp_log_level_set("*", ESP_LOG_INFO);
        free(frame);
        uart_write_str("ERR: capture failed\r\n");
        return;
    }
    const size_t bytes = (size_t)w * h * 2;
    char header[64];
    snprintf(header, sizeof(header), "\r\n===SHOT %d %d %u===\r\n", w, h, (unsigned)bytes);
    uart_write_str(header);
    uart_write_b64((const uint8_t *)frame, bytes);
    uart_write_str("\r\n===END===\r\n");
    esp_log_level_set("*", ESP_LOG_INFO);
    free(frame);
    ESP_LOGI(TAG, "screenshot sent (%d bytes)", (int)bytes);
}

static void cmd_bench(void)
{
    /* One swipe frame invalidates the whole screen; time twenty of them. */
    lv_display_t *disp = lv_display_get_default();
    int64_t t0 = 0;
    lv_lock();
    for (int i = 0; i < 20; i++) {
        lv_obj_invalidate(lv_screen_active());
        if (i == 2) t0 = esp_timer_get_time();
        lv_refr_now(disp);
    }
    const int64_t dt = esp_timer_get_time() - t0;
    lv_unlock();
    char buf[64];
    snprintf(buf, sizeof(buf), "render: %.1f ms/frame (18 frames)\r\n", (double)dt / 18.0 / 1000.0);
    uart_write_str(buf);
}

static void cmd_stat(void)
{
    app_state_t st;
    app_state_snapshot(&st);
    char buf[640];
    int8_t txp = 0;
    if (esp_wifi_get_max_tx_power(&txp) != ESP_OK) txp = 0;
    snprintf(buf, sizeof(buf),
             "link: wifi=%d ap=%d ws=%d ip=%s rssi=%d txp=%d reason=%d host=%s:%u tls=%d verify=%d frames=%u ssid=%s passlen=%u\r\n"
             "batt: %d%% %.2fV\r\n"
             "wx: ok=%d %.0fC code=%d aqi=%d\r\n"
             "media: ok=%d playing=%d pos=%d dur=%d %s - %s\r\n"
             "sess: total=%d run=%d pend=%d err=%d\r\n"
             "perf: cpu=%.0f mem=%.0f gpu=%.0f vram=%.0f temp=%d\r\n"
             "heap: int=%u/%u psram=%u tasks=%u\r\n",
             st.wifi_connected, st.portal_active, st.ws_connected, st.ip, st.rssi, txp,
             wifi_manager_disconnect_reason(), st.host, st.port, st.tls,
             config_get()->tls_verify, (unsigned)st.frames, config_get()->wifi_ssid,
             (unsigned)strlen(config_get()->wifi_pass),
             st.batt_percent, (double)st.batt_volts, st.wx_ok, (double)st.temp, st.code, st.aqi,
             st.media_available, st.playing, st.pos_ms, st.dur_ms, st.media_title, st.media_artist,
             st.session_count, st.session_running,
             st.session_pending, st.session_error, (double)st.cpu_usage, (double)st.mem_percent, (double)st.gpu_util,
             (double)st.vram_percent, st.gpu_temp,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
             (unsigned)uxTaskGetNumberOfTasks());
    uart_write_str(buf);
}

static void handle_line(char *line)
{
    while (*line == ' ' || *line == '\r' || *line == '\n') line++;
    char *nl = strpbrk(line, "\r\n");
    if (nl) *nl = '\0';
    if (*line == '\0') return;
    ESP_LOGI(TAG, "$ %s", line);

    if (strcmp(line, "help") == 0) {
        uart_write_str("commands: help shot bench imu orient N|off autorot on|off stat prov pick N pw TEXT page N theme RRGGBB config shade N|close bright N screen on|off setup scan rot N wifi SSID PASS host HOST [PORT] [TOKEN] [TLS] forget apinfo ap on|off reset reboot\r\n");
    } else if (strncmp(line, "page ", 5) == 0) {
        lv_lock();
        ui_select_page(atoi(line + 5));
        lv_unlock();
        uart_write_str("ok\r\n");
    } else if (strncmp(line, "theme ", 6) == 0) {
        unsigned int rgb = 0;
        if (sscanf(line + 6, "%x", &rgb) == 1) {
            lv_lock();
            app_state_lock();
            app_state_mut()->theme_color = rgb & 0xFFFFFF;
            app_state_mark_dirty(ST_DIRTY_THEME);
            app_state_unlock();
            lv_unlock();
            uart_write_str("ok\r\n");
        } else {
            uart_write_str("ERR: theme RRGGBB\r\n");
        }
    } else if (strncmp(line, "wifi ", 5) == 0) {
        char ssid[CFG_SSID_MAX] = {0};
        char pass[CFG_PASS_MAX] = {0};
        if (sscanf(line + 5, "%32s %64s", ssid, pass) >= 1) {
            wifi_manager_join(ssid, pass);
            uart_write_str("joining, watch the log\r\n");
        } else {
            uart_write_str("ERR: wifi SSID PASS\r\n");
        }
    } else if (strncmp(line, "host ", 5) == 0) {
        char host[CFG_HOST_MAX] = {0};
        char token[CFG_TOKEN_MAX] = {0};
        int port = 38765;
        int tls = 1;
        const int n = sscanf(line + 5, "%63s %d %95s %d", host, &port, token, &tls);
        if (n >= 1) {
            app_config_t *cfg = config_mut();
            utf8_copy(cfg->host, sizeof(cfg->host), host);
            if (n >= 2 && port > 0 && port < 65536) cfg->port = (uint16_t)port;
            if (n >= 3) utf8_copy(cfg->token, sizeof(cfg->token), token);
            if (n >= 4) cfg->tls = tls ? 1 : 0;
            config_save();
            uart_write_str("host saved, rebooting\r\n");
            vTaskDelay(pdMS_TO_TICKS(200));
            esp_restart();
        } else {
            uart_write_str("ERR: host HOST [PORT] [TOKEN] [TLS]\r\n");
        }
    } else if (strcmp(line, "prov") == 0) {
        prov_view_t v;
        provision_view(&v);
        char buf[320];
        snprintf(buf, sizeof(buf), "prov: phase=%d rev=%u aps=%d target='%s' secure=%d ip=%s err='%s'\r\n",
                 (int)v.phase, (unsigned)v.revision, v.count, v.target, v.target_secure ? 1 : 0, v.ip, v.error);
        uart_write_str(buf);
        for (int i = 0; i < v.count && i < 8; i++) {
            const wifi_ap_record_t *ap = provision_ap(i);
            if (!ap) break;
            snprintf(buf, sizeof(buf), "  %d. %s rssi=%d auth=%d\r\n", i, (const char *)ap->ssid, ap->rssi,
                     (int)ap->authmode);
            uart_write_str(buf);
        }
    } else if (strcmp(line, "pick") == 0 || strncmp(line, "pick ", 5) == 0) {
        const int index = line[4] ? atoi(line + 5) : 0;
        const bool needs_pass = provision_select(index);
        char buf[64];
        snprintf(buf, sizeof(buf), "picked %d (pass=%d)\r\n", index, needs_pass ? 1 : 0);
        uart_write_str(buf);
    } else if (strncmp(line, "pw ", 3) == 0) {
        provision_submit(line + 3);
        uart_write_str("join submitted\r\n");
    } else if (strncmp(line, "lvl ", 4) == 0) {
        char tag[32] = {0};
        char level[16] = {0};
        if (sscanf(line + 4, "%31s %15s", tag, level) == 2) {
            esp_log_level_t l = ESP_LOG_INFO;
            if (!strcmp(level, "none")) l = ESP_LOG_NONE;
            else if (!strcmp(level, "err")) l = ESP_LOG_ERROR;
            else if (!strcmp(level, "warn")) l = ESP_LOG_WARN;
            else if (!strcmp(level, "debug")) l = ESP_LOG_DEBUG;
            else if (!strcmp(level, "verbose")) l = ESP_LOG_VERBOSE;
            esp_log_level_set(tag, l);
            uart_write_str("ok\r\n");
        } else {
            uart_write_str("ERR: lvl TAG none|err|warn|info|debug|verbose\r\n");
        }
    } else if (strcmp(line, "apinfo") == 0) {
        wifi_manager_debug_info();
    } else if (strcmp(line, "ap on") == 0) {
        /* Diagnosis aid: a known AP that a phone standing at 5 cm should see
         * even if the board's transmitter is barely working. */
        wifi_manager_start_ap();
        uart_write_str("debug AP on\r\n");
    } else if (strcmp(line, "ap off") == 0) {
        wifi_manager_stop_ap();
        uart_write_str("debug AP off\r\n");
    } else if (strcmp(line, "scan") == 0) {
        static wifi_ap_record_t recs[20];
        const uint16_t count = wifi_manager_scan(recs, 20);
        for (uint16_t i = 0; i < count; i++) {
            ESP_LOGI(TAG, "AP %s ch=%u rssi=%d auth=%d b/g/n/ax=%d%d%d%d", (const char *)recs[i].ssid,
                     recs[i].primary, recs[i].rssi, recs[i].authmode, recs[i].phy_11b, recs[i].phy_11g,
                     recs[i].phy_11n, recs[i].phy_11ax);
        }
        ESP_LOGI(TAG, "scan: %u access points", (unsigned)count);
        uart_write_str("scan done\r\n");
    } else if (strcmp(line, "shot") == 0) {
        cmd_shot();
    } else if (strcmp(line, "bench") == 0) {
        cmd_bench();
    } else if (strcmp(line, "stat") == 0) {
        cmd_stat();
    } else if (strcmp(line, "pause") == 0) {
        wifi_manager_set_scanning(true);
        esp_wifi_disconnect();
        uart_write_str("station paused\r\n");
    } else if (strcmp(line, "resume") == 0) {
        wifi_manager_set_scanning(false);
        esp_wifi_connect();
        uart_write_str("station resumed\r\n");
    } else if (strcmp(line, "config") == 0) {
        /* the QR panel of the pull-down shade, for tests without a finger */
        lv_lock();
        ui_shade_show(1);
        lv_unlock();
        uart_write_str("config page\r\n");
    } else if (strncmp(line, "shade", 5) == 0) {
        const char *arg = line + 5;
        while (*arg == ' ') arg++;
        lv_lock();
        /* `shade close` puts it away again, anything else picks a panel */
        if (strcmp(arg, "close") == 0 || strcmp(arg, "off") == 0) ui_shade_close();
        else ui_shade_show(atoi(arg));
        lv_unlock();
        uart_write_str("shade ok\r\n");
    } else if (strncmp(line, "bright ", 7) == 0) {
        int pct = atoi(line + 7);
        if (pct < 5) pct = 5;
        if (pct > 100) pct = 100;
        config_mut()->brightness = (uint8_t)pct;
        display_set_brightness((uint8_t)pct);
        config_save();
        uart_write_str("brightness set\r\n");
    } else if (strcmp(line, "screen off") == 0) {
        lv_lock();
        ui_shade_sleep();
        lv_unlock();
        uart_write_str("screen off (touch to wake)\r\n");
    } else if (strcmp(line, "screen on") == 0) {
        lv_lock();
        ui_shade_wake();
        lv_unlock();
        uart_write_str("screen on\r\n");
    } else if (strcmp(line, "setup") == 0 || strcmp(line, "portal") == 0) {
        if (s_portal_cb) s_portal_cb();
        uart_write_str("setup requested\r\n");
    } else if (strcmp(line, "forget") == 0) {
        wifi_manager_forget();
        uart_write_str("wi-fi forgotten, rebooting\r\n");
        vTaskDelay(pdMS_TO_TICKS(300));
        esp_restart();
    } else if (strncmp(line, "rot ", 4) == 0) {
        const int r = atoi(line + 4);
        if (r >= 0 && r <= 3) {
            /* go through the UI so the touch mapping turns with the panel */
            lv_lock();
            ui_set_rotation((uint8_t)r);
            lv_unlock();
            uart_write_str("ok\r\n");
        } else {
            uart_write_str("ERR: 0..3\r\n");
        }
    } else if (strncmp(line, "autorot", 7) == 0) {
        const char *arg = line + 7;
        while (*arg == ' ') arg++;
        if (strcmp(arg, "on") == 0 || strcmp(arg, "1") == 0) ui_shade_set_auto_rotate(true);
        else if (strcmp(arg, "off") == 0 || strcmp(arg, "0") == 0) ui_shade_set_auto_rotate(false);
        char buf[32];
        snprintf(buf, sizeof(buf), "autorot %s\r\n", imu_auto_rotate() ? "on" : "off");
        uart_write_str(buf);
    } else if (strncmp(line, "orient", 6) == 0) {
        const char *arg = line + 6;
        while (*arg == ' ') arg++;
        lv_lock();
        if (strcmp(arg, "off") == 0) ui_orient_exit();
        else ui_orient_test(atoi(arg));
        lv_unlock();
        uart_write_str("orient\r\n");
    } else if (strncmp(line, "imu", 3) == 0) {
        /* imu [seconds]: stream the gravity vector and the rotation the UI is
         * using, so the axis mapping can be checked by turning the puck */
        const int secs = (line[3] == ' ') ? atoi(line + 4) : 1;
        const int samples = (secs > 0 ? secs : 1) * 4;
        char buf[128];
        for (int i = 0; i < samples; i++) {
            float ax = 0, ay = 0, az = 0;
            imu_accel(&ax, &ay, &az);
            app_state_t st;
            app_state_snapshot(&st);
            snprintf(buf, sizeof(buf), "imu: ax=%.2f ay=%.2f az=%.2f rot=%u base=%u auto=%d\r\n",
                     (double)ax, (double)ay, (double)az, (unsigned)st.rotation,
                     (unsigned)config_get()->rotation, imu_auto_rotate() ? 1 : 0);
            uart_write_str(buf);
            vTaskDelay(pdMS_TO_TICKS(250));
        }
    } else if (strcmp(line, "reset") == 0) {
        config_reset();
        vTaskDelay(pdMS_TO_TICKS(300));
        esp_restart();
    } else if (strcmp(line, "reboot") == 0) {
        esp_restart();
    } else {
        uart_write_str("unknown, type help\r\n");
    }
}

static void console_task(void *arg)
{
    (void)arg;
    char line[96];
    size_t len = 0;
    for (;;) {
        uint8_t ch = 0;
        const int n = uart_read_bytes(UART_NUM_0, &ch, 1, pdMS_TO_TICKS(200));
        if (n <= 0) continue;
        if (ch == '\r' || ch == '\n') {
            line[len] = '\0';
            handle_line(line);
            len = 0;
        } else if (ch == 0x7F || ch == 0x08) {
            if (len) len--;
        } else if (len + 1 < sizeof(line)) {
            line[len++] = (char)ch;
        }
    }
}

void console_start(void (*portal_cb)(void))
{
    s_portal_cb = portal_cb;
    uart_config_t cfg = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    if (uart_driver_install(UART_NUM_0, 2048, 0, 0, NULL, 0) != ESP_OK) {
        ESP_LOGW(TAG, "uart driver install failed");
        return;
    }
    uart_param_config(UART_NUM_0, &cfg);
    xTaskCreate(console_task, "console", 8192, NULL, 2, NULL);
    ESP_LOGI(TAG, "console ready at 115200 baud (help)");
}
