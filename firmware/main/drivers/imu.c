/**
 * QMI8658 accelerometer + gyroscope.
 *
 * Auto rotation follows the gravity vector: the UI keeps the text upright when
 * the puck is turned around its Z axis. The axis-to-rotation mapping below was
 * chosen for the Waveshare ESP32-S3-Touch-LCD-1.28 mounting (sensor X points to
 * the right edge, Y to the top edge). Flip `IMU_SIGN_*` if a batch is rotated.
 */

#include "imu.h"

#include <math.h>
#include <string.h>

#include "driver/i2c_master.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "i2c_bus.h"

static const char *TAG = "imu";

#define QMI_ADDR 0x6A
#define QMI_ADDR_ALT 0x6B
#define REG_WHO_AM_I 0x00
#define REG_CTRL1 0x02
#define REG_CTRL2 0x03
#define REG_CTRL3 0x04
#define REG_CTRL5 0x06
#define REG_CTRL7 0x08
#define REG_ACCEL 0x35
#define REG_GYRO 0x3B

#define IMU_SIGN_X 1
#define IMU_SIGN_Y 1

/** An orientation has to hold this long before it is applied. */
#define ROTATE_SETTLE_MS 500
/** After a rotation, ignore new ones for a while: turning the puck wobbles
 *  through the quadrants and every accepted change repaints the whole panel. */
#define ROTATE_COOLDOWN_MS 2000

static i2c_master_dev_handle_t s_dev;
static TaskHandle_t s_task;
static bool s_auto_rotate = true;
static void (*s_rotation_cb)(uint8_t);
static uint8_t s_rotation;
static uint8_t s_candidate;
static int64_t s_candidate_since;
static int64_t s_cooldown_until;
static float s_ax, s_ay, s_az;
static bool s_have_sample;

static esp_err_t qmi_read(uint8_t reg, uint8_t *buf, size_t len)
{
    i2c_bus_lock();
    esp_err_t err = i2c_master_transmit(s_dev, &reg, 1, 50);
    if (err == ESP_OK) err = i2c_master_receive(s_dev, buf, len, 50);
    i2c_bus_unlock();
    return err;
}

static esp_err_t qmi_write(uint8_t reg, uint8_t value)
{
    uint8_t buf[2] = {reg, value};
    i2c_bus_lock();
    const esp_err_t err = i2c_master_transmit(s_dev, buf, 2, 50);
    i2c_bus_unlock();
    return err;
}

static esp_err_t add_device(uint8_t addr)
{
    i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = addr,
        .scl_speed_hz = 400000,
    };
    return i2c_master_bus_add_device(i2c_bus_handle(), &cfg, &s_dev);
}

esp_err_t imu_init(void)
{
    if (add_device(QMI_ADDR) != ESP_OK) {
        ESP_LOGW(TAG, "primary address 0x%02X unavailable", QMI_ADDR);
    }
    uint8_t id = 0;
    esp_err_t err = s_dev ? qmi_read(REG_WHO_AM_I, &id, 1) : ESP_FAIL;
    if (err != ESP_OK || id != 0x05) {
        if (s_dev) i2c_master_bus_rm_device(s_dev);
        s_dev = NULL;
        if (add_device(QMI_ADDR_ALT) != ESP_OK) return ESP_FAIL;
        err = qmi_read(REG_WHO_AM_I, &id, 1);
    }
    if (err != ESP_OK || id != 0x05) {
        ESP_LOGE(TAG, "QMI8658 not found (id=0x%02X)", id);
        return ESP_ERR_NOT_FOUND;
    }

    qmi_write(REG_CTRL1, 0x60); /* address auto increment, little endian */
    /* CTRL2 / CTRL3: the range sits in the high nibble and the output rate in
     * the low one. Writing them the other way round leaves the chip on an
     * undefined range -- it then reports a fraction of a g at rest and the
     * auto rotation guard never passes. */
    qmi_write(REG_CTRL2, (0x02 << 4) | 0x04); /* accel +-8 g, 500 Hz */
    qmi_write(REG_CTRL3, (0x05 << 4) | 0x03); /* gyro +-512 dps, 1000 Hz */
    qmi_write(REG_CTRL5, 0x11); /* accel + gyro low pass */
    qmi_write(REG_CTRL7, 0x03); /* enable accel + gyro */
    vTaskDelay(pdMS_TO_TICKS(30));
    ESP_LOGI(TAG, "QMI8658 ready (WHO_AM_I=0x%02X)", id);
    return ESP_OK;
}

