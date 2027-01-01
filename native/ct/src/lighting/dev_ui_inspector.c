/*
 * dev_ui_inspector.c: reusable right-side secondary inspector drawer for the [F9] Lighting Editor.
 *
 * Keeps the main left panel clean and uncluttered while exposing deep fine-tuning
 * controls for volumetric god-ray shafts, beam-attached motes (turbulent swirl & pop-in/out),
 * and scene-wide atmospheric effects (warmth glow, clouds, water glints, dappled canopy).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lighting/dev_ui_internal.h"
#include "nshvc/nshvc.h"

enum {
    INSP_W = 228,
    INSP_H = 266,
    INSP_PAD_X = 8,
    INSP_HDR_H = 22,
    INSP_CLOSE_X = INSP_W - 22,
    INSP_CLOSE_Y = 3,
    INSP_CLOSE_W = 16,
    INSP_CLOSE_H = 16,
    INSP_ROW_H = 17,
    INSP_TRACK_X = 62,
    INSP_TRACK_W = 114,
    INSP_TRACK_H = 6,
    INSP_VAL_X = 182,

    INSP_HOVER_NONE = 0,
    INSP_HOVER_CLOSE = 1,
    INSP_HOVER_KIND_PREV = 2,
    INSP_HOVER_KIND_NEXT = 3
};

#define INSP_OFF_S(field)      offsetof(LightSourceTuning, field), 0, 0
#define INSP_OFF_T(field, bit) offsetof(LightingScene, field), (bit), offsetof(LightingState, field)

static const SliderDef shaft_sliders[] = {
    { "SHAFT",   0.00f, 1.00f, 0.05f, 2, 0, INSP_OFF_S(shaft_strength) },
    { "STREAKS", 0.00f, 1.00f, 0.05f, 2, 4, INSP_OFF_S(shaft_contrast) },
    { "RAYS",    2.00f, 10.0f, 1.00f, 0, 4, INSP_OFF_S(shaft_streaks) }
};

static const SliderDef mote_sliders[] = {
    { "AMOUNT",  0.30f, 12.0f, 0.20f, 1, 0, INSP_OFF_S(particle_rate) },
    { "OPACITY", 0.08f, 1.00f, 0.04f, 2, 0, INSP_OFF_S(particle_alpha) },
    { "SWIRL",   0.00f, 2.50f, 0.05f, 2, 4, INSP_OFF_S(particle_swirl) },
    { "POP/FD",  0.00f, 1.00f, 0.05f, 2, 2, INSP_OFF_S(particle_pulse) }
};

static const SliderDef atmos_sliders[] = {
    { "GLOW",    0.00f, 1.00f, 0.02f, 2, 0, INSP_OFF_T(warmth_lift, LIGHT_MOOD_WARMTH_LIFT) },
    { "CLD SHD", 0.00f, 1.00f, 0.05f, 2, 4, INSP_OFF_T(cloud_shadow, LIGHT_MOOD_CLOUD_SHADOW) },
    { "WTR SHM", 0.00f, 1.00f, 0.05f, 2, 4, INSP_OFF_T(water_shimmer, LIGHT_MOOD_WATER_SHIMMER) },
    { "CANOPY",  0.00f, 1.00f, 0.05f, 2, 2, INSP_OFF_T(canopy_dapple, LIGHT_MOOD_CANOPY_DAPPLE) }
};

static const int mote_kind_cycle[] = {
    PARTICLE_DUST, PARTICLE_GLIMMER, PARTICLE_EMBERS, PARTICLE_SPORES, PARTICLE_SPARKS
};

static nshvc_image insp_img;
static u32 insp_pixels[INSP_W * INSP_H];
static bool insp_shown;

typedef struct InspSliderSlot {
    const SliderDef *def;
    int y;
    bool is_source;
} InspSliderSlot;

static bool inspector_visible_now(void)
{
    if (!dev_ui.open || dev_ui.quick_hidden || dev_ui.inspector_kind == INSP_NONE) {
        return false;
    }
    if (dev_ui.inspector_kind == INSP_LIGHT_BEAM) {
        return dev_ui.current_tab == TAB_LIGHT && dev_ui.live_scene.source_count > 0;
    }
    if (dev_ui.inspector_kind == INSP_SCENE_ATMOS) {
        return dev_ui.current_tab == TAB_SCENE;
    }
    return false;
}

static void inspector_rect_window(float left_x, float left_y, float scale, float *out_x, float *out_y)
{
    nshvc_display d = nshvc_display_info();
    int win_w = d.width;
    if (win_w <= 0) {
        const char *rs = getenv("RR_SIZE");
        int rw = 0, rh = 0;
        if (rs != NULL && sscanf(rs, "%dx%d", &rw, &rh) == 2 && rw > 0) {
            win_w = rw;
        }
    }
    float w = (float)INSP_W * scale;
    float x = (float)win_w - 12.0f - w;
    float min_x = left_x + (float)PANEL_W * scale + 8.0f;
    if (x < min_x) {
        x = min_x;
    }
    *out_x = x;
    *out_y = left_y;
}

static int selected_src_idx(void)
{
    if (dev_ui.live_scene.source_count <= 0) {
        return -1;
    }
    return (dev_ui.selected_source >= 0 && dev_ui.selected_source < dev_ui.live_scene.source_count)
         ? dev_ui.selected_source : 0;
}

static int collect_inspector_slots(InspSliderSlot *out_slots, int max_slots,
                                   int *out_kind_y, int *out_shaft_hdr_y, int *out_mote_hdr_y)
{
    int n = 0;
    if (out_kind_y) *out_kind_y = -1;
    if (out_shaft_hdr_y) *out_shaft_hdr_y = -1;
    if (out_mote_hdr_y) *out_mote_hdr_y = -1;

    if (dev_ui.inspector_kind == INSP_LIGHT_BEAM) {
        int src = selected_src_idx();
        if (src < 0) {
            return 0;
        }
        const LightSourceTuning *s = &dev_ui.live_scene.sources[src];
        int y = INSP_HDR_H + 22;
        if (out_shaft_hdr_y) *out_shaft_hdr_y = y;
        y += 14;
        if (s->shape != NSHVC_LIGHT_POINT) {
            for (int i = 0; i < (int)(sizeof shaft_sliders / sizeof shaft_sliders[0]) && n < max_slots; i++) {
                out_slots[n++] = (InspSliderSlot){ &shaft_sliders[i], y, true };
                y += INSP_ROW_H;
            }
            y += 6;
        } else {
            y += 22;
        }
        if (out_mote_hdr_y) *out_mote_hdr_y = y;
        y += 14;
        if (out_kind_y) *out_kind_y = y;
        y += 20;
        if (s->has_particles) {
            for (int i = 0; i < (int)(sizeof mote_sliders / sizeof mote_sliders[0]) && n < max_slots; i++) {
                out_slots[n++] = (InspSliderSlot){ &mote_sliders[i], y, true };
                y += INSP_ROW_H;
            }
        }
    } else if (dev_ui.inspector_kind == INSP_SCENE_ATMOS) {
        int y = INSP_HDR_H + 24;
        for (int i = 0; i < (int)(sizeof atmos_sliders / sizeof atmos_sliders[0]) && n < max_slots; i++) {
            out_slots[n++] = (InspSliderSlot){ &atmos_sliders[i], y, false };
            y += INSP_ROW_H + 2;
        }
    }
    return n;
}

static float slot_get(const InspSliderSlot *slot)
{
    const SliderDef *s = slot->def;
    if (slot->is_source) {
        int src = selected_src_idx();
        if (src < 0) return s->min_v;
        return *(const float *)((const u8 *)&dev_ui.live_scene.sources[src] + s->offset);
    }
    int esi = dev_ui_editing_state_index();
    if (esi >= 0 && s->mood_bit != 0 && (dev_ui.live_scene.states[esi].mood_mask & s->mood_bit) != 0) {
        return *(const float *)((const u8 *)&dev_ui.live_scene.states[esi] + s->state_offset);
    }
    return *(const float *)((const u8 *)&dev_ui.live_scene + s->offset);
}

static float slot_get_saved(const InspSliderSlot *slot, bool *out_has_base)
{
    const SliderDef *s = slot->def;
    if (out_has_base) *out_has_base = true;
    if (slot->is_source) {
        int src = selected_src_idx();
        if (src < 0) {
            if (out_has_base) *out_has_base = false;
            return s->min_v;
        }
        int saved_idx = lighting_scene_find_source(&dev_ui.saved_scene, dev_ui.live_scene.sources[src].name);
        if (saved_idx >= 0) {
            return *(const float *)((const u8 *)&dev_ui.saved_scene.sources[saved_idx] + s->offset);
        }
        return *(const float *)((const u8 *)&dev_ui.source_baselines[src] + s->offset);
    }
    int esi = dev_ui_editing_state_index();
    if (esi >= 0 && s->mood_bit != 0) {
        int saved_esi = lighting_scene_find_state(&dev_ui.saved_scene, dev_ui.live_scene.states[esi].id);
        if (saved_esi >= 0 && (dev_ui.saved_scene.states[saved_esi].mood_mask & s->mood_bit) != 0) {
            return *(const float *)((const u8 *)&dev_ui.saved_scene.states[saved_esi] + s->state_offset);
        }
    }
    return *(const float *)((const u8 *)&dev_ui.saved_scene + s->offset);
}

static void slot_set(const InspSliderSlot *slot, float val)
{
    const SliderDef *s = slot->def;
    if (slot->is_source) {
        int src = selected_src_idx();
        if (src < 0) return;
        LightSourceTuning *st = &dev_ui.live_scene.sources[src];
        *(float *)((u8 *)st + s->offset) = val;
        lighting_source_detach_if_modified(st);
        return;
    }
    int esi = dev_ui_editing_state_index();
    if (esi >= 0 && s->mood_bit != 0) {
        LightingState *st = &dev_ui.live_scene.states[esi];
        if ((st->mood_mask & s->mood_bit) == 0) {
            *(float *)((u8 *)st + s->state_offset) = *(const float *)((const u8 *)&dev_ui.live_scene + s->offset);
            st->mood_mask |= s->mood_bit;
        }
        *(float *)((u8 *)st + s->state_offset) = val;
        return;
    }
    *(float *)((u8 *)&dev_ui.live_scene + s->offset) = val;
}

static void cycle_attached_particle_kind(int delta)
{
    int src = selected_src_idx();
    if (src < 0) return;
    LightSourceTuning *s = &dev_ui.live_scene.sources[src];
    int total = (int)(sizeof mote_kind_cycle / sizeof mote_kind_cycle[0]);
    /* Index 0 = OFF, 1..total = mote_kind_cycle[0..total-1] */
    int cur = 0;
    if (s->has_particles) {
        for (int i = 0; i < total; i++) {
            if (s->particle_kind == mote_kind_cycle[i]) {
                cur = i + 1;
                break;
            }
        }
    }
    int next = (cur + delta + (total + 1)) % (total + 1);
    if (next == 0) {
        s->has_particles = false;
        s->particle_rate = 0.0f;
        s->particle_alpha = 0.0f;
    } else {
        s->has_particles = true;
        s->particle_kind = mote_kind_cycle[next - 1];
        if (s->particle_rate < 0.3f) s->particle_rate = 2.4f;
        if (s->particle_alpha < 0.08f) s->particle_alpha = 0.72f;
        if (s->particle_swirl <= 0.0f) s->particle_swirl = 1.00f;
        if (s->particle_pulse <= 0.0f) s->particle_pulse = 0.75f;
    }
    lighting_source_detach_if_modified(s);
    dev_ui.inspector_active_slider = -1;
    dev_ui.dirty = true;
}

