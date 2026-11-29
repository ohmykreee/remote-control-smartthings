#include "ui_ring.h"

#include <math.h>

#include "ui_theme.h"

lv_obj_t *ui_ring_arc(lv_obj_t *parent, int radius, int width, lv_color_t color, lv_opa_t opa)
{
    return ui_ring_arc_rot(parent, radius, width, color, opa, 0);
}

lv_obj_t *ui_ring_arc_rot(lv_obj_t *parent, int radius, int width, lv_color_t color, lv_opa_t opa, int rotation)
{
    lv_obj_t *arc = lv_arc_create(parent);
    lv_obj_remove_style_all(arc);
    lv_obj_set_size(arc, radius * 2, radius * 2);
    lv_obj_set_pos(arc, UI_W / 2 - radius, UI_H / 2 - radius);
    lv_arc_set_rotation(arc, rotation);
    lv_arc_set_bg_angles(arc, 0, 360);
    lv_arc_set_angles(arc, 0, 0);
    lv_obj_set_style_arc_opa(arc, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, width, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, color, LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(arc, opa, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(arc, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_style_border_opa(arc, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_style_pad_all(arc, 0, LV_PART_KNOB);
    lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    return arc;
}

void ui_ring_arc_set(lv_obj_t *arc, int start_deg, int end_deg)
{
    if (!arc) return;
    if (end_deg < start_deg) end_deg = start_deg;
    lv_arc_set_angles(arc, start_deg, end_deg);
}

lv_obj_t *ui_ring_dot(lv_obj_t *parent, int size, lv_color_t color)
{
    lv_obj_t *dot = lv_obj_create(parent);
    lv_obj_remove_style_all(dot);
    lv_obj_set_size(dot, size, size);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(dot, color, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_color(dot, color, 0);
    lv_obj_set_style_shadow_width(dot, 10, 0);
    lv_obj_set_style_shadow_opa(dot, 120, 0);
    lv_obj_remove_flag(dot, LV_OBJ_FLAG_CLICKABLE);
    return dot;
}

void ui_ring_dot_place(lv_obj_t *dot, int radius, int angle_deg)
{
    if (!dot) return;
    const float a = (float)angle_deg * (float)M_PI / 180.0f;
    const int cx = UI_W / 2 + (int)lroundf((float)radius * cosf(a));
    const int cy = UI_H / 2 + (int)lroundf((float)radius * sinf(a));
    lv_obj_set_pos(dot, cx - lv_obj_get_width(dot) / 2, cy - lv_obj_get_height(dot) / 2);
}

static void breathe_exec(void *var, int32_t value)
{
    lv_obj_set_style_arc_opa((lv_obj_t *)var, (lv_opa_t)value, LV_PART_INDICATOR);
    lv_obj_set_style_arc_width((lv_obj_t *)var, 4 + value / 60, LV_PART_INDICATOR);
}

void ui_ring_breathe(lv_obj_t *arc, bool enable, lv_color_t color)
{
    if (!arc) return;
    lv_anim_delete(arc, breathe_exec);
    lv_obj_set_style_arc_color(arc, color, LV_PART_INDICATOR);
    if (!enable) {
        lv_obj_set_style_arc_opa(arc, LV_OPA_COVER, LV_PART_INDICATOR);
        return;
    }
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, arc);
    lv_anim_set_values(&anim, 80, 255);
    lv_anim_set_duration(&anim, 1600);
    lv_anim_set_playback_duration(&anim, 1600);
    lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_in_out);
    lv_anim_set_exec_cb(&anim, breathe_exec);
    lv_anim_start(&anim);
}
