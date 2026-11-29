/* Host replacements for the firmware services the UI depends on. */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "app_state.h"
#include "drivers/touch.h"
#include "timekeeper.h"

app_state_t g_fake;

void app_state_snapshot(app_state_t *out) { if (out) *out = g_fake; }
void app_state_lock(void) {}
void app_state_unlock(void) {}
app_state_t *app_state_mut(void) { return &g_fake; }
void app_state_mark_dirty(uint32_t flags) { (void)flags; }
uint32_t app_state_take_dirty(void) { return 0; }
void app_state_set_link(bool connected, const char *note) { (void)connected; (void)note; }
void app_state_init(void) {}

void touch_set_swipe_cb(void (*cb)(int dir)) { (void)cb; }
void touch_set_vswipe_cb(void (*cb)(int dir)) { (void)cb; }
void touch_set_press_cb(bool (*cb)(void)) { (void)cb; }
bool touch_swiped_recently(void) { return false; }

/* ---- panel and IMU stand-ins: the preview only needs the state to hold ---- */

static uint8_t s_sim_rotation;
static bool s_sim_autorot;

void display_set_rotation(uint8_t rotation) { s_sim_rotation = (uint8_t)(rotation & 3); }
void touch_set_rotation(uint8_t rotation) { (void)rotation; }
bool touch_last_point(uint16_t *x, uint16_t *y)
{
    if (x) *x = 0;
    if (y) *y = 0;
    return false;
}

void imu_set_auto_rotate(bool enabled) { s_sim_autorot = enabled; }
bool imu_auto_rotate(void) { return s_sim_autorot; }
void imu_set_rotation(uint8_t rotation) { s_sim_rotation = (uint8_t)(rotation & 3); }
void imu_accel(float *x, float *y, float *z)
{
    /* the preview sits in the upright pose */
    if (x) *x = 0.0f;
    if (y) *y = -1.0f;
    if (z) *z = 0.0f;
}

int64_t sim_now_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000LL + ts.tv_nsec / 1000;
}

static struct tm fixed_tm(void)
{
    struct tm tm = {0};
    tm.tm_year = 2026 - 1900;
    tm.tm_mon = 10; /* November */
    tm.tm_mday = 29;
    tm.tm_hour = 10;
    tm.tm_min = 8;
    tm.tm_sec = 33;
    tm.tm_wday = 6; /* Saturday */
    return tm;
}

bool timekeeper_local(struct tm *out)
{
    if (!out) return false;
    *out = fixed_tm();
    return true;
}

void timekeeper_hm(char *out, size_t size)
{
    snprintf(out, size, "10:08");
}

void timekeeper_date(char *out, size_t size)
{
    snprintf(out, size, "11月29日 周六");
}

bool timekeeper_valid(void) { return true; }
void timekeeper_init(void) {}
void timekeeper_sntp_start(void) {}
void timekeeper_set_epoch(int64_t epoch) { (void)epoch; }
bool timekeeper_set_from_iso(const char *iso) { (void)iso; return true; }

/* ---- provisioning: a fixed script so the setup screens can be rendered ---- */

#include "provision.h"
#include "wifi_manager.h"

static prov_phase_t s_phase = PROV_LIST;
static uint32_t s_rev = 1;

static const char *const kSimSsids[] = {"Home-2.4G", "Neighbour_5G", "Office-WiFi", "Cafe-Guest", "Lab-5G"};
static const int kSimRssi[] = {-52, -68, -74, -83, -88};
static const wifi_auth_mode_t kSimAuth[] = {WIFI_AUTH_WPA2_PSK, WIFI_AUTH_WPA2_PSK, WIFI_AUTH_WPA2_PSK,
                                            WIFI_AUTH_WPA3_PSK, WIFI_AUTH_OPEN};
static wifi_ap_record_t s_aps[5];

void sim_set_phase(int phase)
{
    s_phase = (prov_phase_t)phase;
    s_rev++;
}

