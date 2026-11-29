/**
 * RC Companion - round companion display for dsh-remote-control.
 *
 * Boot flow:
 *   1. panel, touch, IMU and the five LVGL pages start up;
 *   2. with Wi-Fi credentials the station joins and the WebSocket client
 *      attaches to the DSH host;
 *   3. without credentials (or when the join fails) the setup flow takes the
 *      screen: scan, pick a network, type the passphrase, join, and then show
 *      the address to open from a phone, which serves the host settings page.
 */

#include <stdio.h>
#include <string.h>

#include "app_state.h"
#include "config.h"
#include "dsh_client.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "portal.h"
#include "provision.h"
#include "timekeeper.h"
#include "ui.h"
#include "ui_shade.h"
#include "util.h"
#include "wifi_manager.h"

#include "drivers/battery.h"
#include "drivers/console.h"
#include "drivers/display.h"
#include "drivers/i2c_bus.h"
#include "drivers/imu.h"
#include "drivers/touch.h"

static const char *TAG = "app";

static uint32_t lv_tick_cb(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static void media_action(const char *action)
{
    if (action) dsh_client_send_action(action);
}

static void rotation_changed(uint8_t rotation)
{
    ui_set_rotation(rotation);
}

static void ui_task(void *arg)
{
    (void)arg;
    for (;;) {
        lv_lock();
        lv_timer_handler();
        lv_unlock();
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

static void nvs_bringup(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "erasing nvs (%s)", esp_err_to_name(err));
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
}

void app_main(void)
{
    /* the touch controller NAKs while asleep; keep the console readable */
    esp_log_level_set("i2c.master", ESP_LOG_NONE);
    nvs_bringup();
    ESP_ERROR_CHECK(config_init());
    app_state_init();
    timekeeper_init();

    lv_init();
    lv_tick_set_cb(lv_tick_cb);

    ESP_ERROR_CHECK(display_init());
    display_set_rotation(config_get()->rotation);
    display_set_brightness(config_get()->brightness);

    battery_init();
    ESP_ERROR_CHECK(i2c_bus_init());
    if (touch_init() != ESP_OK) ESP_LOGE(TAG, "touch unavailable");
    touch_set_rotation(config_get()->rotation);
    if (imu_init() == ESP_OK) {
        imu_set_auto_rotate(config_get()->auto_rotate);
        imu_start(rotation_changed);
    }

    const ui_actions_t actions = {
        .media_action = media_action,
        .open_setup = provision_open,
    };
    ui_init(&actions);

    wifi_manager_init();
    provision_init();
    provision_start();

    xTaskCreatePinnedToCore(ui_task, "ui", 8192, NULL, 4, NULL, 1);
    console_start(provision_open);

    ESP_LOGI(TAG, "RC Companion ready (host='%s:%u', tls=%u, ssid='%s')", config_get()->host, config_get()->port,
             config_get()->tls, config_get()->wifi_ssid);

    int64_t last_batt = 0;
    int64_t last_rssi = 0;
    int64_t last_client_start = 0;
    for (;;) {
        provision_tick();
        const prov_phase_t phase = provision_phase();
        const bool sta = wifi_manager_sta_connected();

        if (phase == PROV_IDLE) {
            /* the pull-down shade may cover the pages, keep them underneath */
            if (!ui_shade_visible() && !ui_shade_asleep() && ui_setup_visible()) ui_show_main();
        } else if (!ui_setup_visible() && !ui_shade_asleep() && !ui_shade_visible()) {
            /* while the panel is off the black screen stays; the next wake
             * hands over to the setup flow if it is still needed */
            ui_show_setup();
        }

        /* the settings page lives on the network we just joined */
        if (sta && !portal_running()) portal_start();

        /* once the host is reachable the pages take over by themselves */
        if (phase == PROV_ONLINE) {
            app_state_t st;
            app_state_snapshot(&st);
            if (st.ws_connected) provision_close();
        }

        const int64_t now = now_ms();
        if (now - last_batt > 30000 || last_batt == 0) {
            last_batt = now;
            float v = 0;
            int pct = 0;
            battery_read(&v, &pct);
            app_state_lock();
            app_state_mut()->batt_volts = v;
            app_state_mut()->batt_percent = pct;
            app_state_unlock();
            app_state_mark_dirty(ST_DIRTY_DEVICE);
        }
        if (now - last_rssi > 15000) {
            last_rssi = now;
            if (sta) {
                app_state_lock();
                app_state_mut()->rssi = wifi_manager_rssi();
                utf8_copy(app_state_mut()->ip, sizeof(app_state_mut()->ip), wifi_manager_ip());
                app_state_unlock();
                app_state_mark_dirty(ST_DIRTY_LINK);
            }
        }
        if (sta && config_get()->host[0] && !dsh_client_started() && now - last_client_start > 5000) {
            last_client_start = now;
            dsh_client_start();
        }

        vTaskDelay(pdMS_TO_TICKS(300));
    }
}