static const char *mote_kind_label(const LightSourceTuning *s)
{
    if (!s->has_particles) return "KIND: OFF";
    switch (s->particle_kind) {
    case PARTICLE_DUST:    return "KIND: DUST MOTES";
    case PARTICLE_GLIMMER: return "KIND: GLIMMER";
    case PARTICLE_EMBERS:  return "KIND: EMBERS";
    case PARTICLE_SPORES:  return "KIND: SPORES";
    case PARTICLE_SPARKS:  return "KIND: SPARKS";
    default:               return "KIND: DUST MOTES";
    }
}

void dev_ui_inspector_toggle(int kind)
{
    if (dev_ui.inspector_kind == kind) {
        dev_ui.inspector_kind = INSP_NONE;
    } else {
        dev_ui.inspector_kind = kind;
    }
    dev_ui.inspector_active_slider = -1;
    dev_ui.inspector_hover_slider = -1;
    dev_ui.inspector_hover_ctrl = INSP_HOVER_NONE;
    dev_ui.dirty = true;
}

void dev_ui_inspector_sync_tab(int tab)
{
    if (dev_ui.inspector_kind == INSP_NONE) {
        return;
    }
    if (tab == TAB_LIGHT) {
        dev_ui.inspector_kind = INSP_LIGHT_BEAM;
    } else if (tab == TAB_SCENE) {
        dev_ui.inspector_kind = INSP_SCENE_ATMOS;
    } else {
        dev_ui.inspector_kind = INSP_NONE;
    }
    dev_ui.inspector_active_slider = -1;
    dev_ui.inspector_hover_slider = -1;
    dev_ui.inspector_hover_ctrl = INSP_HOVER_NONE;
    dev_ui.dirty = true;
}

