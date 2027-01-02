/*
 * dev_ui_inspector.c: reusable right-side secondary inspector drawer for the [F9] Lighting Editor.
 *
 * Keeps the main left panel clean and uncluttered while exposing deep fine-tuning
 * controls in a tabbed [SHAFT] | [MOTES] drawer (carved-occlusion profiles, penumbra blur,
 * floor/sprite gobos, motion modes, UV controls, and beam-attached particles) plus
 * scene-wide atmospheric effects (warmth glow, clouds, water glints, dappled canopy).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lighting/dev_ui_internal.h"
#include "nshvc/nshvc.h"

enum {
    INSP_W = 228,
    INSP_H = 290,
    INSP_PAD_X = 8,
    INSP_HDR_H = 22,
    INSP_CLOSE_X = INSP_W - 22,
    INSP_CLOSE_Y = 3,
    INSP_CLOSE_W = 16,
    INSP_CLOSE_H = 16,
    INSP_TAB_Y = 42,
    INSP_TAB_H = 16,
    INSP_TAB_W = 68,
    INSP_TAB_GOBO_X = INSP_PAD_X + INSP_TAB_W + 4,
    INSP_TAB_MOTES_X = INSP_TAB_GOBO_X + INSP_TAB_W + 4,
    INSP_ROW_H = 17,
    INSP_TRACK_X = 62,
    INSP_TRACK_W = 114,
    INSP_TRACK_H = 6,
    INSP_VAL_X = 182,

    INSP_HOVER_NONE = 0,
    INSP_HOVER_CLOSE = 1,
    INSP_HOVER_KIND_PREV = 2,
    INSP_HOVER_KIND_NEXT = 3,
    INSP_HOVER_TAB_SHAFT = 4,
    INSP_HOVER_TAB_GOBO = 5,
    INSP_HOVER_TAB_MOTES = 6,
    INSP_HOVER_PROF_PREV = 7,
    INSP_HOVER_PROF_NEXT = 8,
    INSP_HOVER_MOT_PREV = 9,
    INSP_HOVER_MOT_NEXT = 10,
    INSP_HOVER_SEC_PREV = 11,
    INSP_HOVER_SEC_NEXT = 12,
    INSP_HOVER_MIRROR = 13,
    INSP_HOVER_GOBO_PREV = 14,
    INSP_HOVER_GOBO_NEXT = 15
};

#define INSP_OFF_S(field)      offsetof(LightSourceTuning, field), 0, 0
#define INSP_OFF_T(field, bit) offsetof(LightingScene, field), (bit), offsetof(LightingState, field)

static const SliderDef shaft_core_sliders[] = {
    { "SHAFT",   0.00f, 1.00f, 0.05f, 2, 0, INSP_OFF_S(shaft_strength) },
    { "CNTRST",  0.00f, 1.00f, 0.05f, 2, 4, INSP_OFF_S(shaft_contrast) },
    { "BLUR",    0.00f, 1.00f, 0.05f, 2, 4, INSP_OFF_S(shaft_blur) },
    { "GOBO",    0.00f, 1.00f, 0.05f, 2, 0, INSP_OFF_S(shaft_gobo) }
};

static const SliderDef shaft_rays_slider = {
    "RAYS",    2.00f, 10.0f, 1.00f, 0, 4, INSP_OFF_S(shaft_streaks)
};

static const SliderDef shaft_uv_sliders[] = {
    { "SCALE",   0.25f, 4.00f, 0.05f, 2, 4, INSP_OFF_S(shaft_uv_scale) },
    { "OFFSET",  0.00f, 1.00f, 0.02f, 2, 4, INSP_OFF_S(shaft_uv_offset) }
};

static const SliderDef gobo_sliders[] = {
    { "STR",     0.00f, 1.00f, 0.05f, 2, 0, INSP_OFF_S(shaft_gobo) },
    { "START",   0.00f, 0.95f, 0.01f, 2, 4, INSP_OFF_S(gobo_start) },
    { "END",     0.05f, 1.00f, 0.01f, 2, 4, INSP_OFF_S(gobo_end) },
    { "SHIFT X", -80.0f, 80.0f, 1.0f, 0, 2, INSP_OFF_S(gobo_offset_x) },
    { "WIDTH",   0.25f, 3.00f, 0.02f, 2, 4, INSP_OFF_S(gobo_width) },
    { "ANGLE",   -60.0f, 60.0f, 1.0f, 0, 0, INSP_OFF_S(gobo_angle) }
};

static const SliderDef gobo_cutoff_slider = {
    "CUTOFF",    0.00f, 0.85f, 0.02f, 2, 4, INSP_OFF_S(gobo_capture_threshold)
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

typedef struct InspLayout {
    int tab_y;
    int prof_y;
    int mot_y;
    int sec_y;
    int mirror_y;
    int gobo_y;
    int kind_y;
    int mote_hdr_y;
} InspLayout;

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

static const char *motion_short_label(int m)
{
    switch (m) {
    case NSHVC_SHAFT_MOTION_NONE:          return "STATIC";
    case NSHVC_SHAFT_MOTION_DUAL_SWAY:     return "DUAL SWAY";
    case NSHVC_SHAFT_MOTION_OVERLAY_DRIFT: return "OVL DRIFT";
    case NSHVC_SHAFT_MOTION_SWELL:         return "SWELL";
    default:                               return "STATIC";
    }
}

static int collect_inspector_layout(InspSliderSlot *out_slots, int max_slots, InspLayout *lay)
{
    int n = 0;
    memset(lay, 0, sizeof *lay);
    lay->tab_y = -1;
    lay->prof_y = -1;
    lay->mot_y = -1;
    lay->sec_y = -1;
    lay->mirror_y = -1;
    lay->gobo_y = -1;
    lay->kind_y = -1;
    lay->mote_hdr_y = -1;

    if (dev_ui.inspector_kind == INSP_LIGHT_BEAM) {
        int src = selected_src_idx();
        if (src < 0) {
            return 0;
        }
        const LightSourceTuning *s = &dev_ui.live_scene.sources[src];
        lay->tab_y = INSP_TAB_Y;

        if (dev_ui.inspector_beam_tab == 0) {
            if (s->shape != NSHVC_LIGHT_POINT) {
                uint8_t prof = 0, sec = 0, eff_mot = 0;
                lighting_config_resolve_shaft(s, &prof, &sec, &eff_mot);
                (void)sec;
                int y = INSP_TAB_Y + INSP_TAB_H + 6;
                lay->prof_y = y; y += 19;
                lay->mot_y = y;  y += 19;
                bool show_sec = (prof > 0) &&
                                (eff_mot == NSHVC_SHAFT_MOTION_DUAL_SWAY ||
                                 eff_mot == NSHVC_SHAFT_MOTION_OVERLAY_DRIFT);
                if (show_sec) {
                    lay->sec_y = y;
                    y += 19;
                }
                y += 2;
                for (int i = 0; i < (int)(sizeof shaft_core_sliders / sizeof shaft_core_sliders[0]) && n < max_slots; i++) {
                    out_slots[n++] = (InspSliderSlot){ &shaft_core_sliders[i], y, true };
                    y += INSP_ROW_H;
                }
                if (prof == 0) {
                    if (n < max_slots) {
                        out_slots[n++] = (InspSliderSlot){ &shaft_rays_slider, y, true };
                    }
                } else {
                    for (int i = 0; i < (int)(sizeof shaft_uv_sliders / sizeof shaft_uv_sliders[0]) && n < max_slots; i++) {
                        out_slots[n++] = (InspSliderSlot){ &shaft_uv_sliders[i], y, true };
                        y += INSP_ROW_H;
                    }
                    lay->mirror_y = y + 3;
                }
            }
        } else if (dev_ui.inspector_beam_tab == 1) {
            if (s->shape != NSHVC_LIGHT_POINT) {
                int y = INSP_TAB_Y + INSP_TAB_H + 6;
                lay->gobo_y = y;
                y += 20;
                for (int i = 0; i < (int)(sizeof gobo_sliders / sizeof gobo_sliders[0]) && n < max_slots; i++) {
                    out_slots[n++] = (InspSliderSlot){ &gobo_sliders[i], y, true };
                    y += INSP_ROW_H;
                }
                if (s->gobo_capture_w >= 2.0f && s->gobo_capture_h >= 2.0f && n < max_slots) {
                    out_slots[n++] = (InspSliderSlot){ &gobo_cutoff_slider, y, true };
                }
            }
        } else {
            int y = INSP_TAB_Y + INSP_TAB_H + 8;
            lay->mote_hdr_y = y;
            y += 14;
            lay->kind_y = y;
            y += 22;
            if (s->has_particles) {
                for (int i = 0; i < (int)(sizeof mote_sliders / sizeof mote_sliders[0]) && n < max_slots; i++) {
                    out_slots[n++] = (InspSliderSlot){ &mote_sliders[i], y, true };
                    y += INSP_ROW_H;
                }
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
        if (s->offset == offsetof(LightSourceTuning, gobo_start) && st->gobo_end < st->gobo_start + 0.05f) {
            st->gobo_end = dev_clampf(st->gobo_start + 0.05f, 0.05f, 1.0f);
        } else if (s->offset == offsetof(LightSourceTuning, gobo_end) && st->gobo_start > st->gobo_end - 0.05f) {
            st->gobo_start = dev_clampf(st->gobo_end - 0.05f, 0.0f, 0.95f);
        }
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

static void cycle_shaft_profile(int delta, bool secondary)
{
    int src = selected_src_idx();
    if (src < 0) return;
    int count = lighting_config_shaft_profile_count();
    if (count <= 0) return;
    LightSourceTuning *s = &dev_ui.live_scene.sources[src];
    if (!secondary) {
        int cur = lighting_config_find_shaft_profile(s->shaft_profile);
        int next = (cur + delta + count) % count;
        const ShaftProfileDef *pd = lighting_config_shaft_profile_at(next);
        snprintf(s->shaft_profile, sizeof s->shaft_profile, "%s", pd->id);
    } else {
        /* 0 = AUTO (empty), 1..count-1 = explicit profile slot */
        int total = count;
        int cur = s->shaft_secondary[0] == '\0' ? 0 : lighting_config_find_shaft_profile(s->shaft_secondary);
        int next = (cur + delta + total) % total;
        if (next == 0) {
            s->shaft_secondary[0] = '\0';
        } else {
            const ShaftProfileDef *pd = lighting_config_shaft_profile_at(next);
            snprintf(s->shaft_secondary, sizeof s->shaft_secondary, "%s", pd->id);
        }
    }
    lighting_source_detach_if_modified(s);
    dev_ui.inspector_active_slider = -1;
    dev_ui.dirty = true;
}

