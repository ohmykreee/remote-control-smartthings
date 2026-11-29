/* Headless LVGL renderer: renders every page to a PPM for design review. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#define sim_sleep(ms) Sleep(ms)
#else
#include <unistd.h>
#define sim_sleep(ms) usleep((ms) * 1000)
#endif

#include "lvgl.h"
#include "provision.h"
#include "ui.h"
#include "ui_shade.h"
#include "ui_theme.h"

extern app_state_t g_fake;
void sim_set_ap(bool on);
void sim_set_phase(int phase);

static lv_color_t g_buf[240 * 240];
static uint16_t g_frame[240 * 240];
static lv_display_t *g_disp;

static uint32_t tick_cb(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u);
}

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
    const int w = area->x2 - area->x1 + 1;
    const int h = area->y2 - area->y1 + 1;
    for (int y = 0; y < h; y++) {
        memcpy(&g_frame[(size_t)(area->y1 + y) * 240 + area->x1], px_map + (size_t)y * w * 2, (size_t)w * 2);
    }
    lv_display_flush_ready(disp);
}

static void save_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n240 240\n255\n");
    for (int i = 0; i < 240 * 240; i++) {
        const uint16_t c = g_frame[i];
        const unsigned r = (unsigned)(((c >> 11) & 0x1F) * 255 / 31);
        const unsigned g = (unsigned)(((c >> 5) & 0x3F) * 255 / 63);
        const unsigned b = (unsigned)((c & 0x1F) * 255 / 31);
        fputc((int)r, f);
        fputc((int)g, f);
        fputc((int)b, f);
    }
    fclose(f);
    printf("wrote %s\n", path);
}

static void pump(int ms)
{
    for (int i = 0; i < ms / 10; i++) {
        lv_timer_handler();
        sim_sleep(10);
    }
}

static void render(const char *path)
{
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(g_disp);
    save_ppm(path);
}

static void fill_fake(void)
{
    memset(&g_fake, 0, sizeof(g_fake));
    g_fake.ws_connected = true;
    g_fake.wifi_connected = true;
    g_fake.batt_percent = 88;
    g_fake.batt_volts = 3.98f;
    g_fake.rssi = -52;

    g_fake.account_ok = true;
    g_fake.signed_in = true;
    g_fake.balance = 62.379;
    g_fake.today_spend = 0.0927;
    g_fake.window_spend = 18.8999;
    g_fake.low_threshold = 30;
    strcpy(g_fake.currency, "CNY");
    strcpy(g_fake.spend_window, "最近 7 天");

    g_fake.session_count = 2;
    g_fake.session_running = 1;
    g_fake.session_pending = 0;
    strcpy(g_fake.session_title, "ESP32-S3 圆形触摸屏遥控面板");

    g_fake.wx_ok = true;
    strcpy(g_fake.city, "南昌");
    g_fake.temp = 12.55f;
    g_fake.feels_like = 11.92f;
    g_fake.high = 20.6f;
    g_fake.low = 8.53f;
    g_fake.humidity = 78;
    g_fake.wind = 3.9f;
    g_fake.code = 45;
    g_fake.is_day = false;
    g_fake.aqi = 78;
    g_fake.aqi_level = 2;
    strcpy(g_fake.aqi_cat, "良");
    strcpy(g_fake.sunrise, "06:49");
    strcpy(g_fake.sunset, "17:19");

    g_fake.media_available = true;
    g_fake.playing = true;
    g_fake.can_next = true;
    g_fake.can_prev = true;
    g_fake.can_playpause = true;
    strcpy(g_fake.media_title, "POLYBIUS GB SPEEDRUN -Glitchless 100% WR in 0:03:57-");
    strcpy(g_fake.media_artist, "かめりあ · 削除 · Camellia feat. nanahira");
    strcpy(g_fake.media_app, "QQ音乐");
    g_fake.pos_ms = 83000;
    g_fake.dur_ms = 227000;
    g_fake.media_sampled_ms = 0;
    g_fake.volume = 0.26f;

    g_fake.cpu_usage = 16.1f;
    g_fake.mem_percent = 42.5f;
    g_fake.gpu_util = 4;
    g_fake.vram_percent = 15.3f;
    g_fake.mem_used = 14572634112ULL;
    g_fake.mem_total = 34266902528ULL;
    g_fake.vram_used = 2627391488ULL;
    g_fake.vram_total = 17163091968ULL;
    g_fake.gpu_temp = 43;
    g_fake.cores = 16;
    strcpy(g_fake.gpu_name, "AMD Radeon RX 7800 XT");
}

int main(void)
{
    lv_init();
    lv_tick_set_cb(tick_cb);
    g_disp = lv_display_create(240, 240);
    lv_display_set_color_format(g_disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(g_disp, g_buf, NULL, sizeof(g_buf), LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(g_disp, flush_cb);
    lv_display_set_default(g_disp);

    const ui_actions_t actions = {0};
    ui_init(&actions);
    fill_fake();

    ui_clock_update(&g_fake);
    ui_weather_update(&g_fake);
    ui_music_update(&g_fake);
    ui_fish_update(&g_fake);
    ui_perf_update(&g_fake);

    const char *names[5] = {"clock", "weather", "music", "fish", "perf"};
    for (int i = 0; i < 5; i++) {
        char path[128];
        snprintf(path, sizeof(path), "sim/out/%s.ppm", names[i]);
        ui_select_page(i);
        render(path);
    }

    /* idle fish: no outer ring at all, only the status row */
    g_fake.session_count = 1;
    g_fake.session_running = 0;
    g_fake.session_pending = 0;
    g_fake.session_error = 0;
    ui_fish_update(&g_fake);
    ui_select_page(3);
    render("sim/out/fish-idle.ppm");
    fill_fake();
    ui_fish_update(&g_fake);

    /* the pull-down shade: brightness panel, QR panel, QR panel with its own AP */
    ui_select_page(0);
    ui_shade_show(0);
    pump(400);
    render("sim/out/shade-bright.ppm");

    ui_shade_show(1);
    pump(400);
    render("sim/out/shade-qr.ppm");

    sim_set_ap(true);
    pump(400);
    render("sim/out/shade-ap.ppm");
    ui_shade_close();
    pump(400);
    sim_set_ap(false);

    /* the setup flow, one frame per phase */
    sim_set_phase(PROV_LIST);
    ui_show_setup();
    pump(400);
    render("sim/out/wifi-list.ppm");

    sim_set_phase(PROV_KEYBOARD);
    pump(400);
    ui_setup_preview_text("hunter2!!");
    pump(120);
    render("sim/out/wifi-keyboard.ppm");

    sim_set_phase(PROV_SCANNING);
    pump(400);
    render("sim/out/wifi-scanning.ppm");

    sim_set_phase(PROV_FAILED);
    pump(400);
    render("sim/out/wifi-failed.ppm");

    sim_set_phase(PROV_ONLINE);
    pump(400);
    render("sim/out/wifi-online.ppm");

    /* same screen once the hotspot is on: the QR flips to 192.168.4.1 */
    sim_set_ap(true);
    pump(400);
    render("sim/out/wifi-ap.ppm");
    sim_set_ap(false);

    ui_show_main();
    return 0;
}