bool dev_ui_inspector_handle_input(const nshvc_input *input, float left_x, float left_y, float scale,
                                   bool pressed, bool down, bool rpressed)
{
    if (!inspector_visible_now()) {
        dev_ui.inspector_active_slider = -1;
        dev_ui.inspector_hover_slider = -1;
        dev_ui.inspector_hover_ctrl = INSP_HOVER_NONE;
        return false;
    }

    float ix, iy;
    inspector_rect_window(left_x, left_y, scale, &ix, &iy);
    float lx = (input->pointer.x - ix) / scale;
    float ly = (input->pointer.y - iy) / scale;
    bool inside = input->pointer.inside && lx >= 0.0f && lx < (float)INSP_W && ly >= 0.0f && ly < (float)INSP_H;

    InspSliderSlot slots[10];
    int kind_y = -1;
    int scount = collect_inspector_slots(slots, 10, &kind_y, NULL, NULL);

    int new_ctrl = INSP_HOVER_NONE;
    int new_slider = -1;
    if (inside) {
        if (lx >= INSP_CLOSE_X && lx < INSP_CLOSE_X + INSP_CLOSE_W &&
            ly >= INSP_CLOSE_Y && ly < INSP_CLOSE_Y + INSP_CLOSE_H) {
            new_ctrl = INSP_HOVER_CLOSE;
        } else if (kind_y >= 0 && ly >= kind_y && ly < kind_y + 16) {
            if (lx >= INSP_PAD_X && lx < INSP_PAD_X + 24) {
                new_ctrl = INSP_HOVER_KIND_PREV;
            } else if (lx >= INSP_W - INSP_PAD_X - 24 && lx < INSP_W - INSP_PAD_X) {
                new_ctrl = INSP_HOVER_KIND_NEXT;
            }
        } else {
            for (int i = 0; i < scount; i++) {
                if (ly >= slots[i].y && ly < slots[i].y + INSP_ROW_H) {
                    new_slider = i;
                    break;
                }
            }
        }
    }

    if (new_ctrl != dev_ui.inspector_hover_ctrl || new_slider != dev_ui.inspector_hover_slider) {
        dev_ui.inspector_hover_ctrl = new_ctrl;
        dev_ui.inspector_hover_slider = new_slider;
        dev_ui.dirty = true;
    }

    if (pressed && inside) {
        if (new_ctrl == INSP_HOVER_CLOSE) {
            dev_ui.inspector_kind = INSP_NONE;
            dev_ui.inspector_active_slider = -1;
            dev_ui.dirty = true;
            return true;
        }
        if (new_ctrl == INSP_HOVER_KIND_PREV) {
            cycle_attached_particle_kind(-1);
            return true;
        }
        if (new_ctrl == INSP_HOVER_KIND_NEXT) {
            cycle_attached_particle_kind(1);
            return true;
        }
        if (new_slider >= 0 && new_slider < scount) {
            dev_ui.inspector_active_slider = new_slider;
            dev_ui.dirty = true;
        }
    }

    if (rpressed && inside && new_slider >= 0 && new_slider < scount) {
        bool has_base = false;
        float bval = slot_get_saved(&slots[new_slider], &has_base);
        if (has_base) {
            slot_set(&slots[new_slider], bval);
            dev_ui.dirty = true;
        }
        return true;
    }

    if (dev_ui.inspector_active_slider >= 0) {
        if (!down || dev_ui.inspector_active_slider >= scount) {
            dev_ui.inspector_active_slider = -1;
            dev_ui.dirty = true;
        } else {
            const SliderDef *s = slots[dev_ui.inspector_active_slider].def;
            float frac = dev_clampf((lx - (float)INSP_TRACK_X) / (float)INSP_TRACK_W, 0.0f, 1.0f);
            float val = s->min_v + frac * (s->max_v - s->min_v);
            if (s->step > 0.0f) {
                val = roundf(val / s->step) * s->step;
            }
            val = dev_clampf(val, s->min_v, s->max_v);
            if (fabsf(val - slot_get(&slots[dev_ui.inspector_active_slider])) > 1e-4f) {
                slot_set(&slots[dev_ui.inspector_active_slider], val);
                dev_ui.dirty = true;
            }
            return true;
        }
    }

    return inside;
}

