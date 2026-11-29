#include "wifi_manager.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app_state.h"
#include "config.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "timekeeper.h"
#include "util.h"

static const char *TAG = "wifi";

/** Three failed handshakes and the picker is shown again. */
#define JOIN_ATTEMPTS 3

static esp_netif_t *s_sta_netif;
static esp_netif_t *s_ap_netif;
static bool s_wifi_started;
static bool s_ap_active;
static bool s_auto_connect;
static volatile bool s_scanning;
static SemaphoreHandle_t s_lock;
static esp_timer_handle_t s_retry_timer;
static wifi_link_state_t s_link;
static int s_attempts;
static int s_reason;
static volatile int s_rssi;
static char s_ip[20];
static char s_ssid[CFG_SSID_MAX];
static char s_ap_ssid[33];
static char s_last_error[64];

static void retry_cb(void *arg)
{
    (void)arg;
    if (s_auto_connect) esp_wifi_connect();
}

static void update_link_state(void)
{
    app_state_lock();
    app_state_t *st = app_state_mut();
    st->wifi_connected = (s_link == WIFI_LINK_CONNECTED);
    st->portal_active = s_ap_active;
    utf8_copy(st->ip, sizeof(st->ip), s_ip);
    st->rssi = s_rssi;
    app_state_unlock();
    app_state_mark_dirty(ST_DIRTY_LINK);
}

static void set_link(wifi_link_state_t link)
{
    if (s_link == link) return;
    s_link = link;
    ESP_LOGI(TAG, "link %d", (int)link);
    update_link_state();
}

static esp_err_t apply_mode(void)
{
    wifi_mode_t mode;
    if (s_ap_active) mode = WIFI_MODE_APSTA;
    else mode = WIFI_MODE_STA;
    return esp_wifi_set_mode(mode);
}

/** The radio has to be up before it will scan, even with nothing to join. */
static void ensure_started(void)
{
    if (s_wifi_started) return;
    apply_mode();
    if (esp_wifi_start() == ESP_OK) s_wifi_started = true;
}

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT) {
        switch (id) {
        case WIFI_EVENT_STA_START:
            ESP_LOGI(TAG, "station started");
            if (s_auto_connect) esp_wifi_connect();
            break;
        case WIFI_EVENT_STA_CONNECTED:
            ESP_LOGI(TAG, "associated with '%s'", s_ssid);
            s_attempts = 0;
            break;
        case WIFI_EVENT_STA_DISCONNECTED: {
            const wifi_event_sta_disconnected_t *ev = (const wifi_event_sta_disconnected_t *)data;
            const int reason = ev ? ev->reason : 0;
            s_reason = reason;
            s_ip[0] = '\0';
            s_rssi = 0;
            ESP_LOGW(TAG, "disconnected, reason %d", reason);
            if (s_link == WIFI_LINK_CONNECTED) {
                /* a link that drops while in use is reported, then retried */
                snprintf(s_last_error, sizeof(s_last_error), "Wi-Fi 断开 (%d)", reason);
                set_link(WIFI_LINK_IDLE);
            }
            if (s_scanning) break;
            if (!s_auto_connect) {
                set_link(WIFI_LINK_IDLE);
                break;
            }
            if (++s_attempts > JOIN_ATTEMPTS) {
                snprintf(s_last_error, sizeof(s_last_error), "无法连接 %s（错误 %d）", s_ssid, reason);
                set_link(WIFI_LINK_FAILED);
                break;
            }
            if (s_attempts == 1) set_link(WIFI_LINK_CONNECTING);
            /* Retry from a timer, not from here: this handler runs on the
             * default event task, and sleeping in it stalls every other event
             * of the system (the WebSocket client's included). */
            if (s_retry_timer) esp_timer_start_once(s_retry_timer, 600 * 1000);
            else esp_wifi_connect();
            break;
        }
        case WIFI_EVENT_AP_START:
            ESP_LOGI(TAG, "debug AP '%s' up", s_ap_ssid);
            s_ap_active = true;
            update_link_state();
            break;
        case WIFI_EVENT_AP_STOP:
            ESP_LOGI(TAG, "debug AP down");
            s_ap_active = false;
            update_link_state();
            break;
        default:
            break;
        }
        return;
    }
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *ev = (const ip_event_got_ip_t *)data;
        snprintf(s_ip, sizeof(s_ip), IPSTR, IP2STR(&ev->ip_info.ip));
        s_attempts = 0;
        s_last_error[0] = '\0';
        ESP_LOGI(TAG, "got IP %s", s_ip);
        wifi_ap_record_t ap;
        if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) s_rssi = ap.rssi;
        set_link(WIFI_LINK_CONNECTED);
        timekeeper_sntp_start();
        /* The WebSocket client is started by the supervisor on its next tick;
         * bringing TLS up from this event handler needs more stack than the
         * default event task has. */
    }
}

