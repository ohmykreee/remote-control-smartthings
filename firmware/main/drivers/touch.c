/** CST816S touch driver. */

#include "touch.h"

#include <stdlib.h>
#include <string.h>

#include "board.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "i2c_bus.h"
#include "lvgl.h"

static const char *TAG = "touch";

#define CST816S_ADDR 0x15
#define REG_TOUCH 0x02
#define REG_CHIP_ID 0xA7
#define REG_DIS_AUTOSLEEP 0xFE

/** The CST816S stops answering I2C about this many failed polls after it sleeps. */
#define RECOVER_AFTER_FAILS 90
/** Give up faster next time if the controller keeps dying, up to this gap. */
#define RECOVER_MAX_FAILS 900

static i2c_master_dev_handle_t s_dev;
static uint8_t s_rotation;
static bool s_pressed;
static uint16_t s_raw_x, s_raw_y;
static int64_t s_press_started_ms;
/* press position in screen coordinates (after the rotation), so a swipe keeps
 * its meaning when the panel is turned */
static uint16_t s_press_x, s_press_y;
static bool s_ignore_gesture;
static void (*s_swipe_cb)(int dir);
static void (*s_vswipe_cb)(int dir);
static bool (*s_press_cb)(void);
static int64_t s_swiped_at = -10000;

static uint32_t s_io_fail;
static uint32_t s_fail_streak;
static uint32_t s_recover_gap = RECOVER_AFTER_FAILS;

static esp_err_t reg_read(uint8_t reg, uint8_t *buf, size_t len)
{
    if (!s_dev) return ESP_ERR_INVALID_STATE;
    i2c_bus_lock();
    esp_err_t err = i2c_master_transmit(s_dev, &reg, 1, 50);
    if (err == ESP_OK) err = i2c_master_receive(s_dev, buf, len, 50);
    i2c_bus_unlock();
    if (err != ESP_OK && ++s_io_fail % 300 == 1) {
        ESP_LOGW(TAG, "touch read failed (%s), controller asleep?", esp_err_to_name(err));
    }
    return err;
}

static esp_err_t reg_write(uint8_t reg, uint8_t value)
{
    if (!s_dev) return ESP_ERR_INVALID_STATE;
    uint8_t buf[2] = {reg, value};
    i2c_bus_lock();
    const esp_err_t err = i2c_master_transmit(s_dev, buf, 2, 50);
    i2c_bus_unlock();
    return err;
}

/**
 * A fresh CST816S sleeps after a few idle seconds and then NAKs every I2C
 * transfer until something resets it. Polling the panel every 20 ms cannot
 * prevent that (the timer counts touch activity, not reads), so turn the
 * automatic low-power mode off; this has to be repeated after every reset.
 */
static void controller_configure(void)
{
    if (reg_write(REG_DIS_AUTOSLEEP, 0x01) != ESP_OK) {
        ESP_LOGW(TAG, "could not disable touch auto sleep");
    }
}

static void controller_pulse_reset(void)
{
    gpio_set_level(PIN_TOUCH_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(12));
    gpio_set_level(PIN_TOUCH_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(60));
}

/**
 * Last-resort recovery: the panel stopped answering. Reset the chip and start
 * over; the finger that is down right now has to be lifted first.
 */
static void controller_recover(void)
{
    ESP_LOGW(TAG, "touch controller unresponsive, resetting");
    s_fail_streak = 0;
    s_pressed = false;
    s_ignore_gesture = true;
    if (s_recover_gap < RECOVER_MAX_FAILS) s_recover_gap += RECOVER_AFTER_FAILS;
    controller_pulse_reset();
    controller_configure();
}

esp_err_t touch_init(void)
{
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << PIN_TOUCH_RST),
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&io));
    gpio_config_t irq = {
        .pin_bit_mask = (1ULL << PIN_TOUCH_INT),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&irq));

    /* a controller left in standby NAKs everything, so wake it before probing */
    controller_pulse_reset();

    i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CST816S_ADDR,
        .scl_speed_hz = 400000,
    };
    esp_err_t err = i2c_master_bus_add_device(i2c_bus_handle(), &cfg, &s_dev);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "add device: %s", esp_err_to_name(err));
        return err;
    }

    controller_configure();

    uint8_t id = 0;
    if (reg_read(REG_CHIP_ID, &id, 1) == ESP_OK) {
        ESP_LOGI(TAG, "CST816S chip id 0x%02X", id);
    } else {
        ESP_LOGW(TAG, "chip id read failed");
    }

    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, touch_read);
    lv_indev_set_scroll_limit(indev, 10);

    return ESP_OK;
}

void touch_set_rotation(uint8_t rotation)
{
    s_rotation = rotation & 3;
}

void touch_set_swipe_cb(void (*cb)(int dir))
{
    s_swipe_cb = cb;
}

