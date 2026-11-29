/** GC9A01A 240x240 panel over SPI2, plus LVGL display registration. */

#include "display.h"

#include <string.h>

#include "board.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lvgl.h"

static const char *TAG = "display";

/* MADCTL for 0/90/180/270 degree clockwise rotation (BGR panel). */
static const uint8_t kMadctl[4] = {0x08, 0x68, 0xC8, 0xA8};

static spi_device_handle_t s_spi;
static uint8_t s_rotation;
static uint8_t s_brightness = 80;
static lv_display_t *s_disp;
static lv_color_t *s_draw_buf[2];
/* the flush is queued to SPI DMA; these describe the transfer in flight */
static spi_transaction_t s_flush_txn[2];
static uint8_t s_flush_idx;
/* CS/DC toggling is hand-rolled, so commands and pixel transfers must not
 * overlap: a command issued while the DMA still holds the wire would flip DC
 * mid-frame and the panel reads pixel data as commands (white screen). */
static SemaphoreHandle_t s_panel_lock;

/* Panel draw buffer stride: 24 lines of RGB565. Two of these are the largest
 * internal-RAM block the firmware keeps; 40 lines (38 KB together) starved the
 * TLS handshake of the contiguous 8 KB it needs, which showed up as a
 * certificate allocation error from mbedTLS. */
#define DRAW_BUF_LINES 24
#define DRAW_BUF_PIXELS (DISPLAY_H_RES * DRAW_BUF_LINES)
#define DRAW_BUF_BYTES  (DRAW_BUF_PIXELS * 2) /* RGB565 */

static void lcd_cs(int level)
{
    gpio_set_level(PIN_LCD_CS, level);
}

static void panel_take(void)
{
    if (s_panel_lock) xSemaphoreTake(s_panel_lock, portMAX_DELAY);
}

static void panel_give(void)
{
    if (s_panel_lock) xSemaphoreGive(s_panel_lock);
}

static void lcd_cmd(uint8_t cmd, const uint8_t *data, size_t len)
{
    spi_transaction_t t = {
        .length = 8,
        .tx_buffer = &cmd,
    };
    panel_take();
    lcd_cs(0);
    gpio_set_level(PIN_LCD_DC, 0);
    ESP_ERROR_CHECK(spi_device_polling_transmit(s_spi, &t));
    if (len) {
        gpio_set_level(PIN_LCD_DC, 1);
        spi_transaction_t td = {
            .length = len * 8,
            .tx_buffer = data,
        };
        ESP_ERROR_CHECK(spi_device_polling_transmit(s_spi, &td));
    }
    lcd_cs(1);
    panel_give();
}

static void lcd_cmd1(uint8_t cmd, uint8_t value)
{
    lcd_cmd(cmd, &value, 1);
}

