/** Ring chrome and arc helpers for the round display. */
#pragma once

#include "lvgl.h"

/**
 * The progress rings sit against the edge of the glass: the band's outer edge
 * is UI_RING_RADIUS, two pixels in from the rim, so a full ring reads as if it
 * comes out of the bezel rather than floating inside it.
 */
#define UI_RING_RADIUS 118
#define UI_RING_WIDTH 13
#define UI_RING_GLOW_WIDTH (UI_RING_WIDTH + 6)
/** The halo behind a ring: a few pixels wider than the band, nothing more. */
/** Radius for a marker sitting in the middle of the band. */
#define UI_RING_DOT_RADIUS (UI_RING_RADIUS - UI_RING_WIDTH / 2)

/**
 * Create a ring arc.
 * @param radius    outer radius in pixels (centred on the screen)
 * @param width     stroke width, drawn inwards from the radius
 * @param rotation  angle offset in degrees (270 puts 0 at 12 o'clock)
 */
lv_obj_t *ui_ring_arc(lv_obj_t *parent, int radius, int width, lv_color_t color, lv_opa_t opa);
lv_obj_t *ui_ring_arc_rot(lv_obj_t *parent, int radius, int width, lv_color_t color, lv_opa_t opa, int rotation);

/** Set the visible portion in LVGL angles on the arc's own rotated frame. */
void ui_ring_arc_set(lv_obj_t *arc, int start_deg, int end_deg);

/** Small filled dot (status rows, not the ring itself). */
lv_obj_t *ui_ring_dot(lv_obj_t *parent, int size, lv_color_t color);
void ui_ring_dot_place(lv_obj_t *dot, int radius, int angle_deg);

/**
 * The marker that rides the ring at a value: a short, rounded arc -- a long
 * ellipse bent along the band, so it sits exactly on the line instead of
 * floating beside it like a separate dot.
 */
lv_obj_t *ui_ring_head(lv_obj_t *parent, int rotation, lv_color_t color);
/** @param center_deg  where the marker sits, in the arc's own frame */
void ui_ring_head_place(lv_obj_t *head, int center_deg, int length_deg);

/** Start/stop a slow breathing animation on an arc. */
void ui_ring_breathe(lv_obj_t *arc, bool enable, lv_color_t color);

/**
 * A ring arc drawn as a strip of short arcs with interpolated colours, so the
 * progress reads as a gradient instead of two flat halves meeting at a seam.
 * LVGL arcs take one colour each; segments are the cheapest way to a fade.
 */
#define UI_RING_GRADIENT_MAX 16

typedef struct {
    lv_obj_t *arc[UI_RING_GRADIENT_MAX];
    int count;
    int rotation;
    lv_color_t from;
    lv_color_t to;
} ui_ring_gradient_t;

/**
 * Build the segments; `from` is the colour at the start angle, `to` at the end,
 * and `rotation` moves the whole ring (0 = 3 o'clock, 180 = 9 o'clock).
 */
void ui_ring_gradient_create(ui_ring_gradient_t *grad, lv_obj_t *parent, int count, lv_color_t from, lv_color_t to,
                             int rotation);

/** Paint [start_deg, end_deg) with the gradient; an empty range hides it. */
void ui_ring_gradient_set(ui_ring_gradient_t *grad, int start_deg, int end_deg);

/**
 * Progress around the whole circle in the ring's own frame: the colours stay
 * put at their angle and only the visible sweep grows, so the bar keeps its
 * palette from 0 to 100 %.
 */
void ui_ring_gradient_span(ui_ring_gradient_t *grad, int span_deg);
