#include "provision.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "util.h"
#include "wifi_manager.h"

static const char *TAG = "prov";

/** A join that has not reached the access point by now is a failure. */
#define JOIN_TIMEOUT_MS 25000
/** How long a dropped link may stay down before the picker returns. */
#define ONLINE_GRACE_MS 10000

static SemaphoreHandle_t s_lock;
static prov_phase_t s_phase;
static uint32_t s_revision = 1;
static wifi_ap_record_t s_aps[PROV_MAX_APS];
static int s_count;
static char s_target[33];
static char s_last_pass[CFG_PASS_MAX];
static bool s_target_secure;
static bool s_retry_ok;
static char s_error[72];
static char s_url[40];
static int64_t s_join_deadline;
static int64_t s_online_since;
static volatile bool s_scan_busy;

static void lock(void)
{
    if (s_lock) xSemaphoreTake(s_lock, portMAX_DELAY);
}

static void unlock(void)
{
    if (s_lock) xSemaphoreGive(s_lock);
}

static void touch(void)
{
    s_revision++;
}

static void set_phase(prov_phase_t phase)
{
    s_phase = phase;
    touch();
    ESP_LOGI(TAG, "phase %d", (int)phase);
}

static void set_error(const char *text)
{
    snprintf(s_error, sizeof(s_error), "%s", text ? text : "");
    touch();
}

static void fill_url(void)
{
    const char *ip = wifi_manager_ip();
    if (ip && ip[0]) snprintf(s_url, sizeof(s_url), "http://%s", ip);
    else s_url[0] = '\0';
}

static void scan_task(void *arg)
{
    (void)arg;
    wifi_ap_record_t *found = malloc(sizeof(wifi_ap_record_t) * PROV_MAX_APS);
    uint16_t n = 0;
    if (found) n = wifi_manager_scan(found, PROV_MAX_APS);

    s_scan_busy = false;
    lock();
    if (s_phase == PROV_SCANNING) {
        if (found && n) memcpy(s_aps, found, sizeof(wifi_ap_record_t) * n);
        s_count = n;
        if (n) {
            set_error("");
            set_phase(PROV_LIST);
        } else {
            set_error("未发现网络，请靠近路由器后重试");
            set_phase(PROV_FAILED);
        }
    }
    unlock();
    free(found);
    vTaskDelete(NULL);
}

static void start_scan(void)
{
    lock();
    set_phase(PROV_SCANNING);
    set_error("");
    s_retry_ok = false;
    s_count = 0;
    unlock();
    if (s_scan_busy) return;
    s_scan_busy = true;
    if (xTaskCreate(scan_task, "prov-scan", 4096, NULL, 3, NULL) != pdPASS) {
        s_scan_busy = false;
        lock();
        set_error("扫描任务启动失败");
        set_phase(PROV_FAILED);
        unlock();
    }
}

static void begin_join(const char *ssid, const char *pass)
{
    lock();
    snprintf(s_target, sizeof(s_target), "%s", ssid);
    snprintf(s_last_pass, sizeof(s_last_pass), "%s", pass ? pass : "");
    set_error("");
    s_join_deadline = now_ms() + JOIN_TIMEOUT_MS;
    s_retry_ok = true;
    set_phase(PROV_CONNECTING);
    unlock();
    wifi_manager_join(ssid, pass);
}

void provision_init(void)
{
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    s_phase = PROV_IDLE;
}

void provision_start(void)
{
    if (config_has_wifi()) {
        lock();
        snprintf(s_target, sizeof(s_target), "%s", config_get()->wifi_ssid);
        s_join_deadline = now_ms() + JOIN_TIMEOUT_MS;
        set_phase(PROV_CONNECTING);
        unlock();
        wifi_manager_start();
    } else {
        provision_open();
    }
}

void provision_open(void)
{
    start_scan();
}

void provision_rescan(void)
{
    start_scan();
}

void provision_portal_open(void)
{
    lock();
    s_online_since = now_ms();
    s_retry_ok = false;
    set_error("");
    set_phase(PROV_ONLINE);
    unlock();
    /* the address page points the phone at 192.168.4.1 while this is up */
    wifi_manager_start_ap();
}