void imu_set_auto_rotate(bool enabled)
{
    s_auto_rotate = enabled;
}

bool imu_auto_rotate(void)
{
    return s_auto_rotate;
}

void imu_set_rotation(uint8_t rotation)
{
    s_rotation = rotation & 3;
    s_candidate = s_rotation;
    s_candidate_since = esp_timer_get_time() / 1000;
}

void imu_accel(float *x, float *y, float *z)
{
    if (x) *x = s_ax;
    if (y) *y = s_ay;
    if (z) *z = s_az;
}

static uint8_t rotation_from_gravity(float ax, float ay)
{
    /* Measured on the bench, not derived: with the puck in its normal pose and
     * the UI at rotation 0, the marker on the panel's top edge is the one the
     * eye calls top (gravity -0.93, 0.05); turning the puck 90 degrees clockwise
     * puts the panel's *left* edge on top (gravity 0.04, 1.06) and needs
     * rotation 3, the quarter turn that cancels it. So a clockwise turn drops
     * gravity by 90 degrees in the XY plane and the rotation by one step:
     * ay<0 -> 1, ax>0 -> 2, ay>0 -> 3, ax<0 -> 0. Every other assignment is off
     * by a quarter turn in some pose, which is what made the UI look "always
     * 90 degrees wrong". */
    if (fabsf(ay) >= fabsf(ax)) {
        return (ay < 0) ? 1 : 3;
    }
    return (ax > 0) ? 2 : 0;
}

static void imu_task(void *arg)
{
    (void)arg;
    uint8_t raw[12];
    for (;;) {
        if (qmi_read(REG_ACCEL, raw, sizeof(raw)) == ESP_OK) {
            int16_t rx = (int16_t)((raw[1] << 8) | raw[0]);
            int16_t ry = (int16_t)((raw[3] << 8) | raw[2]);
            int16_t rz = (int16_t)((raw[5] << 8) | raw[4]);
            const float scale = 1.0f / 4096.0f; /* +-8 g, 16 bit */
            float ax = (float)rx * scale * IMU_SIGN_X;
            float ay = (float)ry * scale * IMU_SIGN_Y;
            float az = (float)rz * scale;
            if (!s_have_sample) {
                s_ax = ax; s_ay = ay; s_az = az;
                s_have_sample = true;
            } else {
                s_ax = s_ax * 0.75f + ax * 0.25f;
                s_ay = s_ay * 0.75f + ay * 0.25f;
                s_az = s_az * 0.75f + az * 0.25f;
            }

            if (s_auto_rotate) {
                /* Only rotate when the display is not lying flat. */
                if (fabsf(s_az) < 0.75f && fmaxf(fabsf(s_ax), fabsf(s_ay)) > 0.45f) {
                    uint8_t want = rotation_from_gravity(s_ax, s_ay);
                    const int64_t now = esp_timer_get_time() / 1000;
                    if (want != s_candidate) {
                        s_candidate = want;
                        s_candidate_since = now;
                    } else if (want != s_rotation && now - s_candidate_since > ROTATE_SETTLE_MS &&
                               now >= s_cooldown_until) {
                        s_rotation = want;
                        s_cooldown_until = now + ROTATE_COOLDOWN_MS;
                        ESP_LOGI(TAG, "rotation -> %u (ax=%.2f ay=%.2f az=%.2f)", s_rotation, s_ax, s_ay, s_az);
                        if (s_rotation_cb) s_rotation_cb(s_rotation);
                    }
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void imu_start(void (*rotation_cb)(uint8_t rotation))
{
    if (s_task) return;
    s_rotation_cb = rotation_cb;
    xTaskCreatePinnedToCore(imu_task, "imu", 3072, NULL, 3, &s_task, 0);
}
