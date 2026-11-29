/* Keyboard regression test: hammer the layout key on the passphrase screen.
 *
 * The 123 key swaps the keyboard layout, which rebuilds every key. Tapping it
 * repeatedly used to freeze the panel, so this drives real pointer events at
 * the key (not synthetic callbacks) and checks that the layout keeps flipping.
 *
 * Run with sim/test_keys.sh.
 */

#include <stdio.h>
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

extern app_state_t g_fake;
void sim_set_phase(int phase);

#define TAPS 240

static lv_color_t g_buf[240 * 240];
static lv_display_t *g_disp;
static int32_t g_x, g_y;
static bool g_down;

static uint32_t tick_cb(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u);
}

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
    (void)area;
    (void)px_map;
    lv_display_flush_ready(disp);
}

static void read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    data->point.x = g_x;
    data->point.y = g_y;
    data->state = g_down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void pump(int ms)
{
    const int steps = ms / 5;
    for (int i = 0; i < steps; i++) {
        lv_timer_handler();
        sim_sleep(5);
    }
}

/** Depth-first search for a label; returns the widget that carries it. */
static lv_obj_t *find_label(lv_obj_t *parent, const char *text)
{
    const uint32_t n = lv_obj_get_child_count(parent);
    for (uint32_t i = 0; i < n; i++) {
        lv_obj_t *child = lv_obj_get_child(parent, i);
        if (lv_obj_check_type(child, &lv_label_class) && strcmp(lv_label_get_text(child), text) == 0) {
            return child;
        }
        lv_obj_t *hit = find_label(child, text);
        if (hit) return hit;
    }
    return NULL;
}

static lv_obj_t *key_button(const char *text)
{
    lv_obj_t *label = find_label(lv_screen_active(), text);
    return label ? lv_obj_get_parent(label) : NULL;
}

static void tap(lv_indev_t *indev, int32_t x, int32_t y)
{
    g_x = x;
    g_y = y;
    g_down = true;
    lv_indev_read(indev);
    pump(30);
    g_down = false;
    lv_indev_read(indev);
    pump(30);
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

    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, read_cb);

    sim_set_phase(PROV_KEYBOARD);
    ui_show_setup();
    pump(400);

    int flips = 0;
    for (int i = 0; i < TAPS; i++) {
        const char *want = (i & 1) ? "ABC" : "123";
        lv_obj_t *btn = key_button(want);
        if (!btn) {
            printf("FAIL: no '%s' key on tap %d\n", want, i);
            return 2;
        }
        lv_area_t area;
        lv_obj_get_coords(btn, &area);
        tap(indev, (area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2);
        flips++;

        /* type a key on the fresh layout too, so the password label is updated
         * and the next toggle starts from a populated field */
        const char *type = (i & 1) ? "1" : "a";
        lv_obj_t *k = key_button(type);
        if (k) {
            lv_obj_get_coords(k, &area);
            tap(indev, (area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2);
        }
        if ((i + 1) % 20 == 0) printf("  %d taps\n", i + 1);
    }

    printf("ok: %d layout flips, panel still responding\n", flips);
    return 0;
}