void wifi_manager_init(void)
{
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    s_sta_netif = esp_netif_create_default_wifi_sta();
    s_ap_netif = esp_netif_create_default_wifi_ap();
    esp_netif_set_hostname(s_sta_netif, "rc-companion");

    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event_handler, NULL, NULL));

    const esp_timer_create_args_t timer_args = {
        .callback = retry_cb,
        .name = "wifi-retry",
    };
    esp_timer_create(&timer_args, &s_retry_timer);

    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    snprintf(s_ap_ssid, sizeof(s_ap_ssid), "RC-Companion-%02X%02X", mac[4], mac[5]);
}

void wifi_manager_join(const char *ssid, const char *pass)
{
    if (!ssid || !ssid[0]) return;
    if (s_scanning) {
        /* the scan task will hand the radio back before the join lands */
        for (int i = 0; i < 40 && s_scanning; i++) vTaskDelay(pdMS_TO_TICKS(50));
    }

    app_config_t *cfg = config_mut();
    utf8_copy(cfg->wifi_ssid, sizeof(cfg->wifi_ssid), ssid);
    utf8_copy(cfg->wifi_pass, sizeof(cfg->wifi_pass), pass ? pass : "");
    config_save();
    utf8_copy(s_ssid, sizeof(s_ssid), cfg->wifi_ssid);

    wifi_config_t sta = {0};
    utf8_copy((char *)sta.sta.ssid, sizeof(sta.sta.ssid), cfg->wifi_ssid);
    utf8_copy((char *)sta.sta.password, sizeof(sta.sta.password), cfg->wifi_pass);
    sta.sta.threshold.authmode = WIFI_AUTH_OPEN;
    sta.sta.pmf_cfg.capable = true;
    sta.sta.pmf_cfg.required = false;
    sta.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    sta.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;

    s_attempts = 0;
    s_reason = 0;
    s_ip[0] = '\0';
    s_last_error[0] = '\0';
    /* Keep the station from dialling on its own while the new credentials are
     * being written: a cold start raises STA_START before the config lands, and
     * a connect with the old (possibly empty) SSID would spend one of the
     * three attempts before the real join even begins. */
    s_auto_connect = false;
    if (s_link == WIFI_LINK_CONNECTED) {
        esp_wifi_disconnect();
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    set_link(WIFI_LINK_CONNECTING);

    ensure_started();
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta));
    /* 19.5 dBm: the ESP32-S3 PHY caps at 20 dBm, the board has a PCB antenna */
    esp_wifi_set_max_tx_power(78);
    s_auto_connect = true;
    esp_wifi_connect();
    ESP_LOGI(TAG, "joining '%s' (%u chars of key)", cfg->wifi_ssid, (unsigned)strlen(cfg->wifi_pass));
}

void wifi_manager_start(void)
{
    if (!config_has_wifi()) {
        snprintf(s_last_error, sizeof(s_last_error), "尚未配置 Wi-Fi");
        set_link(WIFI_LINK_IDLE);
        return;
    }
    wifi_manager_join(config_get()->wifi_ssid, config_get()->wifi_pass);
}

void wifi_manager_forget(void)
{
    s_auto_connect = false;
    s_attempts = 0;
    esp_wifi_disconnect();
    vTaskDelay(pdMS_TO_TICKS(100));
    config_mut()->wifi_ssid[0] = '\0';
    config_mut()->wifi_pass[0] = '\0';
    config_save();
    s_ssid[0] = '\0';
    s_ip[0] = '\0';
    s_rssi = 0;
    set_link(WIFI_LINK_IDLE);
    ESP_LOGW(TAG, "forgot the stored network");
}

void wifi_manager_disconnect(void)
{
    s_auto_connect = false;
    esp_wifi_disconnect();
    s_ip[0] = '\0';
    s_rssi = 0;
    set_link(WIFI_LINK_IDLE);
}