static void render_inspector_canvas(DevCanvas *c)
{
    u32 bg         = dev_rgba(16, 20, 30, 238);
    u32 header_bg  = dev_rgba(24, 30, 44, 248);
    u32 border     = dev_rgba(62, 74, 98, 255);
    u32 btn_bg     = dev_rgba(32, 40, 58, 255);
    u32 btn_hot    = dev_rgba(52, 66, 94, 255);
    u32 txt        = dev_rgba(235, 242, 255, 255);
    u32 txt_dim    = dev_rgba(154, 168, 194, 255);
    u32 track_bg   = dev_rgba(34, 42, 60, 255);
    u32 track_fill = dev_rgba(246, 160, 56, 255);
    u32 track_hot  = dev_rgba(255, 196, 86, 255);
    u32 track_cyan = dev_rgba(110, 205, 245, 255);
    u32 track_grn  = dev_rgba(96, 210, 118, 255);
    u32 track_red  = dev_rgba(235, 92, 82, 255);
    u32 knob_col   = dev_rgba(255, 248, 230, 255);

    dev_canvas_fill(c, 0, 0, c->w, c->h, bg);
    dev_canvas_stroke(c, 0, 0, c->w, c->h, border);
    dev_canvas_fill(c, 1, 1, c->w - 2, INSP_HDR_H - 1, header_bg);
    dev_canvas_fill(c, 1, INSP_HDR_H, c->w - 2, 1, border);

    const char *title = (dev_ui.inspector_kind == INSP_LIGHT_BEAM) ? "BEAM & MOTES" : "SCENE ATMOS";
    dev_canvas_text(c, INSP_PAD_X, 7, title, track_hot);

    /* Close [X] button */
    dev_canvas_fill(c, INSP_CLOSE_X, INSP_CLOSE_Y, INSP_CLOSE_W, INSP_CLOSE_H,
                    dev_ui.inspector_hover_ctrl == INSP_HOVER_CLOSE ? btn_hot : btn_bg);
    dev_canvas_stroke(c, INSP_CLOSE_X, INSP_CLOSE_Y, INSP_CLOSE_W, INSP_CLOSE_H, border);
    dev_canvas_text_centered(c, INSP_CLOSE_X, INSP_CLOSE_Y + 4, INSP_CLOSE_W, "X", track_red);

    InspSliderSlot slots[10];
    int kind_y = -1, shaft_hdr_y = -1, mote_hdr_y = -1;
    int scount = collect_inspector_slots(slots, 10, &kind_y, &shaft_hdr_y, &mote_hdr_y);

    if (dev_ui.inspector_kind == INSP_LIGHT_BEAM) {
        int src = selected_src_idx();
        if (src >= 0) {
            const LightSourceTuning *s = &dev_ui.live_scene.sources[src];
            char sub[36];
            snprintf(sub, sizeof sub, "SRC: %.24s", s->name);
            dev_canvas_text(c, INSP_PAD_X, INSP_HDR_H + 6, sub, track_cyan);

            if (shaft_hdr_y >= 0) {
                dev_canvas_text(c, INSP_PAD_X, shaft_hdr_y + 2, "VOLUMETRIC SHAFT", txt);
                dev_canvas_fill(c, INSP_PAD_X, shaft_hdr_y + 11, INSP_W - 2 * INSP_PAD_X, 1, border);
                if (s->shape == NSHVC_LIGHT_POINT) {
                    dev_canvas_text(c, INSP_PAD_X, shaft_hdr_y + 17, "SPOT / AREA LIGHTS ONLY", txt_dim);
                }
            }
            if (mote_hdr_y >= 0) {
                dev_canvas_text(c, INSP_PAD_X, mote_hdr_y + 2, "BEAM PARTICLES", txt);
                dev_canvas_fill(c, INSP_PAD_X, mote_hdr_y + 11, INSP_W - 2 * INSP_PAD_X, 1, border);
            }
            if (kind_y >= 0) {
                dev_canvas_fill(c, INSP_PAD_X, kind_y, 24, 16,
                                dev_ui.inspector_hover_ctrl == INSP_HOVER_KIND_PREV ? btn_hot : btn_bg);
                dev_canvas_stroke(c, INSP_PAD_X, kind_y, 24, 16, border);
                dev_canvas_text_centered(c, INSP_PAD_X, kind_y + 5, 24, "<", txt);

                dev_canvas_fill(c, INSP_PAD_X + 26, kind_y, INSP_W - 2 * INSP_PAD_X - 52, 16, header_bg);
                dev_canvas_stroke(c, INSP_PAD_X + 26, kind_y, INSP_W - 2 * INSP_PAD_X - 52, 16,
                                  s->has_particles ? track_hot : border);
                dev_canvas_text_centered(c, INSP_PAD_X + 26, kind_y + 5, INSP_W - 2 * INSP_PAD_X - 52,
                                         mote_kind_label(s), s->has_particles ? track_hot : txt_dim);

                dev_canvas_fill(c, INSP_W - INSP_PAD_X - 24, kind_y, 24, 16,
                                dev_ui.inspector_hover_ctrl == INSP_HOVER_KIND_NEXT ? btn_hot : btn_bg);
                dev_canvas_stroke(c, INSP_W - INSP_PAD_X - 24, kind_y, 24, 16, border);
                dev_canvas_text_centered(c, INSP_W - INSP_PAD_X - 24, kind_y + 5, 24, ">", txt);

                if (!s->has_particles) {
                    dev_canvas_text(c, INSP_PAD_X, kind_y + 24, "CLICK < OR > TO ATTACH", txt_dim);
                    dev_canvas_text(c, INSP_PAD_X, kind_y + 38, "BEAM MOTES OR GLIMMERS.", txt_dim);
                }
            }
        }
    } else if (dev_ui.inspector_kind == INSP_SCENE_ATMOS) {
        dev_canvas_text(c, INSP_PAD_X, INSP_HDR_H + 8, "ATMOSPHERE & CANOPY", txt);
        dev_canvas_fill(c, INSP_PAD_X, INSP_HDR_H + 17, INSP_W - 2 * INSP_PAD_X, 1, border);
        dev_canvas_text(c, INSP_PAD_X, 140, "GLOW: WARM HALO LIFT", txt_dim);
        dev_canvas_text(c, INSP_PAD_X, 154, "CLD SHD: DRIFTING CLOUDS", txt_dim);
        dev_canvas_text(c, INSP_PAD_X, 168, "WTR SHM: WATER GLINTS", txt_dim);
        dev_canvas_text(c, INSP_PAD_X, 182, "CANOPY: DAPPLED KOMOREBI", track_grn);
        dev_canvas_text(c, INSP_PAD_X, 206, "ALL 4 SUPPORT [[STATES]]", track_cyan);
    }

    /* Render inspector sliders */
    for (int i = 0; i < scount; i++) {
        const SliderDef *s = slots[i].def;
        int ry = slots[i].y;
        bool hot = (i == dev_ui.inspector_active_slider || i == dev_ui.inspector_hover_slider);
        bool st_ovr = !slots[i].is_source && dev_ui_slider_is_state_overridden(s);
        float val = slot_get(&slots[i]);
        float frac = dev_clampf((val - s->min_v) / (s->max_v - s->min_v), 0.0f, 1.0f);

        if (hot) {
            dev_canvas_fill(c, INSP_PAD_X - 2, ry - 1, INSP_W - 2 * INSP_PAD_X + 4, INSP_ROW_H - 1,
                            dev_rgba(30, 38, 56, 200));
        }
        dev_canvas_text(c, INSP_PAD_X, ry + 3, s->label, hot ? txt : st_ovr ? track_hot : txt_dim);

        int ty = ry + 4;
        dev_canvas_fill(c, INSP_TRACK_X, ty, INSP_TRACK_W, INSP_TRACK_H, track_bg);
        int fill_w = (int)roundf(frac * (float)INSP_TRACK_W);
        u32 bar_col = hot ? track_hot : track_fill;
        if (s->color_tag == 2) bar_col = track_grn;
        else if (s->color_tag == 4) bar_col = hot ? dev_rgba(142, 224, 255, 255) : track_cyan;
        dev_canvas_fill(c, INSP_TRACK_X, ty, fill_w, INSP_TRACK_H, bar_col);

        bool has_base = false;
        float bval = slot_get_saved(&slots[i], &has_base);
        bool modified = false;
        if (has_base) {
            float bfrac = dev_clampf((bval - s->min_v) / (s->max_v - s->min_v), 0.0f, 1.0f);
            int bx = INSP_TRACK_X + (int)roundf(bfrac * (float)INSP_TRACK_W);
            modified = fabsf(val - bval) > s->step * 0.12f;
            dev_canvas_fill(c, bx - 1, ty - 2, 2, INSP_TRACK_H + 4,
                            modified ? dev_rgba(255, 224, 120, 255) : dev_rgba(210, 224, 245, 220));
        }
        dev_canvas_fill(c, INSP_TRACK_X + fill_w - 2, ty - 2, 4, INSP_TRACK_H + 4, knob_col);

        char vbuf[16];
        if (s->decimals == 0)      snprintf(vbuf, sizeof vbuf, "%3.0f", val);
        else if (s->decimals == 1) snprintf(vbuf, sizeof vbuf, "%4.1f", val);
        else                       snprintf(vbuf, sizeof vbuf, "%.2f", val);
        dev_canvas_text(c, INSP_VAL_X, ry + 3, vbuf, modified ? track_hot : txt);
    }

    /* Footer hint */
    dev_canvas_fill(c, INSP_PAD_X, INSP_H - 22, INSP_W - 2 * INSP_PAD_X, 1, border);
    dev_canvas_text(c, INSP_PAD_X, INSP_H - 14, "R-CLICK SLIDER: RESET", txt_dim);
}

void dev_ui_inspector_draw(float left_x, float left_y, float scale)
{
    if (!inspector_visible_now()) {
        dev_ui_inspector_hide();
        return;
    }
    if (insp_img.id == 0) {
        insp_img = nshvc_image_create(INSP_W, INSP_H, NSHVC_IMAGE_RGBA);
    }
    DevCanvas canvas = { insp_pixels, INSP_W, INSP_H };
    render_inspector_canvas(&canvas);
    nshvc_image_write(insp_img, insp_pixels);

    float ix, iy;
    inspector_rect_window(left_x, left_y, scale, &ix, &iy);
    float w = (float)INSP_W * scale;
    float h = (float)INSP_H * scale;
    float corners[6] = { ix, iy, ix + w, iy, ix, iy + h };
    nshvc_overlay_set(DEV_INSPECTOR_OVERLAY_ID, insp_img, corners, 1.0f);
    insp_shown = true;
}

void dev_ui_inspector_hide(void)
{
    if (insp_shown) {
        nshvc_overlay_set(DEV_INSPECTOR_OVERLAY_ID, (nshvc_image){ 0 }, NULL, 0.0f);
        insp_shown = false;
    }
}
