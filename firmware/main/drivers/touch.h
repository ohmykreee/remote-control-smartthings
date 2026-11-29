/** CST816S capacitive touch -> LVGL pointer indev, with long-press hook. */
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "lvgl.h"

esp_err_t touch_init(void);

/** Rotation applied to raw touch coordinates (0..3 clockwise). */
void touch_set_rotation(uint8_t rotation);

/** Long press (>=2.5 s, barely moved) callback; used to reopen the setup portal. */
void touch_set_long_press_cb(void (*cb)(void));

/** Horizontal swipe callback: dir < 0 means the finger moved left. */
void touch_set_swipe_cb(void (*cb)(int dir));

/** True right after a swipe, so button handlers can ignore the release. */
bool touch_swiped_recently(void);

/** Latest raw touch point, useful for diagnostics. */
bool touch_last_point(uint16_t *x, uint16_t *y);

void touch_read(lv_indev_t *indev, lv_indev_data_t *data);