static void lcd_reset(void)
{
    gpio_set_level(PIN_LCD_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(PIN_LCD_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(PIN_LCD_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(120));
}

static void lcd_init_regs(void)
{
    lcd_cmd1(0xEF, 0x00);
    lcd_cmd1(0xEB, 0x14);
    lcd_cmd1(0xFE, 0x00);
    lcd_cmd1(0xEF, 0x00);
    lcd_cmd1(0xEB, 0x14);
    lcd_cmd1(0x84, 0x40);
    lcd_cmd1(0x85, 0xFF);
    lcd_cmd1(0x86, 0xFF);
    lcd_cmd1(0x87, 0xFF);
    lcd_cmd1(0x88, 0x0A);
    lcd_cmd1(0x89, 0x21);
    lcd_cmd1(0x8A, 0x00);
    lcd_cmd1(0x8B, 0x80);
    lcd_cmd1(0x8C, 0x01);
    lcd_cmd1(0x8D, 0x01);
    lcd_cmd1(0x8E, 0xFF);
    lcd_cmd1(0x8F, 0xFF);

    const uint8_t b6[] = {0x00, 0x20};
    lcd_cmd(0xB6, b6, sizeof(b6));
    lcd_cmd1(0x36, kMadctl[0]);
    lcd_cmd1(0x3A, 0x05); /* RGB565 */

    const uint8_t gamma1[] = {0x08, 0x08, 0x08, 0x08};
    lcd_cmd(0x90, gamma1, sizeof(gamma1));
    lcd_cmd1(0xBD, 0x06);
    lcd_cmd1(0xBC, 0x00);
    const uint8_t ff[] = {0x60, 0x01, 0x04};
    lcd_cmd(0xFF, ff, sizeof(ff));
    lcd_cmd1(0xC3, 0x13);
    lcd_cmd1(0xC4, 0x13);
    lcd_cmd1(0xC9, 0x22);
    lcd_cmd1(0xBE, 0x11);
    const uint8_t e1[] = {0x10, 0x0E};
    lcd_cmd(0xE1, e1, sizeof(e1));
    const uint8_t df[] = {0x21, 0x0C, 0x02};
    lcd_cmd(0xDF, df, sizeof(df));
    const uint8_t f0[] = {0x45, 0x09, 0x08, 0x08, 0x26, 0x2A};
    lcd_cmd(0xF0, f0, sizeof(f0));
    const uint8_t f1[] = {0x43, 0x70, 0x72, 0x36, 0x37, 0x6F};
    lcd_cmd(0xF1, f1, sizeof(f1));
    lcd_cmd(0xF2, f0, sizeof(f0));
    lcd_cmd(0xF3, f1, sizeof(f1));
    const uint8_t ed[] = {0x1B, 0x0B};
    lcd_cmd(0xED, ed, sizeof(ed));
    lcd_cmd1(0xAE, 0x77);
    lcd_cmd1(0xCD, 0x63);

    const uint8_t p70[] = {0x07, 0x07, 0x04, 0x0E, 0x0F, 0x09, 0x07, 0x08, 0x03};
    lcd_cmd(0x70, p70, sizeof(p70));
    lcd_cmd1(0xE8, 0x34);

    const uint8_t p62[] = {0x18, 0x0D, 0x71, 0xED, 0x70, 0x70, 0x18, 0x0F, 0x71, 0xEF, 0x70, 0x70};
    lcd_cmd(0x62, p62, sizeof(p62));
    const uint8_t p63[] = {0x18, 0x11, 0x71, 0xF1, 0x70, 0x70, 0x18, 0x13, 0x71, 0xF3, 0x70, 0x70};
    lcd_cmd(0x63, p63, sizeof(p63));
    const uint8_t p64[] = {0x28, 0x29, 0xF1, 0x01, 0xF1, 0x00, 0x07};
    lcd_cmd(0x64, p64, sizeof(p64));
    const uint8_t p66[] = {0x3C, 0x00, 0xCD, 0x67, 0x45, 0x45, 0x10, 0x00, 0x00, 0x00};
    lcd_cmd(0x66, p66, sizeof(p66));
    const uint8_t p67[] = {0x00, 0x3C, 0x00, 0x00, 0x00, 0x01, 0x54, 0x10, 0x32, 0x98};
    lcd_cmd(0x67, p67, sizeof(p67));
    const uint8_t p74[] = {0x10, 0x85, 0x80, 0x00, 0x00, 0x4E, 0x00};
    lcd_cmd(0x74, p74, sizeof(p74));

    const uint8_t p98[] = {0x3E, 0x07};
    lcd_cmd(0x98, p98, sizeof(p98));
    lcd_cmd(0x35, NULL, 0); /* tearing effect line on */
    lcd_cmd(0x21, NULL, 0); /* display inversion on */
    lcd_cmd(0x11, NULL, 0); /* sleep out */
    vTaskDelay(pdMS_TO_TICKS(120));
    lcd_cmd(0x29, NULL, 0); /* display on */
    vTaskDelay(pdMS_TO_TICKS(20));
}

static void lcd_set_window(int x1, int y1, int x2, int y2)
{
    uint8_t caset[4] = {(uint8_t)(x1 >> 8), (uint8_t)x1, (uint8_t)(x2 >> 8), (uint8_t)x2};
    uint8_t raset[4] = {(uint8_t)(y1 >> 8), (uint8_t)y1, (uint8_t)(y2 >> 8), (uint8_t)y2};
    lcd_cmd(0x2A, caset, 4);
    lcd_cmd(0x2B, raset, 4);
    lcd_cmd(0x2C, NULL, 0);
}

static inline void swap_rgb565(void *buf, size_t pixels)
{
    uint16_t *p = (uint16_t *)buf;
    for (size_t i = 0; i < pixels; i++) {
        p[i] = (uint16_t)((p[i] >> 8) | (p[i] << 8));
    }
}

/* Runs when a transaction of this device finishes. Command transactions carry
 * no user pointer and are ignored here (they manage their own CS); the pixel
 * transfers are marked, and on those: release the panel and tell LVGL the
 * buffer is free again so the next strip can be rendered while this one is
 * still on the wire. */
static void IRAM_ATTR lcd_spi_post(spi_transaction_t *t)
{
    if (!t->user) return;
    lcd_cs(1);
    if (s_disp) lv_display_flush_ready(s_disp);
    BaseType_t woken = pdFALSE;
    if (s_panel_lock) xSemaphoreGiveFromISR(s_panel_lock, &woken);
    if (woken == pdTRUE) portYIELD_FROM_ISR();
}

void display_flush_area(int x1, int y1, int x2, int y2, const void *pixels)
{
    if (!s_spi) return;
    const int w = x2 - x1 + 1;
    const int h = y2 - y1 + 1;
    const size_t px = (size_t)w * (size_t)h;
    swap_rgb565((void *)pixels, px);
    lcd_set_window(x1, y1, x2, y2);

    /* Queue the pixels instead of polling them out: the caller can render the
     * next strip while this one is on the wire (about 1.2 ms per strip). */
    spi_transaction_t *t = &s_flush_txn[s_flush_idx];
    s_flush_idx ^= 1;
    memset(t, 0, sizeof(*t));
    t->length = px * 16;
    t->tx_buffer = pixels;
    t->user = (void *)1;
    panel_take();
    lcd_cs(0);
    gpio_set_level(PIN_LCD_DC, 1);
    const esp_err_t err = spi_device_queue_trans(s_spi, t, portMAX_DELAY);
    if (err != ESP_OK) {
        lcd_cs(1);
        panel_give();
        lv_display_flush_ready(s_disp);
    }
}

/* ---------------- LVGL glue ---------------- */

static void lv_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
    (void)disp; /* completion is signalled from the DMA callback */
    display_flush_area(area->x1, area->y1, area->x2, area->y2, px_map);
}

static void backlight_init(void)
{
    ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = 5000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer));
    ledc_channel_config_t ch = {
        .gpio_num = PIN_LCD_BL,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
        .hpoint = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&ch));
}

