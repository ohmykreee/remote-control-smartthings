/** CST816S capacitive touch -> LVGL pointer indev, with gesture hooks. */
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "lvgl.h"

esp_err_t touch_init(void);

/** Rotation applied to raw touch coordinates (0..3 clockwise). */
void touch_set_rotation(uint8_t rotation);

/** Horizontal swipe callback: dir < 0 means the finger moved left. */
void touch_set_swipe_cb(void (*cb)(int dir));

/** Vertical swipe callback: dir < 0 means the finger moved up. */
void touch_set_vswipe_cb(void (*cb)(int dir));

/**
 * Press callback, run before a new touch reaches LVGL. Returning true swallows
 * the whole gesture -- used to wake the panel from its black "screen off"
 * state without also clicking whatever sits under the finger.
 */
void touch_set_press_cb(bool (*cb)(void));

/** True right after a swipe, so button handlers can ignore the release. */
bool touch_swiped_recently(void);

/** Latest raw touch point, useful for diagnostics. */
bool touch_last_point(uint16_t *x, uint16_t *y);

void touch_read(lv_indev_t *indev, lv_indev_data_t *data);
