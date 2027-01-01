/*
 * dev_ui_blockers.c: live 2D wall light-blocker ([[blockers]]) editor tab
 * and direct canvas endpoint/segment dragging for the [F9] Lighting Editor.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "lighting/dev_ui_internal.h"
#include "nshvc/nshvc.h"

enum {
    BLK_ADD_X   = 8,   BLK_ADD_W   = 52,
    BLK_DRAW_X  = 63,  BLK_DRAW_W  = 70,
    BLK_SNAP_X  = 136, BLK_SNAP_W  = 68,
    BLK_DEL_X   = 207, BLK_DEL_W   = 49
};

static const SliderDef blocker_sliders[] = {
    { "OPACITY", 0.00f, 1.00f, 0.05f, 2, 0, offsetof(LightBlocker, opacity),  0, 0 },
    { "SOFT",    0.50f, 32.0f, 0.50f, 1, 4, offsetof(LightBlocker, softness), 0, 0 }
};

void dev_ui_blockers_sliders(const SliderDef **out_defs, int *out_count)
{
    *out_defs = blocker_sliders;
    *out_count = dev_ui.live_scene.blocker_count > 0
               ? (int)(sizeof blocker_sliders / sizeof blocker_sliders[0])
               : 0;
}

static void clamp_selected_blocker(void)
{
    if (dev_ui.live_scene.blocker_count <= 0) {
        dev_ui.selected_blocker = 0;
    } else if (dev_ui.selected_blocker < 0 || dev_ui.selected_blocker >= dev_ui.live_scene.blocker_count) {
        dev_ui.selected_blocker = dev_ui.live_scene.blocker_count - 1;
    }
}

static float point_to_segment_dist2(float px, float py, float x0, float y0, float x1, float y1)
{
    float sx = x1 - x0;
    float sy = y1 - y0;
    float len2 = sx * sx + sy * sy;
    float t = len2 > 1e-4f ? dev_clampf(((px - x0) * sx + (py - y0) * sy) / len2, 0.0f, 1.0f) : 0.0f;
    float dx = px - (x0 + sx * t);
    float dy = py - (y0 + sy * t);
    return dx * dx + dy * dy;
}

static void snap_endpoint_hv(float ax, float ay, float *bx, float *by, bool force_hv)
{
    float dx = *bx - ax;
    float dy = *by - ay;
    float adx = fabsf(dx);
    float ady = fabsf(dy);
    if (force_hv) {
        if (adx >= ady) {
            *by = ay;
        } else {
            *bx = ax;
        }
        return;
    }
    if (dev_ui.blocker_snap_hv && (adx > 4.0f || ady > 4.0f)) {
        if (ady < adx * 0.14f) {
            *by = ay;
        } else if (adx < ady * 0.14f) {
            *bx = ax;
        }
    }
}

static void add_default_blocker(void)
{
    if (dev_ui.live_scene.blocker_count >= LIGHT_BLOCKERS_MAX) {
        dev_ui_set_status_flash("BLOCKER CAP REACHED");
        return;
    }
    float wx = 128.0f, wy = 112.0f;
    if (dev_ui.live_scene.light_count > 0) {
        wx = dev_ui.live_scene.lights[0].wx + 32.0f;
        wy = dev_ui.live_scene.lights[0].wy + 32.0f;
    }
    int idx = dev_ui.live_scene.blocker_count++;
    LightBlocker *bl = &dev_ui.live_scene.blockers[idx];
    memset(bl, 0, sizeof *bl);
    snprintf(bl->name, sizeof bl->name, "WALL %d", idx + 1);
    bl->x0 = floorf(wx);
    bl->y0 = floorf(wy - 28.0f);
    bl->x1 = floorf(wx);
    bl->y1 = floorf(wy + 28.0f);
    bl->opacity = 1.0f;
    bl->softness = 6.0f;
    dev_ui.selected_blocker = idx;
    dev_ui.guides_on = true;
    dev_ui.dirty = true;
    dev_ui_set_status_flash("ADDED WALL BLOCKER");
}

static void delete_selected_blocker(void)
{
    if (dev_ui.live_scene.blocker_count <= 0) {
        return;
    }
    clamp_selected_blocker();
    int idx = dev_ui.selected_blocker;
    for (int i = idx; i + 1 < dev_ui.live_scene.blocker_count; i++) {
        dev_ui.live_scene.blockers[i] = dev_ui.live_scene.blockers[i + 1];
    }
    dev_ui.live_scene.blocker_count--;
    dev_ui.blocker_drag_mode = BLK_DRAG_NONE;
    clamp_selected_blocker();
    dev_ui.dirty = true;
    dev_ui_set_status_flash("DELETED WALL BLOCKER");
}

static void cycle_selected_blocker_only_when(void)
{
    if (dev_ui.live_scene.blocker_count <= 0 || dev_ui.live_scene.state_count <= 0) {
        return;
    }
    clamp_selected_blocker();
    LightBlocker *bl = &dev_ui.live_scene.blockers[dev_ui.selected_blocker];
    int sc = dev_ui.live_scene.state_count;
    int cur = -1;
    bool cur_neg = false;
    if (bl->only_when[0] != '\0') {
        cur_neg = (bl->only_when[0] == '!');
        cur = lighting_scene_find_state(&dev_ui.live_scene, cur_neg ? (bl->only_when + 1) : bl->only_when);
    }
    if (cur < 0) {
        snprintf(bl->only_when, sizeof bl->only_when, "%s", dev_ui.live_scene.states[0].id);
    } else if (!cur_neg) {
        snprintf(bl->only_when, sizeof bl->only_when, "!%s", dev_ui.live_scene.states[cur].id);
    } else if (cur + 1 < sc) {
        snprintf(bl->only_when, sizeof bl->only_when, "%s", dev_ui.live_scene.states[cur + 1].id);
    } else {
        bl->only_when[0] = '\0';
    }
    dev_ui.dirty = true;
}

void dev_ui_blockers_render_bars(DevCanvas *c)
{
    u32 header_bg  = dev_rgba(24, 30, 44, 248);
    u32 border     = dev_rgba(62, 74, 98, 255);
    u32 btn_bg     = dev_rgba(32, 40, 58, 255);
    u32 btn_hot    = dev_rgba(52, 66, 94, 255);
    u32 tab_active = dev_rgba(54, 72, 108, 255);
    u32 txt        = dev_rgba(235, 242, 255, 255);
    u32 txt_dim    = dev_rgba(154, 168, 194, 255);
    u32 col_hot    = dev_rgba(255, 196, 86, 255);
    u32 col_green  = dev_rgba(96, 210, 118, 255);
    u32 col_red    = dev_rgba(235, 92, 82, 255);
    u32 col_cyan   = dev_rgba(110, 205, 245, 255);

    clamp_selected_blocker();
    int sub_y = dev_ui_sub_y();
    int act_y = dev_ui_act_y();
    int when_y = act_y + ACT_H + 3;
    int cnt = dev_ui.live_scene.blocker_count;
    bool has_blk = cnt > 0;

    /* Picker row: [<] [1/2 WALL 1] [>] */
    dev_canvas_fill(c, PAD_X, sub_y, 26, SUB_H,
                    (cnt > 1 && dev_ui.hover_ctrl == HOVER_SUB_PREV) ? btn_hot : btn_bg);
    dev_canvas_stroke(c, PAD_X, sub_y, 26, SUB_H, border);
    dev_canvas_text_centered(c, PAD_X, sub_y + 5, 26, "<", cnt > 1 ? txt : txt_dim);

    dev_canvas_fill(c, PAD_X + 28, sub_y, PANEL_W - 2 * PAD_X - 56, SUB_H, header_bg);
    dev_canvas_stroke(c, PAD_X + 28, sub_y, PANEL_W - 2 * PAD_X - 56, SUB_H, border);
    if (has_blk) {
        char buf[36];
        snprintf(buf, sizeof buf, "%d/%d %s", dev_ui.selected_blocker + 1, cnt,
                 dev_ui.live_scene.blockers[dev_ui.selected_blocker].name);
        dev_canvas_text_centered(c, PAD_X + 28, sub_y + 5, PANEL_W - 2 * PAD_X - 56, buf, col_hot);
    } else {
        dev_canvas_text_centered(c, PAD_X + 28, sub_y + 5, PANEL_W - 2 * PAD_X - 56, "NO WALL BLOCKERS", txt_dim);
    }

    dev_canvas_fill(c, PANEL_W - PAD_X - 26, sub_y, 26, SUB_H,
                    (cnt > 1 && dev_ui.hover_ctrl == HOVER_SUB_NEXT) ? btn_hot : btn_bg);
    dev_canvas_stroke(c, PANEL_W - PAD_X - 26, sub_y, 26, SUB_H, border);
    dev_canvas_text_centered(c, PANEL_W - PAD_X - 26, sub_y + 5, 26, ">", cnt > 1 ? txt : txt_dim);

    /* Action row: [+ADD] [DRAW:ON/OFF] [SNAP:H/V] [DEL] */
    bool can_add = cnt < LIGHT_BLOCKERS_MAX;
    dev_canvas_fill(c, BLK_ADD_X, act_y, BLK_ADD_W, ACT_H,
                    (can_add && dev_ui.hover_ctrl == HOVER_BLK_ADD) ? btn_hot : btn_bg);
    dev_canvas_stroke(c, BLK_ADD_X, act_y, BLK_ADD_W, ACT_H, can_add ? col_green : border);
    dev_canvas_text_centered(c, BLK_ADD_X, act_y + 5, BLK_ADD_W, "+ADD", can_add ? col_green : txt_dim);

    dev_canvas_fill(c, BLK_DRAW_X, act_y, BLK_DRAW_W, ACT_H,
                    dev_ui.blocker_draw_mode ? tab_active
                    : (can_add && dev_ui.hover_ctrl == HOVER_BLK_DRAW) ? btn_hot : btn_bg);
    dev_canvas_stroke(c, BLK_DRAW_X, act_y, BLK_DRAW_W, ACT_H,
                      dev_ui.blocker_draw_mode ? col_hot : border);
    dev_canvas_text_centered(c, BLK_DRAW_X, act_y + 5, BLK_DRAW_W,
                             dev_ui.blocker_draw_mode ? "DRAW:ON" : "DRAW WALL",
                             dev_ui.blocker_draw_mode ? col_hot : (can_add ? txt : txt_dim));

    dev_canvas_fill(c, BLK_SNAP_X, act_y, BLK_SNAP_W, ACT_H,
                    dev_ui.blocker_snap_hv ? tab_active
                    : (dev_ui.hover_ctrl == HOVER_BLK_SNAP ? btn_hot : btn_bg));
    dev_canvas_stroke(c, BLK_SNAP_X, act_y, BLK_SNAP_W, ACT_H,
                      dev_ui.blocker_snap_hv ? col_cyan : border);
    dev_canvas_text_centered(c, BLK_SNAP_X, act_y + 5, BLK_SNAP_W,
                             dev_ui.blocker_snap_hv ? "SNAP:H/V" : "SNAP:OFF",
                             dev_ui.blocker_snap_hv ? col_cyan : txt_dim);

    dev_canvas_fill(c, BLK_DEL_X, act_y, BLK_DEL_W, ACT_H,
                    (has_blk && dev_ui.hover_ctrl == HOVER_BLK_DEL) ? btn_hot : btn_bg);
    dev_canvas_stroke(c, BLK_DEL_X, act_y, BLK_DEL_W, ACT_H, border);
    dev_canvas_text_centered(c, BLK_DEL_X, act_y + 5, BLK_DEL_W, "DEL", has_blk ? col_red : txt_dim);

    if (dev_ui_show_state_bar()) {
        const char *cond = has_blk ? dev_ui.live_scene.blockers[dev_ui.selected_blocker].only_when : "";
        char wbuf[40];
        if (!has_blk) {
            snprintf(wbuf, sizeof wbuf, "WHEN: ---");
        } else if (cond[0] == '\0') {
            snprintf(wbuf, sizeof wbuf, "WHEN: ALWAYS");
        } else {
            bool neg = (cond[0] == '!');
            int si = lighting_scene_find_state(&dev_ui.live_scene, neg ? (cond + 1) : cond);
            const char *lbl = si >= 0 ? dev_ui.live_scene.states[si].label : (neg ? (cond + 1) : cond);
            snprintf(wbuf, sizeof wbuf, "WHEN: %s%s", neg ? "NOT " : "", lbl);
        }
        u32 wcol = !has_blk ? txt_dim : cond[0] == '\0' ? txt
                 : dev_ui_only_when_active(cond) ? col_green : col_red;
        dev_canvas_fill(c, PAD_X, when_y, PANEL_W - 2 * PAD_X, WHEN_H,
                        (has_blk && dev_ui.hover_ctrl == HOVER_BLK_WHEN) ? btn_hot : btn_bg);
        dev_canvas_stroke(c, PAD_X, when_y, PANEL_W - 2 * PAD_X, WHEN_H, border);
        dev_canvas_text_centered(c, PAD_X, when_y + 5, PANEL_W - 2 * PAD_X, wbuf, wcol);
    }

    int info_y = dev_ui_sliders_y() + (has_blk ? 38 : 12);
    if (has_blk) {
        const LightBlocker *bl = &dev_ui.live_scene.blockers[dev_ui.selected_blocker];
        char cbuf[44];
        snprintf(cbuf, sizeof cbuf, "P0:(%.0f,%.0f) P1:(%.0f,%.0f)", bl->x0, bl->y0, bl->x1, bl->y1);
        dev_canvas_text(c, PAD_X + 4, info_y, cbuf, col_cyan);
        info_y += 16;
    }
    dev_canvas_text(c, PAD_X + 4, info_y,      "WALL BLOCKERS MASK LOCAL LIGHTS", txt_dim);
    dev_canvas_text(c, PAD_X + 4, info_y + 14, "& VOLUMETRIC SHAFTS BEHIND WALLS.", txt_dim);
    dev_canvas_text(c, PAD_X + 4, info_y + 32, "[DRAW WALL]: DRAG NEW SEGMENT", col_hot);
    dev_canvas_text(c, PAD_X + 4, info_y + 46, "DRAG WHITE ENDS OR WALL BAR", col_green);
    dev_canvas_text(c, PAD_X + 4, info_y + 60, "HOLD R-CLICK WHILE DRAG: SNAP H/V", col_cyan);
}