void provision_init(void) {}
void provision_start(void) {}
void provision_tick(void) {}
void provision_open(void) {}
void provision_rescan(void) {}
bool provision_select(int index) { (void)index; return true; }
void provision_submit(const char *passphrase) { (void)passphrase; }
void provision_retry(void) {}
void provision_cancel(void) {}
void provision_close(void) {}

prov_phase_t provision_phase(void)
{
    return s_phase;
}

const wifi_ap_record_t *provision_ap(int index)
{
    if (index < 0 || index >= 5) return NULL;
    memset(&s_aps[index], 0, sizeof(s_aps[index]));
    snprintf((char *)s_aps[index].ssid, sizeof(s_aps[index].ssid), "%s", kSimSsids[index]);
    s_aps[index].rssi = kSimRssi[index];
    s_aps[index].authmode = kSimAuth[index];
    return &s_aps[index];
}

void provision_view(prov_view_t *out)
{
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->phase = s_phase;
    out->revision = s_rev;
    out->count = 5;
    snprintf(out->target, sizeof(out->target), "%s", kSimSsids[0]);
    out->target_secure = true;
    out->retry_ok = s_phase == PROV_FAILED;
    snprintf(out->error, sizeof(out->error), "%s", "无法连接 Home-2.4G（错误 2）");
    snprintf(out->ip, sizeof(out->ip), "%s", "172.16.3.180");
    snprintf(out->url, sizeof(out->url), "http://172.16.3.180");
    snprintf(out->ssid, sizeof(out->ssid), "%s", kSimSsids[0]);
}

/* ---- wifi_manager: just enough for the setup screens to render ---- */

static bool s_sim_ap;
static const char *s_sim_ssid = "Home-2.4G";

esp_err_t wifi_manager_start_ap(void) { s_sim_ap = true; return ESP_OK; }
void wifi_manager_stop_ap(void) { s_sim_ap = false; }
bool wifi_manager_ap_active(void) { return s_sim_ap; }
const char *wifi_manager_ap_ssid(void) { return "RC-Companion-7A3C"; }
const char *wifi_manager_ip(void) { return "172.16.3.180"; }
bool wifi_manager_sta_connected(void) { return true; }
const char *wifi_manager_ssid(void) { return s_sim_ssid; }
int wifi_manager_rssi(void) { return -58; }
int wifi_manager_disconnect_reason(void) { return 0; }
const char *wifi_manager_last_error(void) { return ""; }
wifi_link_state_t wifi_manager_link_state(void) { return WIFI_LINK_CONNECTED; }
void wifi_manager_join(const char *ssid, const char *pass) { (void)pass; if (ssid) s_sim_ssid = ssid; }
void wifi_manager_forget(void) {}
void wifi_manager_disconnect(void) {}
void wifi_manager_set_scanning(bool scanning) { (void)scanning; }
void wifi_manager_debug_info(void) {}
uint16_t wifi_manager_scan(wifi_ap_record_t *out, uint16_t max) { (void)out; (void)max; return 0; }

/* ---- provisioning: the extra entry the list's hotspot button uses ---- */

void provision_portal_open(void)
{
    s_phase = PROV_ONLINE;
    s_rev++;
}

/* ---- config + display: the shade drives brightness and switches the panel off ---- */

#include "config.h"
#include "drivers/display.h"

static app_config_t s_sim_cfg = {.port = 38765, .brightness = 80};
static uint8_t s_sim_brightness = 80;

const app_config_t *config_get(void) { return &s_sim_cfg; }
app_config_t *config_mut(void) { return &s_sim_cfg; }
esp_err_t config_save(void) { return ESP_OK; }
esp_err_t config_init(void) { return ESP_OK; }
bool config_has_wifi(void) { return true; }

void display_set_brightness(uint8_t percent) { s_sim_brightness = percent; }
uint8_t display_get_brightness(void) { return s_sim_brightness; }

/* ---- preview hooks ---- */

void sim_set_ap(bool on) { s_sim_ap = on; s_rev++; }
uint8_t sim_brightness(void) { return s_sim_brightness; }