bool provision_select(int index)
{
    lock();
    if (s_phase != PROV_LIST || index < 0 || index >= s_count) {
        unlock();
        return false;
    }
    const wifi_ap_record_t *ap = &s_aps[index];
    snprintf(s_target, sizeof(s_target), "%s", (const char *)ap->ssid);
    s_last_pass[0] = 0;
    s_target_secure = (ap->authmode != WIFI_AUTH_OPEN);
    const bool needs_pass = s_target_secure;
    char ssid[33];
    snprintf(ssid, sizeof(ssid), "%s", s_target);
    if (needs_pass) {
        set_phase(PROV_KEYBOARD);
        unlock();
        ESP_LOGI(TAG, "password for '%s'", ssid);
        return true;
    }
    s_join_deadline = now_ms() + JOIN_TIMEOUT_MS;
    s_retry_ok = true;
    set_phase(PROV_CONNECTING);
    unlock();
    wifi_manager_join(ssid, NULL);
    return false;
}

void provision_submit(const char *passphrase)
{
    char ssid[33];
    lock();
    ssid[0] = '\0';
    if (s_phase == PROV_KEYBOARD) snprintf(ssid, sizeof(ssid), "%s", s_target);
    unlock();
    if (!ssid[0]) return;
    begin_join(ssid, passphrase ? passphrase : "");
}

void provision_retry(void)
{
    char ssid[33];
    char pass[CFG_PASS_MAX];
    lock();
    snprintf(ssid, sizeof(ssid), "%s", s_target);
    snprintf(pass, sizeof(pass), "%s", s_last_pass);
    unlock();
    if (!ssid[0]) {
        provision_open();
        return;
    }
    begin_join(ssid, pass);
}

void provision_cancel(void)
{
    bool rescan = false;
    lock();
    const prov_phase_t phase = s_phase;
    if (phase == PROV_KEYBOARD || phase == PROV_FAILED) {
        if (s_count) {
            set_phase(PROV_LIST);
        } else {
            rescan = true;
            set_phase(PROV_SCANNING);
        }
    }
    unlock();
    if (rescan) start_scan();
    if (phase == PROV_ONLINE) provision_close();
}

void provision_close(void)
{
    lock();
    set_phase(PROV_IDLE);
    unlock();
}

void provision_tick(void)
{
    const wifi_link_state_t link = wifi_manager_link_state();
    const int64_t now = now_ms();
    bool start_scan_now = false;

    lock();
    switch (s_phase) {
    case PROV_IDLE:
        if (!config_has_wifi()) {
            start_scan_now = true;
        } else if (link == WIFI_LINK_FAILED) {
            snprintf(s_error, sizeof(s_error), "%s", wifi_manager_last_error());
            set_phase(PROV_FAILED);
        }
        break;
    case PROV_CONNECTING:
        if (link == WIFI_LINK_CONNECTED) {
            fill_url();
            s_online_since = now;
            set_phase(PROV_ONLINE);
        } else if (link == WIFI_LINK_FAILED) {
            set_error(wifi_manager_last_error());
            set_phase(PROV_FAILED);
        } else if (now > s_join_deadline) {
            set_error("连接超时，请确认密码或靠近路由器");
            set_phase(PROV_FAILED);
        }
        break;
    case PROV_ONLINE:
        fill_url();
        if (link == WIFI_LINK_CONNECTED) {
            s_online_since = now;
        } else if (!wifi_manager_ap_active() && now - s_online_since > ONLINE_GRACE_MS) {
            set_error("Wi-Fi 已断开");
            set_phase(PROV_FAILED);
        }
        break;
    default:
        break;
    }
    unlock();

    if (start_scan_now) start_scan();
}

const wifi_ap_record_t *provision_ap(int index)
{
    if (index < 0 || index >= PROV_MAX_APS) return NULL;
    return &s_aps[index];
}

prov_phase_t provision_phase(void)
{
    lock();
    const prov_phase_t phase = s_phase;
    unlock();
    return phase;
}

void provision_view(prov_view_t *out)
{
    if (!out) return;
    memset(out, 0, sizeof(*out));
    lock();
    out->phase = s_phase;
    out->revision = s_revision;
    out->count = s_count;
    snprintf(out->target, sizeof(out->target), "%s", s_target);
    out->target_secure = s_target_secure;
    out->retry_ok = s_retry_ok;
    snprintf(out->error, sizeof(out->error), "%s", s_error);
    snprintf(out->ip, sizeof(out->ip), "%s", wifi_manager_ip());
    snprintf(out->url, sizeof(out->url), "%s", s_url);
    snprintf(out->ssid, sizeof(out->ssid), "%s", wifi_manager_ssid());
    unlock();
}