int dev_ui_blockers_hit_test_panel(float lx, float ly)
{
    int sub_y = dev_ui_sub_y();
    int act_y = dev_ui_act_y();
    int when_y = act_y + ACT_H + 3;

    if (ly >= sub_y && ly < sub_y + SUB_H && dev_ui.live_scene.blocker_count > 1) {
        if (lx >= PAD_X && lx < PAD_X + 26) return HOVER_SUB_PREV;
        if (lx >= PANEL_W - PAD_X - 26 && lx < PANEL_W - PAD_X) return HOVER_SUB_NEXT;
    }
    if (ly >= act_y && ly < act_y + ACT_H) {
        if (lx >= BLK_ADD_X && lx < BLK_ADD_X + BLK_ADD_W) return HOVER_BLK_ADD;
        if (lx >= BLK_DRAW_X && lx < BLK_DRAW_X + BLK_DRAW_W) return HOVER_BLK_DRAW;
        if (lx >= BLK_SNAP_X && lx < BLK_SNAP_X + BLK_SNAP_W) return HOVER_BLK_SNAP;
        if (lx >= BLK_DEL_X && lx < BLK_DEL_X + BLK_DEL_W) return HOVER_BLK_DEL;
    }
    if (dev_ui_show_state_bar() && dev_ui.live_scene.blocker_count > 0 &&
        ly >= when_y && ly < when_y + WHEN_H && lx >= PAD_X && lx < PANEL_W - PAD_X) {
        return HOVER_BLK_WHEN;
    }
    return HOVER_NONE;
}