void display_set_brightness(uint8_t percent)
{
    if (percent > 100) percent = 100;
    s_brightness = percent;
    uint32_t duty = (uint32_t)percent * 1023 / 100;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

uint8_t display_get_brightness(void)
{
    return s_brightness;
}

void display_set_rotation(uint8_t rotation)
{
    s_rotation = rotation & 3;
    if (s_spi) {
        lcd_cmd1(0x36, kMadctl[s_rotation]);
    }
}

uint8_t display_get_rotation(void)
{
    return s_rotation;
}

esp_err_t display_init(void)
{
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << PIN_LCD_CS) | (1ULL << PIN_LCD_DC) | (1ULL << PIN_LCD_RST),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&io));
    gpio_set_level(PIN_LCD_CS, 1);
    gpio_set_level(PIN_LCD_DC, 1);
    gpio_set_level(PIN_LCD_RST, 1);
    backlight_init();

    spi_bus_config_t bus = {
        .mosi_io_num = PIN_LCD_MOSI,
        .miso_io_num = -1,
        .sclk_io_num = PIN_LCD_SCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = DISPLAY_H_RES * DISPLAY_V_RES * 2,
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(LCD_SPI_HOST, &bus, SPI_DMA_CH_AUTO), TAG, "spi bus");

    spi_device_interface_config_t dev = {
        .clock_speed_hz = LCD_SPI_HZ,
        .mode = 0,
        .spics_io_num = -1,
        .queue_size = 4,
        .post_cb = lcd_spi_post,
    };
    ESP_RETURN_ON_ERROR(spi_bus_add_device(LCD_SPI_HOST, &dev, &s_spi), TAG, "spi device");

    s_panel_lock = xSemaphoreCreateBinary();
    if (!s_panel_lock) return ESP_ERR_NO_MEM;
    xSemaphoreGive(s_panel_lock);

    lcd_reset();
    lcd_init_regs();
    lcd_cmd(0x2C, NULL, 0);

    s_draw_buf[0] = heap_caps_malloc(DRAW_BUF_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    s_draw_buf[1] = heap_caps_malloc(DRAW_BUF_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!s_draw_buf[0] || !s_draw_buf[1]) {
        ESP_LOGE(TAG, "no draw buffers");
        return ESP_ERR_NO_MEM;
    }

    s_disp = lv_display_create(DISPLAY_H_RES, DISPLAY_V_RES);
    if (!s_disp) return ESP_ERR_NO_MEM;
    lv_display_set_color_format(s_disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(s_disp, s_draw_buf[0], s_draw_buf[1], DRAW_BUF_BYTES, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(s_disp, lv_flush_cb);
    lv_display_set_default(s_disp);

    /* fade the panel in so the first frames do not blind anyone */
    for (int i = 0; i <= s_brightness; i += 4) {
        display_set_brightness((uint8_t)i);
        vTaskDelay(pdMS_TO_TICKS(6));
    }
    display_set_brightness(s_brightness);

    ESP_LOGI(TAG, "GC9A01A ready on SPI2 @ %d MHz", LCD_SPI_HZ / 1000000);
    return ESP_OK;
}

const uint16_t *display_capture(uint16_t *out_frame, int *out_w, int *out_h)
{
    if (!out_frame) return NULL;
    lv_draw_buf_t *snap = lv_snapshot_take(lv_screen_active(), LV_COLOR_FORMAT_RGB565);
    if (!snap) return NULL;
    const int w = (int)snap->header.w;
    const int h = (int)snap->header.h;
    if (w != DISPLAY_H_RES || h != DISPLAY_V_RES) {
        lv_draw_buf_destroy(snap);
        return NULL;
    }
    memcpy(out_frame, snap->data, (size_t)w * h * 2);
    lv_draw_buf_destroy(snap);
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
    return out_frame;
}
