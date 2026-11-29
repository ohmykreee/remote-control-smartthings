/** QMI8658 6-axis IMU: gravity based auto-rotation. */
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

esp_err_t imu_init(void);

/** Start the polling task; callback fires when the screen should rotate. */
void imu_start(void (*rotation_cb)(uint8_t rotation));

void imu_set_auto_rotate(bool enabled);
bool imu_auto_rotate(void);

/** Adopt a rotation that was applied from elsewhere (console, calibration
 *  screen) so the next gravity sample does not fight it. */
void imu_set_rotation(uint8_t rotation);

/** Smoothed acceleration in g (device frame). */
void imu_accel(float *x, float *y, float *z);
