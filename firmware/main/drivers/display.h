/** GC9A01A 240x240 round IPS panel driver + LVGL display binding. */
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#define DISPLAY_H_RES 240
#define DISPLAY_V_RES 240

/**
 * Initialise SPI bus, panel and backlight, then register an LVGL display.
 * Draw buffers live in internal RAM so SPI DMA can read them directly.
 */
esp_err_t display_init(void);

/** Rotate the panel in 90 degree steps (0..3, clockwise). */
void display_set_rotation(uint8_t rotation);
uint8_t display_get_rotation(void);

/** Backlight brightness 0..100. */
void display_set_brightness(uint8_t percent);
uint8_t display_get_brightness(void);

/** Flush one LVGL area (RGB565, native endian) to the panel. */
void display_flush_area(int x1, int y1, int x2, int y2, const void *pixels);

/** Render the active screen once into a full RGB565 frame buffer (for `/shot`). */
const uint16_t *display_capture(uint16_t *out_frame, int *out_w, int *out_h);