bool dev_ui_blockers_handle_panel_click(int hover_ctrl)
{
    switch (hover_ctrl) {
    case HOVER_SUB_PREV:
        if (dev_ui.live_scene.blocker_count > 1) {
            dev_ui.selected_blocker = (dev_ui.selected_blocker + dev_ui.live_scene.blocker_count - 1)
                                    % dev_ui.live_scene.blocker_count;
            dev_ui.dirty = true;
        }
        return true;
    case HOVER_SUB_NEXT:
        if (dev_ui.live_scene.blocker_count > 1) {
            dev_ui.selected_blocker = (dev_ui.selected_blocker + 1) % dev_ui.live_scene.blocker_count;
            dev_ui.dirty = true;
        }
        return true;
    case HOVER_BLK_ADD:
        add_default_blocker();
        return true;
    case HOVER_BLK_DRAW:
        if (dev_ui.live_scene.blocker_count < LIGHT_BLOCKERS_MAX) {
            dev_ui.blocker_draw_mode = !dev_ui.blocker_draw_mode;
            if (dev_ui.blocker_draw_mode) {
                dev_ui.guides_on = true;
            }
            dev_ui.dirty = true;
        }
        return true;
    case HOVER_BLK_SNAP:
        dev_ui.blocker_snap_hv = !dev_ui.blocker_snap_hv;
        dev_ui.dirty = true;
        return true;
    case HOVER_BLK_DEL:
        delete_selected_blocker();
        return true;
    case HOVER_BLK_WHEN:
        cycle_selected_blocker_only_when();
        return true;
    default:
        return false;
    }
}