static void cycle_shaft_motion(int delta)
{
    int src = selected_src_idx();
    if (src < 0) return;
    LightSourceTuning *s = &dev_ui.live_scene.sources[src];
    /* -1 (AUTO), 0 (STATIC), 1 (DUAL_SWAY), 2 (OVERLAY_DRIFT), 3 (SWELL) */
    int idx = s->shaft_motion + 1;
    if (idx < 0 || idx > 4) idx = 0;
    idx = (idx + delta + 5) % 5;
    s->shaft_motion = idx - 1;
    lighting_source_detach_if_modified(s);
    dev_ui.inspector_active_slider = -1;
    dev_ui.dirty = true;
}

static void cycle_gobo_profile(int delta)
{
    int src = selected_src_idx();
    if (src < 0) return;
    LightSourceTuning *s = &dev_ui.live_scene.sources[src];
    if (s->gobo_capture_w >= 2.0f && s->gobo_capture_h >= 2.0f) {
        return;
    }
    int count = lighting_config_gobo_count();
    if (count <= 0) return;
    int cur = lighting_config_find_gobo(s->gobo_profile);
    int next = (cur + delta + count) % count;
    if (next == 0) {
        s->gobo_profile[0] = '\0';
    } else {
        const GoboDef *gd = lighting_config_gobo_at(next);
        snprintf(s->gobo_profile, sizeof s->gobo_profile, "%s", gd->id);
    }
    lighting_source_detach_if_modified(s);
    dev_ui.inspector_active_slider = -1;
    dev_ui.dirty = true;
}