void touch_set_vswipe_cb(void (*cb)(int dir))
{
    s_vswipe_cb = cb;
}

void touch_set_press_cb(bool (*cb)(void))
{
    s_press_cb = cb;
}

bool touch_swiped_recently(void)
{
    return esp_timer_get_time() / 1000 - s_swiped_at < 500;
}

bool touch_last_point(uint16_t *x, uint16_t *y)
{
    if (x) *x = s_raw_x;
    if (y) *y = s_raw_y;
    return s_pressed;
}

static void rotate_point(uint16_t *x, uint16_t *y)
{
    const uint16_t w = LCD_H_RES - 1;
    const uint16_t h = LCD_V_RES - 1;
    switch (s_rotation & 3) {
    case 1: {
        uint16_t nx = *y;
        uint16_t ny = h - *x;
        *x = nx;
        *y = ny;
        break;
    }
    case 2:
        *x = w - *x;
        *y = h - *y;
        break;
    case 3: {
        uint16_t nx = w - *y;
        uint16_t ny = *x;
        *x = nx;
        *y = ny;
        break;
    }
    default:
        break;
    }
}

/* LVGL reads touch state from its own task context. */
void touch_read(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    uint8_t buf[6] = {0};
    bool down = false;
    uint16_t x = s_raw_x, y = s_raw_y;

    /* CST816S, from register 0x02: finger count, then X and Y as 12-bit
     * high/low pairs (0x03..0x06). The count is the first byte read, not the
     * second: reading it one byte late made the X high nibble do the job, so
     * every coordinate came out shifted a byte -- X/Y landed in the thousands
     * and no tap ever hit the widget under the finger. */
    const esp_err_t err = reg_read(REG_TOUCH, buf, sizeof(buf));
    if (err == ESP_OK) {
        s_fail_streak = 0;
        s_recover_gap = RECOVER_AFTER_FAILS;
        const uint8_t points = buf[0] & 0x0F;
        /* An idle CST8xx frame reads 0xFF everywhere; 0xFF & 0x0F is 15, and
         * the resulting 0xFFF coordinates would look like a press in the
         * bottom-right corner. The panel reports one or two contacts. */
        if (points >= 1 && points <= 2) {
            uint32_t rx = (uint32_t)(((buf[1] & 0x0F) << 8) | buf[2]);
            uint32_t ry = (uint32_t)(((buf[3] & 0x0F) << 8) | buf[4]);
            /* Some controller builds report the full 12-bit range instead of
             * panel pixels; scale those down so both land on the panel. */
            if (rx >= LCD_H_RES || ry >= LCD_V_RES) {
                rx = rx * LCD_H_RES / 4096u;
                ry = ry * LCD_V_RES / 4096u;
            }
            if (rx < LCD_H_RES && ry < LCD_V_RES) {
                x = (uint16_t)rx;
                y = (uint16_t)ry;
                down = true;
            }
            if (!s_pressed) {
                ESP_LOGD(TAG, "press %02X %02X %02X %02X %02X -> %u,%u", buf[0], buf[1], buf[2], buf[3], buf[4],
                         (unsigned)x, (unsigned)y);
            }
        }
    } else if (++s_fail_streak >= s_recover_gap) {
        controller_recover();
    }

    const int64_t now = esp_timer_get_time() / 1000;
    uint16_t lx = x, ly = y;
    rotate_point(&lx, &ly);

    if (down) {
        s_raw_x = x;
        s_raw_y = y;
        if (!s_pressed) {
            s_pressed = true;
            s_press_started_ms = now;
            s_press_x = lx;
            s_press_y = ly;
            s_ignore_gesture = false;
            /* the first touch after the panel went black only wakes it */
            if (s_press_cb && s_press_cb()) s_ignore_gesture = true;
        }
        if (s_ignore_gesture) {
            data->state = LV_INDEV_STATE_RELEASED;
            return;
        }
        data->point.x = lx;
        data->point.y = ly;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        if (s_pressed && !s_ignore_gesture) {
            const int dx = (int)lx - (int)s_press_x;
            const int dy = (int)ly - (int)s_press_y;
            const int adx = abs(dx);
            const int ady = abs(dy);
            const int64_t held = now - s_press_started_ms;
            if (held < 800) {
                if (adx > 42 && adx >= ady) {
                    s_swiped_at = now;
                    if (s_swipe_cb) s_swipe_cb(dx < 0 ? -1 : 1);
                } else if (ady > 42) {
                    s_swiped_at = now;
                    if (s_vswipe_cb) s_vswipe_cb(dy < 0 ? -1 : 1);
                }
            }
        }
        s_pressed = false;
        s_ignore_gesture = false;
        data->point.x = lx;
        data->point.y = ly;
        data->state = LV_INDEV_STATE_RELEASED;
    }
}