bool dev_ui_blockers_handle_world(const nshvc_input *input, bool pressed, bool down, bool rdown, bool inside_panel)
{
    if (!down) {
        if (dev_ui.blocker_drag_mode != BLK_DRAG_NONE) {
            dev_ui.blocker_drag_mode = BLK_DRAG_NONE;
            dev_ui.blocker_draw_mode = false;
            dev_ui.dirty = true;
        }
        return false;
    }

    float wx = 0.0f, wy = 0.0f, px = 0.0f, py = 0.0f;
    if (!dev_ui_in_editable_scene() || !input->pointer.inside ||
        !dev_ui_pointer_to_world(input->pointer.x, input->pointer.y, &wx, &wy, &px, &py)) {
        return dev_ui.blocker_drag_mode != BLK_DRAG_NONE;
    }

    if (pressed && !inside_panel) {
        /* 1. Draw-new-wall mode: click starts P0, drag places P1 live. */
        if (dev_ui.blocker_draw_mode && dev_ui.live_scene.blocker_count < LIGHT_BLOCKERS_MAX) {
            int idx = dev_ui.live_scene.blocker_count++;
            LightBlocker *bl = &dev_ui.live_scene.blockers[idx];
            memset(bl, 0, sizeof *bl);
            snprintf(bl->name, sizeof bl->name, "WALL %d", idx + 1);
            bl->x0 = floorf(wx + 0.5f);
            bl->y0 = floorf(wy + 0.5f);
            bl->x1 = bl->x0;
            bl->y1 = bl->y0;
            bl->opacity = 1.0f;
            bl->softness = 6.0f;
            dev_ui.selected_blocker = idx;
            dev_ui.blocker_drag_mode = BLK_DRAG_P1;
            dev_ui.guides_on = true;
            dev_ui.dirty = true;
            return true;
        }

        /* 2. Hit-test existing blocker endpoints first, then segment bodies. */
        int best_idx = -1;
        int best_mode = BLK_DRAG_NONE;
        float best_d2 = 9.0f * 9.0f;

        for (int i = 0; i < dev_ui.live_scene.blocker_count; i++) {
            const LightBlocker *bl = &dev_ui.live_scene.blockers[i];
            float p0x, p0y, p1x, p1y;
            if (!dev_ui_world_to_picture(bl->x0, bl->y0, &p0x, &p0y) ||
                !dev_ui_world_to_picture(bl->x1, bl->y1, &p1x, &p1y)) {
                continue;
            }
            float d0 = (px - p0x) * (px - p0x) + (py - p0y) * (py - p0y);
            if (d0 < best_d2) {
                best_d2 = d0;
                best_idx = i;
                best_mode = BLK_DRAG_P0;
            }
            float d1 = (px - p1x) * (px - p1x) + (py - p1y) * (py - p1y);
            if (d1 < best_d2) {
                best_d2 = d1;
                best_idx = i;
                best_mode = BLK_DRAG_P1;
            }
        }
        if (best_idx < 0) {
            best_d2 = 7.0f * 7.0f;
            for (int i = 0; i < dev_ui.live_scene.blocker_count; i++) {
                const LightBlocker *bl = &dev_ui.live_scene.blockers[i];
                float p0x, p0y, p1x, p1y;
                if (!dev_ui_world_to_picture(bl->x0, bl->y0, &p0x, &p0y) ||
                    !dev_ui_world_to_picture(bl->x1, bl->y1, &p1x, &p1y)) {
                    continue;
                }
                float ds = point_to_segment_dist2(px, py, p0x, p0y, p1x, p1y);
                if (ds < best_d2) {
                    best_d2 = ds;
                    best_idx = i;
                    best_mode = BLK_DRAG_MOVE;
                }
            }
        }
        if (best_idx >= 0) {
            dev_ui.selected_blocker = best_idx;
            dev_ui.blocker_drag_mode = best_mode;
            dev_ui.blocker_drag_wx = wx;
            dev_ui.blocker_drag_wy = wy;
            dev_ui.guides_on = true;
            dev_ui.dirty = true;
            return true;
        }
    }

    if (dev_ui.blocker_drag_mode != BLK_DRAG_NONE &&
        dev_ui.selected_blocker >= 0 && dev_ui.selected_blocker < dev_ui.live_scene.blocker_count) {
        LightBlocker *bl = &dev_ui.live_scene.blockers[dev_ui.selected_blocker];
        float rx = floorf(dev_clampf(wx, -512.0f, 4096.0f) + 0.5f);
        float ry = floorf(dev_clampf(wy, -512.0f, 4096.0f) + 0.5f);
        if (dev_ui.blocker_drag_mode == BLK_DRAG_P0) {
            snap_endpoint_hv(bl->x1, bl->y1, &rx, &ry, rdown);
            bl->x0 = rx;
            bl->y0 = ry;
        } else if (dev_ui.blocker_drag_mode == BLK_DRAG_P1) {
            snap_endpoint_hv(bl->x0, bl->y0, &rx, &ry, rdown);
            bl->x1 = rx;
            bl->y1 = ry;
        } else if (dev_ui.blocker_drag_mode == BLK_DRAG_MOVE) {
            float dx = floorf(wx - dev_ui.blocker_drag_wx + 0.5f);
            float dy = floorf(wy - dev_ui.blocker_drag_wy + 0.5f);
            if (fabsf(dx) >= 1.0f || fabsf(dy) >= 1.0f) {
                bl->x0 = dev_clampf(bl->x0 + dx, -512.0f, 4096.0f);
                bl->y0 = dev_clampf(bl->y0 + dy, -512.0f, 4096.0f);
                bl->x1 = dev_clampf(bl->x1 + dx, -512.0f, 4096.0f);
                bl->y1 = dev_clampf(bl->y1 + dy, -512.0f, 4096.0f);
                dev_ui.blocker_drag_wx += dx;
                dev_ui.blocker_drag_wy += dy;
            }
        }
        dev_ui.dirty = true;
        return true;
    }
    return false;
}