static const char *gobo_capture_short_label(int cap_src)
{
    switch (cap_src) {
    case LIGHT_GOBO_CAP_BG1:        return "LIVE BG1";
    case LIGHT_GOBO_CAP_BG2:        return "LIVE BG2";
    case LIGHT_GOBO_CAP_BG3:        return "LIVE BG3";
    case LIGHT_GOBO_CAP_SPRITES:    return "LIVE SPR";
    case LIGHT_GOBO_CAP_BG_SPRITES: return "LIVE BG+SPR";
    default:                        return "LIVE BG";
    }
}

static void toggle_shaft_mirror(void)
{
    int src = selected_src_idx();
    if (src < 0) return;
    LightSourceTuning *s = &dev_ui.live_scene.sources[src];
    s->shaft_mirror = !s->shaft_mirror;
    lighting_source_detach_if_modified(s);
    dev_ui.dirty = true;
}

static void cycle_attached_particle_kind(int delta)
{
    int src = selected_src_idx();
    if (src < 0) return;
    LightSourceTuning *s = &dev_ui.live_scene.sources[src];
    int total = (int)(sizeof mote_kind_cycle / sizeof mote_kind_cycle[0]);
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

static int hit_cycler_row(float lx, float ly, int row_y, int prev_id, int next_id)
{
    if (row_y < 0 || ly < (float)row_y || ly >= (float)(row_y + 16)) {
        return INSP_HOVER_NONE;
    }
    if (lx >= INSP_PAD_X && lx < INSP_PAD_X + 24) return prev_id;
    if (lx >= INSP_W - INSP_PAD_X - 24 && lx < INSP_W - INSP_PAD_X) return next_id;
    return INSP_HOVER_NONE;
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
    InspLayout lay;
    int scount = collect_inspector_layout(slots, 10, &lay);

    int new_ctrl = INSP_HOVER_NONE;
    int new_slider = -1;
    if (inside) {
        if (lx >= INSP_CLOSE_X && lx < INSP_CLOSE_X + INSP_CLOSE_W &&
            ly >= INSP_CLOSE_Y && ly < INSP_CLOSE_Y + INSP_CLOSE_H) {
            new_ctrl = INSP_HOVER_CLOSE;
        } else if (lay.tab_y >= 0 && ly >= lay.tab_y && ly < lay.tab_y + INSP_TAB_H) {
            if (lx >= INSP_PAD_X && lx < INSP_PAD_X + INSP_TAB_W) {
                new_ctrl = INSP_HOVER_TAB_SHAFT;
            } else if (lx >= INSP_TAB_GOBO_X && lx < INSP_TAB_GOBO_X + INSP_TAB_W) {
                new_ctrl = INSP_HOVER_TAB_GOBO;
            } else if (lx >= INSP_TAB_MOTES_X && lx < INSP_TAB_MOTES_X + INSP_TAB_W) {
                new_ctrl = INSP_HOVER_TAB_MOTES;
            }
        } else if (lay.mirror_y >= 0 && ly >= lay.mirror_y && ly < lay.mirror_y + 16 &&
                   lx >= INSP_PAD_X && lx < INSP_W - INSP_PAD_X) {
            new_ctrl = INSP_HOVER_MIRROR;
        }
        if (new_ctrl == INSP_HOVER_NONE) {
            new_ctrl = hit_cycler_row(lx, ly, lay.prof_y, INSP_HOVER_PROF_PREV, INSP_HOVER_PROF_NEXT);
        }
        if (new_ctrl == INSP_HOVER_NONE) {
            new_ctrl = hit_cycler_row(lx, ly, lay.mot_y, INSP_HOVER_MOT_PREV, INSP_HOVER_MOT_NEXT);
        }
        if (new_ctrl == INSP_HOVER_NONE) {
            new_ctrl = hit_cycler_row(lx, ly, lay.sec_y, INSP_HOVER_SEC_PREV, INSP_HOVER_SEC_NEXT);
        }
        if (new_ctrl == INSP_HOVER_NONE) {
            new_ctrl = hit_cycler_row(lx, ly, lay.gobo_y, INSP_HOVER_GOBO_PREV, INSP_HOVER_GOBO_NEXT);
        }
        if (new_ctrl == INSP_HOVER_NONE) {
            new_ctrl = hit_cycler_row(lx, ly, lay.kind_y, INSP_HOVER_KIND_PREV, INSP_HOVER_KIND_NEXT);
        }
        if (new_ctrl == INSP_HOVER_NONE) {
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
        switch (new_ctrl) {
        case INSP_HOVER_CLOSE:
            dev_ui.inspector_kind = INSP_NONE;
            dev_ui.inspector_active_slider = -1;
            dev_ui.dirty = true;
            return true;
        case INSP_HOVER_TAB_SHAFT:
            dev_ui.inspector_beam_tab = 0;
            dev_ui.inspector_active_slider = -1;
            dev_ui.dirty = true;
            return true;
        case INSP_HOVER_TAB_GOBO:
            dev_ui.inspector_beam_tab = 1;
            dev_ui.inspector_active_slider = -1;
            dev_ui.dirty = true;
            return true;
        case INSP_HOVER_TAB_MOTES:
            dev_ui.inspector_beam_tab = 2;
            dev_ui.inspector_active_slider = -1;
            dev_ui.dirty = true;
            return true;
        case INSP_HOVER_PROF_PREV: cycle_shaft_profile(-1, false); return true;
        case INSP_HOVER_PROF_NEXT: cycle_shaft_profile(1, false);  return true;
        case INSP_HOVER_MOT_PREV:  cycle_shaft_motion(-1);         return true;
        case INSP_HOVER_MOT_NEXT:  cycle_shaft_motion(1);          return true;
        case INSP_HOVER_SEC_PREV:  cycle_shaft_profile(-1, true);  return true;
        case INSP_HOVER_SEC_NEXT:  cycle_shaft_profile(1, true);   return true;
        case INSP_HOVER_MIRROR:    toggle_shaft_mirror();          return true;
        case INSP_HOVER_GOBO_PREV: cycle_gobo_profile(-1);         return true;
        case INSP_HOVER_GOBO_NEXT: cycle_gobo_profile(1);          return true;
        case INSP_HOVER_KIND_PREV: cycle_attached_particle_kind(-1); return true;
        case INSP_HOVER_KIND_NEXT: cycle_attached_particle_kind(1);  return true;
        default: break;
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

static void draw_cycler_row(DevCanvas *c, int y, const char *label, bool active,
                            int prev_id, int next_id, u32 active_col)
{
    u32 header_bg = dev_rgba(24, 30, 44, 248);
    u32 border    = dev_rgba(62, 74, 98, 255);
    u32 btn_bg    = dev_rgba(32, 40, 58, 255);
    u32 btn_hot   = dev_rgba(52, 66, 94, 255);
    u32 txt       = dev_rgba(235, 242, 255, 255);
    u32 txt_dim   = dev_rgba(154, 168, 194, 255);

    dev_canvas_fill(c, INSP_PAD_X, y, 24, 16,
                    dev_ui.inspector_hover_ctrl == prev_id ? btn_hot : btn_bg);
    dev_canvas_stroke(c, INSP_PAD_X, y, 24, 16, border);
    dev_canvas_text_centered(c, INSP_PAD_X, y + 5, 24, "<", txt);

    dev_canvas_fill(c, INSP_PAD_X + 26, y, INSP_W - 2 * INSP_PAD_X - 52, 16, header_bg);
    dev_canvas_stroke(c, INSP_PAD_X + 26, y, INSP_W - 2 * INSP_PAD_X - 52, 16,
                      active ? active_col : border);
    dev_canvas_text_centered(c, INSP_PAD_X + 26, y + 5, INSP_W - 2 * INSP_PAD_X - 52,
                             label, active ? active_col : txt_dim);

    dev_canvas_fill(c, INSP_W - INSP_PAD_X - 24, y, 24, 16,
                    dev_ui.inspector_hover_ctrl == next_id ? btn_hot : btn_bg);
    dev_canvas_stroke(c, INSP_W - INSP_PAD_X - 24, y, 24, 16, border);
    dev_canvas_text_centered(c, INSP_W - INSP_PAD_X - 24, y + 5, 24, ">", txt);
}

static void render_inspector_canvas(DevCanvas *c)
{
    u32 bg         = dev_rgba(16, 20, 30, 238);
    u32 header_bg  = dev_rgba(24, 30, 44, 248);
    u32 border     = dev_rgba(62, 74, 98, 255);
    u32 btn_bg     = dev_rgba(32, 40, 58, 255);
    u32 btn_hot    = dev_rgba(52, 66, 94, 255);
    u32 tab_act    = dev_rgba(44, 62, 92, 255);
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
    InspLayout lay;
    int scount = collect_inspector_layout(slots, 10, &lay);

    if (dev_ui.inspector_kind == INSP_LIGHT_BEAM) {
        int src = selected_src_idx();
        if (src >= 0) {
            const LightSourceTuning *s = &dev_ui.live_scene.sources[src];
            char sub[36];
            snprintf(sub, sizeof sub, "SRC: %.24s", s->name);
            dev_canvas_text(c, INSP_PAD_X, INSP_HDR_H + 6, sub, track_cyan);

            if (lay.tab_y >= 0) {
                bool on_shaft = (dev_ui.inspector_beam_tab == 0);
                bool on_gobo  = (dev_ui.inspector_beam_tab == 1);
                bool on_motes = (dev_ui.inspector_beam_tab == 2);
                dev_canvas_fill(c, INSP_PAD_X, lay.tab_y, INSP_TAB_W, INSP_TAB_H,
                                on_shaft ? tab_act
                                : (dev_ui.inspector_hover_ctrl == INSP_HOVER_TAB_SHAFT ? btn_hot : btn_bg));
                dev_canvas_stroke(c, INSP_PAD_X, lay.tab_y, INSP_TAB_W, INSP_TAB_H,
                                  on_shaft ? track_cyan : border);
                dev_canvas_text_centered(c, INSP_PAD_X, lay.tab_y + 5, INSP_TAB_W, "SHAFT",
                                         on_shaft ? track_cyan : txt_dim);

                dev_canvas_fill(c, INSP_TAB_GOBO_X, lay.tab_y, INSP_TAB_W, INSP_TAB_H,
                                on_gobo ? tab_act
                                : (dev_ui.inspector_hover_ctrl == INSP_HOVER_TAB_GOBO ? btn_hot : btn_bg));
                dev_canvas_stroke(c, INSP_TAB_GOBO_X, lay.tab_y, INSP_TAB_W, INSP_TAB_H,
                                  on_gobo ? track_grn : border);
                dev_canvas_text_centered(c, INSP_TAB_GOBO_X, lay.tab_y + 5, INSP_TAB_W, "GOBO",
                                         on_gobo ? track_grn : txt_dim);

                dev_canvas_fill(c, INSP_TAB_MOTES_X, lay.tab_y, INSP_TAB_W, INSP_TAB_H,
                                on_motes ? tab_act
                                : (dev_ui.inspector_hover_ctrl == INSP_HOVER_TAB_MOTES ? btn_hot : btn_bg));
                dev_canvas_stroke(c, INSP_TAB_MOTES_X, lay.tab_y, INSP_TAB_W, INSP_TAB_H,
                                  on_motes ? track_hot : border);
                dev_canvas_text_centered(c, INSP_TAB_MOTES_X, lay.tab_y + 5, INSP_TAB_W, "MOTES",
                                         on_motes ? track_hot : txt_dim);
            }

            if (dev_ui.inspector_beam_tab == 0) {
                if (s->shape == NSHVC_LIGHT_POINT) {
                    dev_canvas_text(c, INSP_PAD_X, INSP_TAB_Y + 30, "SPOT / AREA LIGHTS ONLY", txt_dim);
                    dev_canvas_text(c, INSP_PAD_X, INSP_TAB_Y + 46, "SWITCH SHAPE IN LGT TAB.", txt_dim);
                } else {
                    uint8_t prof = 0, sec = 0, eff_mot = 0;
                    lighting_config_resolve_shaft(s, &prof, &sec, &eff_mot);
                    const ShaftProfileDef *pd = lighting_config_shaft_profile_at(prof);
                    char buf[36];

                    if (lay.prof_y >= 0) {
                        snprintf(buf, sizeof buf, "PROF: %.16s", pd->label);
                        draw_cycler_row(c, lay.prof_y, buf, prof > 0,
                                        INSP_HOVER_PROF_PREV, INSP_HOVER_PROF_NEXT, track_cyan);
                    }
                    if (lay.mot_y >= 0) {
                        if (s->shaft_motion == LIGHT_SHAFT_MOTION_AUTO) {
                            snprintf(buf, sizeof buf, "AUTO (%s)", motion_short_label(eff_mot));
                        } else {
                            snprintf(buf, sizeof buf, "MOT: %s", motion_short_label(s->shaft_motion));
                        }
                        draw_cycler_row(c, lay.mot_y, buf, s->shaft_motion != LIGHT_SHAFT_MOTION_AUTO,
                                        INSP_HOVER_MOT_PREV, INSP_HOVER_MOT_NEXT, track_hot);
                    }
                    if (lay.sec_y >= 0) {
                        if (s->shaft_secondary[0] == '\0') {
                            const ShaftProfileDef *sd = lighting_config_shaft_profile_at(sec);
                            snprintf(buf, sizeof buf, "SEC: AUTO (%.9s)", sd->label);
                        } else {
                            const ShaftProfileDef *sd = lighting_config_shaft_profile_at(sec);
                            snprintf(buf, sizeof buf, "SEC: %.14s", sd->label);
                        }
                        draw_cycler_row(c, lay.sec_y, buf, s->shaft_secondary[0] != '\0',
                                        INSP_HOVER_SEC_PREV, INSP_HOVER_SEC_NEXT, track_grn);
                    }
                    if (lay.mirror_y >= 0) {
                        dev_canvas_fill(c, INSP_PAD_X, lay.mirror_y, INSP_W - 2 * INSP_PAD_X, 16,
                                        s->shaft_mirror ? tab_act
                                        : (dev_ui.inspector_hover_ctrl == INSP_HOVER_MIRROR ? btn_hot : btn_bg));
                        dev_canvas_stroke(c, INSP_PAD_X, lay.mirror_y, INSP_W - 2 * INSP_PAD_X, 16,
                                          s->shaft_mirror ? track_cyan : border);
                        dev_canvas_text_centered(c, INSP_PAD_X, lay.mirror_y + 5, INSP_W - 2 * INSP_PAD_X,
                                                 s->shaft_mirror ? "MIRROR UV: ON" : "MIRROR UV: OFF",
                                                 s->shaft_mirror ? track_cyan : txt_dim);
                    }
                }
            } else if (dev_ui.inspector_beam_tab == 1) {
                if (s->shape == NSHVC_LIGHT_POINT) {
                    dev_canvas_text(c, INSP_PAD_X, INSP_TAB_Y + 30, "SPOT / AREA LIGHTS ONLY", txt_dim);
                    dev_canvas_text(c, INSP_PAD_X, INSP_TAB_Y + 46, "SWITCH SHAPE IN LGT TAB.", txt_dim);
                } else if (lay.gobo_y >= 0) {
                    char buf[36];
                    bool live_cap = (s->gobo_capture_w >= 2.0f && s->gobo_capture_h >= 2.0f);
                    if (live_cap) {
                        snprintf(buf, sizeof buf, "GOBO: %s", gobo_capture_short_label(s->gobo_capture_source));
                    } else {
                        int gidx = lighting_config_find_gobo(s->gobo_profile);
                        const GoboDef *gd = lighting_config_gobo_at(gidx);
                        snprintf(buf, sizeof buf, "GOBO: %.14s", gd ? gd->label : "NONE");
                    }
                    draw_cycler_row(c, lay.gobo_y, buf, live_cap || s->gobo_profile[0] != '\0',
                                    INSP_HOVER_GOBO_PREV, INSP_HOVER_GOBO_NEXT, track_grn);
                    dev_canvas_text(c, INSP_PAD_X, 224, "USE GD:ON FOR FOOTPRINT", track_cyan);
                    if (live_cap) {
                        dev_canvas_text(c, INSP_PAD_X, 238, "CAPTURE RECT ACTIVE (TOML)", txt_dim);
                    }
                }
            } else {
                if (lay.mote_hdr_y >= 0) {
                    dev_canvas_text(c, INSP_PAD_X, lay.mote_hdr_y + 2, "BEAM PARTICLES", txt);
                    dev_canvas_fill(c, INSP_PAD_X, lay.mote_hdr_y + 11, INSP_W - 2 * INSP_PAD_X, 1, border);
                }
                if (lay.kind_y >= 0) {
                    draw_cycler_row(c, lay.kind_y, mote_kind_label(s), s->has_particles,
                                    INSP_HOVER_KIND_PREV, INSP_HOVER_KIND_NEXT, track_hot);
                    if (!s->has_particles) {
                        dev_canvas_text(c, INSP_PAD_X, lay.kind_y + 26, "CLICK < OR > TO ATTACH", txt_dim);
                        dev_canvas_text(c, INSP_PAD_X, lay.kind_y + 40, "BEAM MOTES OR GLIMMERS.", txt_dim);
                    }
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