uint16_t wifi_manager_scan(wifi_ap_record_t *out, uint16_t max)
{
    if (!out || max == 0) return 0;
    if (s_lock) xSemaphoreTake(s_lock, portMAX_DELAY);
    s_scanning = true;
    ensure_started();

    wifi_scan_config_t sc = {
        .ssid = NULL,
        .bssid = NULL,
        .channel = 0,
        .show_hidden = false,
    };
    uint16_t count = 0;
    if (esp_wifi_scan_start(&sc, true) == ESP_OK) {
        /* a full band scan can find more than max; ask for the room we have */
        count = max;
        if (esp_wifi_scan_get_ap_records(&count, out) != ESP_OK) count = 0;
    } else {
        ESP_LOGW(TAG, "scan failed");
    }
    esp_wifi_clear_ap_list();

    s_scanning = false;
    if (s_lock) xSemaphoreGive(s_lock);
    if (count == 0) return 0;

    /* strongest first, and one row per SSID (mesh and 2.4/5 GHz pairs) */
    for (int i = 1; i < count; i++) {
        wifi_ap_record_t rec = out[i];
        int j = i - 1;
        while (j >= 0 && out[j].rssi < rec.rssi) {
            out[j + 1] = out[j];
            j--;
        }
        out[j + 1] = rec;
    }
    uint16_t kept = 0;
    for (uint16_t i = 0; i < count; i++) {
        if (out[i].ssid[0] == '\0') continue;
        bool dup = false;
        for (uint16_t k = 0; k < kept; k++) {
            if (strcmp((const char *)out[k].ssid, (const char *)out[i].ssid) == 0) {
                dup = true;
                break;
            }
        }
        if (!dup) out[kept++] = out[i];
    }
    ESP_LOGI(TAG, "scan: %u networks", (unsigned)kept);
    return kept;
}

wifi_link_state_t wifi_manager_link_state(void)
{
    return s_link;
}

bool wifi_manager_sta_connected(void)
{
    return s_link == WIFI_LINK_CONNECTED;
}

const char *wifi_manager_ip(void)
{
    return s_ip;
}

int wifi_manager_rssi(void)
{
    return s_rssi;
}

const char *wifi_manager_ssid(void)
{
    return s_ssid;
}

const char *wifi_manager_last_error(void)
{
    return s_last_error;
}

int wifi_manager_disconnect_reason(void)
{
    return s_reason;
}

bool wifi_manager_ap_active(void)
{
    return s_ap_active;
}

const char *wifi_manager_ap_ssid(void)
{
    return s_ap_ssid;
}

void wifi_manager_set_scanning(bool scanning)
{
    s_scanning = scanning;
}

esp_err_t wifi_manager_start_ap(void)
{
    if (s_ap_active) return ESP_OK;
    wifi_config_t ap = {0};
    utf8_copy((char *)ap.ap.ssid, sizeof(ap.ap.ssid), s_ap_ssid);
    ap.ap.ssid_len = (uint8_t)strlen((char *)ap.ap.ssid);
    ap.ap.channel = 6;
    ap.ap.max_connection = 4;
    ap.ap.authmode = WIFI_AUTH_OPEN;
    ap.ap.ssid_hidden = 0;
    ap.ap.pmf_cfg.required = false;

    s_ap_active = true;
    apply_mode();
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap));
    ensure_started();
    ESP_LOGI(TAG, "debug AP requested: %s", s_ap_ssid);
    return ESP_OK;
}

void wifi_manager_stop_ap(void)
{
    if (!s_ap_active) return;
    s_ap_active = false;
    apply_mode();
    ESP_LOGI(TAG, "debug AP stopped");
}

void wifi_manager_debug_info(void)
{
    wifi_mode_t mode = WIFI_MODE_NULL;
    wifi_config_t cfg = {0};
    uint8_t primary = 0;
    wifi_second_chan_t second = WIFI_SECOND_CHAN_NONE;
    int8_t txp = 0;
    esp_wifi_get_mode(&mode);
    esp_wifi_get_config(WIFI_IF_AP, &cfg);
    esp_wifi_get_channel(&primary, &second);
    esp_wifi_get_max_tx_power(&txp);
    ESP_LOGI(TAG, "AP mode=%d ssid='%s' cfg_ch=%u auth=%d hidden=%d", (int)mode, (char *)cfg.ap.ssid,
             cfg.ap.channel, cfg.ap.authmode, cfg.ap.ssid_hidden);
    ESP_LOGI(TAG, "AP now ch=%u/%d active=%d started=%d link=%d txp=%d", primary, (int)second,
             s_ap_active ? 1 : 0, s_wifi_started ? 1 : 0, (int)s_link, txp);
}
