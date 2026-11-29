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

void ui_ring_gradient_create(ui_ring_gradient_t *grad, lv_obj_t *parent, int count, lv_color_t from, lv_color_t to,
                             int rotation)
{
    if (!grad) return;
    if (count < 2) count = 2;
    if (count > UI_RING_GRADIENT_MAX) count = UI_RING_GRADIENT_MAX;
    grad->count = count;
    grad->rotation = rotation;
    grad->from = from;
    grad->to = to;
    for (int i = 0; i < count; i++) {
        const uint8_t mix = (uint8_t)(255 * i / (count - 1));
        grad->arc[i] = ui_ring_arc_rot(parent, UI_RING_RADIUS, UI_RING_WIDTH, lv_color_mix(to, from, mix), 255,
                                       rotation);
        /* flat ends: rounded caps between segments pinch the band, which reads
         * as a notch; the two outer ends are rounded again below */
        lv_obj_set_style_arc_rounded(grad->arc[i], false, LV_PART_INDICATOR);
    }
}

void ui_ring_gradient_set(ui_ring_gradient_t *grad, int start_deg, int end_deg)
{
    if (!grad || grad->count == 0) return;
    const int span = end_deg - start_deg;
    int first_visible = -1;
    int last_visible = -1;
    for (int i = 0; i < grad->count; i++) {
        if (span <= 0) {
            ui_ring_arc_set(grad->arc[i], start_deg, start_deg);
            continue;
        }
        int a = start_deg + span * i / grad->count;
        int b = start_deg + span * (i + 1) / grad->count;
        /* a degree of overlap keeps the flat ends from leaving a gap */
        if (i + 1 < grad->count && b < end_deg) b += 1;
        if (b > end_deg) b = end_deg;
        if (a > b) a = b;
        ui_ring_arc_set(grad->arc[i], a, b);
        if (b > a) {
            if (first_visible < 0) first_visible = i;
            last_visible = i;
        }
    }
    for (int i = 0; i < grad->count; i++) {
        const bool cap = (i == first_visible || i == last_visible);
        lv_obj_set_style_arc_rounded(grad->arc[i], cap, LV_PART_INDICATOR);
    }
}

lv_obj_t *ui_ring_head(lv_obj_t *parent, int rotation, lv_color_t color)
{
    lv_obj_t *head = ui_ring_arc_rot(parent, UI_RING_RADIUS, UI_RING_WIDTH, color, 255, rotation);
    lv_arc_set_angles(head, 0, 0);
    return head;
}

void ui_ring_head_place(lv_obj_t *head, int center_deg, int length_deg)
{
    if (!head) return;
    if (length_deg < 2) length_deg = 2;
    int start = center_deg - length_deg / 2;
    start = ((start % 360) + 360) % 360;
    int end = start + length_deg;
    if (end > 360) end = 360;
    lv_arc_set_angles(head, start, end);
}

void ui_ring_gradient_span(ui_ring_gradient_t *grad, int span_deg)
{
    if (!grad || grad->count == 0) return;
    const int n = grad->count;
    if (span_deg < 0) span_deg = 0;
    if (span_deg > 360) span_deg = 360;
    int first_visible = -1;
    int last_visible = -1;
    for (int i = 0; i < n; i++) {
        const int a = 360 * i / n;
        const int b = 360 * (i + 1) / n;
        if (a >= span_deg) {
            lv_arc_set_angles(grad->arc[i], 0, 0);
            continue;
        }
        /* interior segments run one degree into the next one: the caps are flat,
         * and without the overlap a hairline of background shows at every joint */
        int end = (b < span_deg) ? b + 1 : span_deg;
        if (end > 360) end = 360;
        if (end <= a) {
            lv_arc_set_angles(grad->arc[i], 0, 0);
            continue;
        }
        lv_arc_set_angles(grad->arc[i], a, end);
        if (first_visible < 0) first_visible = i;
        last_visible = i;
    }
    for (int i = 0; i < n; i++) {
        const bool cap = (i == first_visible || i == last_visible);
        lv_obj_set_style_arc_rounded(grad->arc[i], cap, LV_PART_INDICATOR);
    }
}
