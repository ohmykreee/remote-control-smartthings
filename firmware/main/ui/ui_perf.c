#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "ui_icons.h"
#include "ui_ring.h"
#include "ui_theme.h"

static lv_obj_t *s_page;
static lv_obj_t *s_arc[4];
static lv_obj_t *s_txt[4];
static lv_obj_t *s_temp;

#define SPAN 80
enum { Q_CPU, Q_MEM, Q_GPU, Q_VRAM };

/* quadrant start angle, fill-from-right flag */
static const int kStart[4] = {185, 275, 95, 5};
static const bool kFromRight[4] = {false, true, true, false};

static void set_quad(int q, float percent)
{
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    const int span = (int)((float)SPAN * percent / 100.0f);
    int start, end;
    if (kFromRight[q]) {
        end = kStart[q] + SPAN;
        start = end - span;
    } else {
        start = kStart[q];
        end = start + span;
    }
    ui_ring_arc_set(s_arc[q], start, end);
}

static lv_obj_t *metric(lv_obj_t *parent, const void *icon, lv_color_t color, int x, int y, lv_obj_t **txt)
{
    lv_obj_t *row = ui_icon_row(parent, 4);
    lv_obj_align(row, LV_ALIGN_CENTER, x, y);
    ui_image(row, icon, 18, color, LV_OPA_COVER);
    *txt = ui_label(row, F_D20, color, "0%");
    return row;
}

lv_obj_t *ui_perf_create(lv_obj_t *parent)
{
    s_page = ui_page_create(parent);

    /* four fixed hues -- the arcs read as CPU / memory / GPU / video memory at a
     * glance and must not change with the console's accent colour */
    const lv_color_t colors[4] = {COL_ACCENT, COL_CYAN, COL_VIOLET, COL_PINK};
    for (int q = 0; q < 4; q++) {
        s_arc[q] = ui_ring_arc(s_page, UI_RING_RADIUS, UI_RING_WIDTH, colors[q], 255);
    }

    /* the numbers sit inside their own quarter with a margin to the band;
     * the middle is left to the temperature core */
    metric(s_page, &ic_cpu, COL_ACCENT, -50, -44, &s_txt[Q_CPU]);
    metric(s_page, &ic_mem, COL_CYAN, 50, -44, &s_txt[Q_MEM]);
    metric(s_page, &ic_gpu, COL_VIOLET, -50, 44, &s_txt[Q_GPU]);
    metric(s_page, &ic_vram, COL_PINK, 50, 44, &s_txt[Q_VRAM]);

    lv_obj_t *core = lv_obj_create(s_page);
    lv_obj_remove_style_all(core);
    lv_obj_set_size(core, 100, 56);
    lv_obj_align(core, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_radius(core, 18, 0);
    lv_obj_set_style_bg_color(core, lv_color_hex(0x081412), 0);
    lv_obj_set_style_bg_opa(core, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(core, lv_color_hex(0x16302B), 0);
    lv_obj_set_style_border_width(core, 1, 0);
    lv_obj_remove_flag(core, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(core, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *row = ui_icon_row(core, 4);
    lv_obj_align(row, LV_ALIGN_CENTER, 0, -9);
    ui_image(row, &ic_temp, 18, COL_TEXT_2, LV_OPA_COVER);
    s_temp = ui_label(row, F_D28, COL_TEXT, "--°");

    lv_obj_t *caption = ui_label(core, F_CJK13, COL_TEXT_3, "GPU 温度");
    lv_obj_align(caption, LV_ALIGN_CENTER, 0, 15);
    return s_page;
}

void ui_perf_update(const app_state_t *st)
{
    char buf[32];
    set_quad(Q_CPU, st->cpu_usage);
    set_quad(Q_MEM, st->mem_percent);
    set_quad(Q_GPU, st->gpu_util);
    set_quad(Q_VRAM, st->vram_percent);

    snprintf(buf, sizeof(buf), "%.0f%%", st->cpu_usage);
    ui_label_set(s_txt[Q_CPU], buf);
    snprintf(buf, sizeof(buf), "%.0f%%", st->mem_percent);
    ui_label_set(s_txt[Q_MEM], buf);
    snprintf(buf, sizeof(buf), "%.0f%%", st->gpu_util);
    ui_label_set(s_txt[Q_GPU], buf);
    snprintf(buf, sizeof(buf), "%.0f%%", st->vram_percent);
    ui_label_set(s_txt[Q_VRAM], buf);

    if (st->gpu_temp > 0) {
        snprintf(buf, sizeof(buf), "%d°", st->gpu_temp);
        ui_label_set(s_temp, buf);
        lv_obj_set_style_text_color(s_temp, st->gpu_temp >= 80 ? COL_DANGER : COL_TEXT, 0);
    } else {
        ui_label_set(s_temp, "--°");
    }
}
