/**
 * Board pin map for Waveshare ESP32-S3-Touch-LCD-1.28.
 *
 * Reference: Waveshare ESP32-S3-Touch-LCD-1.28 demo (DEV_Config.h).
 */
#pragma once

#define LCD_H_RES 240
#define LCD_V_RES 240

/* GC9A01A over 4-wire SPI */
#define PIN_LCD_CS   9
#define PIN_LCD_DC   8
#define PIN_LCD_SCLK 10
#define PIN_LCD_MOSI 11
#define PIN_LCD_RST  14
#define PIN_LCD_BL   2

/* Shared I2C bus: CST816S touch + QMI8658 IMU */
#define PIN_I2C_SDA  6
#define PIN_I2C_SCL  7
#define PIN_TOUCH_INT 5
#define PIN_TOUCH_RST 13

/* Battery voltage divider (200K/100K) */
#define PIN_BAT_ADC  1

#define LCD_SPI_HOST SPI2_HOST
#define LCD_SPI_HZ   (80 * 1000 * 1000)
