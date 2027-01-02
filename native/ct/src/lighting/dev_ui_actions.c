/*
 * dev_ui_actions.c: slider bindings, world/picture coordinate transforms,
 * state preview evaluation, and light/preset editing operations.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "field/field.h"
#include "field/field_frame.h"
#include "field/field_map.h"
#include "field/field_video.h"
#include "lighting/dev_lighting_ui.h"
#include "lighting/dev_ui_internal.h"
#include "nshvc/nshvc.h"
#include "system/system.h"
#include "video/picture.h"
#include "video/view.h"
#include "world/world.h"
#include "world/world_craft.h"
#include "world/world_map.h"
#include "world/world_objects.h"

#define OFF_G(field)      offsetof(LightingGlobal, field), 0, 0
#define OFF_T(field, bit) offsetof(LightingScene, field), (bit), offsetof(LightingState, field)
#define OFF_S(field)      offsetof(LightSourceTuning, field), 0, 0
#define OFF_E(field)      offsetof(ParticleEmitter, field), 0, 0

static const SliderDef global_sliders[] = {
    { "SHAD STR",  0.00f, 2.00f, 0.05f, 2, 4, OFF_G(shadow_strength) },
    { "RIM SCL",   0.00f, 2.00f, 0.05f, 2, 0, OFF_G(rim_scale) },
    { "LIT SCL",   0.00f, 2.00f, 0.05f, 2, 0, OFF_G(light_scale) },
    { "AMB LIFT", -0.25f, 0.50f, 0.02f, 2, 4, OFF_G(ambient_lift) }
};

static const SliderDef scene_sliders[] = {
    { "AMB R",  0.00f, 1.00f, 0.02f, 2, 1, OFF_T(ambient_r, LIGHT_MOOD_AMBIENT) },
    { "AMB G",  0.00f, 1.00f, 0.02f, 2, 2, OFF_T(ambient_g, LIGHT_MOOD_AMBIENT) },
    { "AMB B",  0.00f, 1.00f, 0.02f, 2, 3, OFF_T(ambient_b, LIGHT_MOOD_AMBIENT) },
    { "DIR R",  0.00f, 1.00f, 0.02f, 2, 1, OFF_T(dir_r, LIGHT_MOOD_DIR_COLOR) },
    { "DIR G",  0.00f, 1.00f, 0.02f, 2, 2, OFF_T(dir_g, LIGHT_MOOD_DIR_COLOR) },
    { "DIR B",  0.00f, 1.00f, 0.02f, 2, 3, OFF_T(dir_b, LIGHT_MOOD_DIR_COLOR) },
    { "DIR I",  0.00f, 1.50f, 0.05f, 2, 4, OFF_T(dir_intensity, LIGHT_MOOD_DIR_INTENSITY) },
    { "DIR A",  0.00f, 360.0f, 5.00f, 0, 4, OFF_T(dir_angle, LIGHT_MOOD_DIR_ANGLE) },
    { "DIR S",  0.30f, 2.50f, 0.05f, 2, 4, OFF_T(dir_shadow_scale, LIGHT_MOOD_DIR_SHADOW_SCL) }
};

static const SliderDef light_sliders[] = {
    { "LIT R",   0.00f, 1.00f, 0.02f, 2, 1, OFF_S(r) },
    { "LIT G",   0.00f, 1.00f, 0.02f, 2, 2, OFF_S(g) },
    { "LIT B",   0.00f, 1.00f, 0.02f, 2, 3, OFF_S(b) },
    { "RADIUS", 16.00f, 260.0f, 4.00f, 0, 0, OFF_S(radius) },
    { "INNER",   0.00f, 80.00f, 2.00f, 0, 0, OFF_S(inner_radius) },
    { "INTENS",  0.00f, 4.00f, 0.05f, 2, 0, OFF_S(intensity) },
    { "FALLOF",  0.40f, 4.00f, 0.05f, 2, 0, OFF_S(falloff) },
    { "FLICKR",  0.00f, 2.50f, 0.05f, 2, 0, OFF_S(flicker_amt) },
    { "CORE",    0.00f, 3.00f, 0.05f, 2, 0, OFF_S(core_intensity) },
    { "ANGLE",   0.00f, 360.0f, 5.00f, 0, 4, OFF_S(dir_angle) },
    { "CONE",   10.00f, 85.00f, 2.00f, 0, 4, OFF_S(cone_deg) },
    { "WIDTH",   4.00f, 120.0f, 2.00f, 0, 4, OFF_S(width) }
};

static const SliderDef sprite_sliders[] = {
    { "SHAD OP", 0.00f, 1.00f, 0.05f, 2, 4, OFF_T(shadow_opacity, LIGHT_MOOD_SHADOW_OPACITY) },
    { "SHAD LN", 0.40f, 2.50f, 0.05f, 2, 4, OFF_T(shadow_length, LIGHT_MOOD_SHADOW_LENGTH) },
    { "SHAD SF", 0.00f, 1.00f, 0.05f, 2, 4, OFF_T(shadow_softness, LIGHT_MOOD_SHADOW_SOFTNESS) },
    { "RIM",     0.00f, 1.50f, 0.05f, 2, 0, OFF_T(rim_strength, LIGHT_MOOD_RIM_STRENGTH) },
    { "BODY SH", 0.00f, 1.00f, 0.05f, 2, 0, OFF_T(body_shade, LIGHT_MOOD_BODY_SHADE) },
    { "FOOT AO", 0.00f, 1.00f, 0.05f, 2, 4, OFF_T(contact_ao, LIGHT_MOOD_CONTACT_AO) }
};

static const SliderDef fx_sliders[] = {
    { "WTR GLNT", 0.00f, 1.00f, 0.02f, 2, 4, OFF_T(water_shimmer, LIGHT_MOOD_WATER_SHIMMER) },
    { "AMOUNT",   0.50f, 30.0f, 0.50f, 1, 0, OFF_E(rate) },
    { "SPEED",    0.10f, 3.00f, 0.05f, 2, 4, OFF_E(speed) },
    { "OPACITY",  0.05f, 1.00f, 0.05f, 2, 2, OFF_E(alpha) },
    { "LIFE",     0.20f, 10.0f, 0.20f, 2, 0, OFF_E(life) },
    { "CEIL H",   0.00f, 160.0f, 2.00f, 0, 0, OFF_E(ceiling) }
};

/* ---- State preview & slider bindings ---- */

int dev_ui_editing_state_index(void)
{
    if (dev_ui.live_scene.state_count <= 0 || dev_ui.preview_state == DEV_STATE_BASE) {
        return -1;
    }
    if (dev_ui.preview_state >= 0 && dev_ui.preview_state < dev_ui.live_scene.state_count) {
        return dev_ui.preview_state;
    }
    for (int i = dev_ui.live_scene.state_count - 1; i >= 0; i--) {
        if ((dev_ui.live_state_mask & (1u << i)) != 0) {
            return i;
        }
    }
    return -1;
}

static bool state_active_for_ui(int idx)
{
    if (idx < 0 || idx >= dev_ui.live_scene.state_count || dev_ui.preview_state == DEV_STATE_BASE) {
        return false;
    }
    if (dev_ui.preview_state >= 0 && dev_ui.preview_state < dev_ui.live_scene.state_count) {
        return idx == dev_ui.preview_state;
    }
    return (dev_ui.live_state_mask & (1u << idx)) != 0;
}

bool dev_ui_only_when_active(const char *cond)
{
    if (cond == NULL || cond[0] == '\0') {
        return true;
    }
    bool neg = (cond[0] == '!');
    int idx = lighting_scene_find_state(&dev_ui.live_scene, neg ? (cond + 1) : cond);
    if (idx < 0) {
        return neg;
    }
    bool on = state_active_for_ui(idx);
    return neg ? !on : on;
}

void dev_ui_tab_sliders(const SliderDef **out_defs, int *out_count)
{
    if (dev_ui.current_tab == TAB_GLOBAL) {
        *out_defs = global_sliders;
        *out_count = (int)(sizeof global_sliders / sizeof global_sliders[0]);
    } else if (dev_ui.current_tab == TAB_SCENE) {
        *out_defs = scene_sliders;
        *out_count = (int)(sizeof scene_sliders / sizeof scene_sliders[0]);
    } else if (dev_ui.current_tab == TAB_LIGHT) {
        *out_defs = light_sliders;
        if (dev_ui.live_scene.source_count <= 0) {
            *out_count = 0;
        } else {
            int src = (dev_ui.selected_source >= 0 && dev_ui.selected_source < dev_ui.live_scene.source_count)
                    ? dev_ui.selected_source : 0;
            int sh = dev_ui.live_scene.sources[src].shape;
            *out_count = (sh == NSHVC_LIGHT_AREA) ? 12 : (sh == NSHVC_LIGHT_SPOT) ? 11 : 9;
        }
    } else if (dev_ui.current_tab == TAB_BLK) {
        dev_ui_blockers_sliders(out_defs, out_count);
    } else if (dev_ui.current_tab == TAB_FX) {
        *out_defs = fx_sliders;
        *out_count = dev_ui.live_scene.emitter_count > 0
                   ? (int)(sizeof fx_sliders / sizeof fx_sliders[0])
                   : 1;
    } else {
        *out_defs = sprite_sliders;
        *out_count = (int)(sizeof sprite_sliders / sizeof sprite_sliders[0]);
    }
}

bool dev_ui_slider_is_state_overridden(const SliderDef *s)
{
    if (s->mood_bit == 0) {
        return false;
    }
    int esi = dev_ui_editing_state_index();
    return esi >= 0 && (dev_ui.live_scene.states[esi].mood_mask & s->mood_bit) != 0;
}

static PlacedLight *selected_placed_for_angle_override(int src_idx)
{
    if (src_idx < 0 || src_idx >= dev_ui.live_scene.source_count) {
        return NULL;
    }
    if (dev_ui.selected_light < 0 || dev_ui.selected_light >= dev_ui.live_scene.light_count) {
        return NULL;
    }
    const LightSourceTuning *src = &dev_ui.live_scene.sources[src_idx];
    PlacedLight *pl = &dev_ui.live_scene.lights[dev_ui.selected_light];
    if (strcmp(pl->source_name, src->name) != 0 || src->shape == NSHVC_LIGHT_POINT) {
        return NULL;
    }
    int refs = 0;
    for (int i = 0; i < dev_ui.live_scene.light_count; i++) {
        if (strcmp(dev_ui.live_scene.lights[i].source_name, src->name) == 0) {
            refs++;
        }
    }
    if (src->preset_id[0] != '\0' || pl->has_angle || refs > 1) {
        return pl;
    }
    return NULL;
}

static float angle_delta_deg(float a, float b)
{
    float d = fmodf(a - b + 540.0f, 360.0f) - 180.0f;
    return fabsf(d);
}

void dev_ui_set_selected_light_angle(float deg)
{
    if (dev_ui.live_scene.source_count <= 0 ||
        dev_ui.selected_source < 0 || dev_ui.selected_source >= dev_ui.live_scene.source_count) {
        return;
    }
    deg = fmodf(deg, 360.0f);
    if (deg < 0.0f) deg += 360.0f;
    LightSourceTuning *src = &dev_ui.live_scene.sources[dev_ui.selected_source];
    PlacedLight *pl = selected_placed_for_angle_override(dev_ui.selected_source);
    if (pl != NULL) {
        if (angle_delta_deg(deg, src->dir_angle) < 0.5f) {
            pl->has_angle = false;
            pl->dir_angle = src->dir_angle;
        } else {
            pl->has_angle = true;
            pl->dir_angle = deg;
        }
        return;
    }
    src->dir_angle = deg;
    lighting_source_detach_if_modified(src);
}

float dev_ui_slider_get(int idx)
{
    const SliderDef *defs = NULL;
    int scount = 0;
    dev_ui_tab_sliders(&defs, &scount);
    if (idx < 0 || idx >= scount) {
        return 0.0f;
    }
    const SliderDef *s = &defs[idx];
    if (dev_ui.current_tab == TAB_GLOBAL) {
        return *(const float *)((const u8 *)lighting_config_global() + s->offset);
    }
    if (dev_ui.current_tab == TAB_LIGHT) {
        int src = (dev_ui.selected_source >= 0 && dev_ui.selected_source < dev_ui.live_scene.source_count)
                ? dev_ui.selected_source : 0;
        if (s->offset == offsetof(LightSourceTuning, dir_angle)) {
            const PlacedLight *pl = selected_placed_for_angle_override(src);
            if (pl != NULL && pl->has_angle) {
                return pl->dir_angle;
            }
        }
        return *(const float *)((const u8 *)&dev_ui.live_scene.sources[src] + s->offset);
    }
    if (dev_ui.current_tab == TAB_BLK) {
        int bi = (dev_ui.selected_blocker >= 0 && dev_ui.selected_blocker < dev_ui.live_scene.blocker_count)
               ? dev_ui.selected_blocker : 0;
        return *(const float *)((const u8 *)&dev_ui.live_scene.blockers[bi] + s->offset);
    }
    if (dev_ui.current_tab == TAB_FX && idx > 0) {
        int em = (dev_ui.selected_emitter >= 0 && dev_ui.selected_emitter < dev_ui.live_scene.emitter_count)
               ? dev_ui.selected_emitter : 0;
        return *(const float *)((const u8 *)&dev_ui.live_scene.emitters[em] + s->offset);
    }
    int esi = dev_ui_editing_state_index();
    if (esi >= 0 && s->mood_bit != 0 && (dev_ui.live_scene.states[esi].mood_mask & s->mood_bit) != 0) {
        return *(const float *)((const u8 *)&dev_ui.live_scene.states[esi] + s->state_offset);
    }
    return *(const float *)((const u8 *)&dev_ui.live_scene + s->offset);
}

void dev_ui_capture_saved_baseline(void)
{
    dev_ui.saved_scene = dev_ui.live_scene;
    for (int i = 0; i < dev_ui.live_scene.source_count && i < LIGHT_GROUPS_MAX; i++) {
        dev_ui.source_baselines[i] = dev_ui.live_scene.sources[i];
    }
}

float dev_ui_slider_get_saved(int idx, bool *out_has_baseline)
{
    const SliderDef *defs = NULL;
    int scount = 0;
    dev_ui_tab_sliders(&defs, &scount);
    if (idx < 0 || idx >= scount) {
        if (out_has_baseline) *out_has_baseline = false;
        return 0.0f;
    }
    if (out_has_baseline) *out_has_baseline = true;
    const SliderDef *s = &defs[idx];
    if (dev_ui.current_tab == TAB_GLOBAL) {
        return *(const float *)((const u8 *)&dev_ui.saved_global + s->offset);
    }
    if (dev_ui.current_tab == TAB_LIGHT) {
        int src = (dev_ui.selected_source >= 0 && dev_ui.selected_source < dev_ui.live_scene.source_count)
                ? dev_ui.selected_source : 0;
        int saved_idx = lighting_scene_find_source(&dev_ui.saved_scene, dev_ui.live_scene.sources[src].name);
        if (saved_idx >= 0) {
            return *(const float *)((const u8 *)&dev_ui.saved_scene.sources[saved_idx] + s->offset);
        }
        return *(const float *)((const u8 *)&dev_ui.source_baselines[src] + s->offset);
    }
    if (dev_ui.current_tab == TAB_BLK) {
        int bi = (dev_ui.selected_blocker >= 0 && dev_ui.selected_blocker < dev_ui.live_scene.blocker_count)
               ? dev_ui.selected_blocker : 0;
        if (bi < dev_ui.saved_scene.blocker_count) {
            return *(const float *)((const u8 *)&dev_ui.saved_scene.blockers[bi] + s->offset);
        }
        if (out_has_baseline) *out_has_baseline = false;
        return 0.0f;
    }
    if (dev_ui.current_tab == TAB_FX && idx > 0) {
        int em = (dev_ui.selected_emitter >= 0 && dev_ui.selected_emitter < dev_ui.live_scene.emitter_count)
               ? dev_ui.selected_emitter : 0;
        if (em < dev_ui.saved_scene.emitter_count &&
            dev_ui.saved_scene.emitters[em].kind == dev_ui.live_scene.emitters[em].kind) {
            return *(const float *)((const u8 *)&dev_ui.saved_scene.emitters[em] + s->offset);
        }
        if (out_has_baseline) *out_has_baseline = false;
        return 0.0f;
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

void dev_ui_slider_set(int idx, float val)
{
    const SliderDef *defs = NULL;
    int scount = 0;
    dev_ui_tab_sliders(&defs, &scount);
    if (idx < 0 || idx >= scount) {
        return;
    }
    const SliderDef *s = &defs[idx];
    if (dev_ui.current_tab == TAB_GLOBAL) {
        *(float *)((u8 *)lighting_config_global() + s->offset) = val;
        return;
    }
    if (dev_ui.current_tab == TAB_LIGHT) {
        int src = (dev_ui.selected_source >= 0 && dev_ui.selected_source < dev_ui.live_scene.source_count)
                ? dev_ui.selected_source : 0;
        if (s->offset == offsetof(LightSourceTuning, dir_angle)) {
            dev_ui_set_selected_light_angle(val);
            return;
        }
        *(float *)((u8 *)&dev_ui.live_scene.sources[src] + s->offset) = val;
        lighting_source_detach_if_modified(&dev_ui.live_scene.sources[src]);
        return;
    }
    if (dev_ui.current_tab == TAB_BLK) {
        int bi = (dev_ui.selected_blocker >= 0 && dev_ui.selected_blocker < dev_ui.live_scene.blocker_count)
               ? dev_ui.selected_blocker : 0;
        *(float *)((u8 *)&dev_ui.live_scene.blockers[bi] + s->offset) = val;
        return;
    }
    if (dev_ui.current_tab == TAB_FX && idx > 0) {
        int em = (dev_ui.selected_emitter >= 0 && dev_ui.selected_emitter < dev_ui.live_scene.emitter_count)
               ? dev_ui.selected_emitter : 0;
        *(float *)((u8 *)&dev_ui.live_scene.emitters[em] + s->offset) = val;
        return;
    }
    int esi = dev_ui_editing_state_index();
    if (esi >= 0 && s->mood_bit != 0) {
        LightingState *st = &dev_ui.live_scene.states[esi];
        if ((st->mood_mask & s->mood_bit) == 0) {
            if (s->mood_bit == LIGHT_MOOD_AMBIENT) {
                st->ambient_r = dev_ui.live_scene.ambient_r;
                st->ambient_g = dev_ui.live_scene.ambient_g;
                st->ambient_b = dev_ui.live_scene.ambient_b;
            } else if (s->mood_bit == LIGHT_MOOD_DIR_COLOR) {
                st->dir_r = dev_ui.live_scene.dir_r;
                st->dir_g = dev_ui.live_scene.dir_g;
                st->dir_b = dev_ui.live_scene.dir_b;
            } else {
                *(float *)((u8 *)st + s->state_offset) = *(const float *)((const u8 *)&dev_ui.live_scene + s->offset);
            }
            st->mood_mask |= s->mood_bit;
        }
        *(float *)((u8 *)st + s->state_offset) = val;
        return;
    }
    *(float *)((u8 *)&dev_ui.live_scene + s->offset) = val;
}

void dev_ui_set_flash(int kind)
{
    dev_ui.flash_kind = kind;
    dev_ui.flash_timer = 75;
    dev_ui.dirty = true;
}

void dev_ui_set_status_flash(const char *msg)
{
    snprintf(dev_ui.flash_msg, sizeof dev_ui.flash_msg, "%s", msg != NULL ? msg : "");
    dev_ui.flash_kind = FLASH_STATUS;
    dev_ui.flash_timer = 90;
    dev_ui.dirty = true;
}

/* ---- World / picture coordinate transforms ---- */

static bool in_field_scene(void)
{
    const FrameWork *work = system_frame_work_now();
    return work != NULL && work->run == FieldFrameWork;
}

static bool in_world_scene(void)
{
    const FrameWork *work = system_frame_work_now();
    return work != NULL && work->run == WorldFrameWork && world_shown == SHOWS_WORLD && !world_tilted_ground.on;
}

bool dev_ui_in_editable_scene(void)
{
    return in_field_scene() || in_world_scene();
}

static float wrap_world_f(float v, float period)
{
    float r = fmodf(v, period);
    return r < 0.0f ? r + period : r;
}

static bool picture_to_world(float px, float py, float *out_wx, float *out_wy)
{
    if (in_world_scene()) {
        float sx = px - (float)view.margin;
        float sy = py - (float)picture_rows_above();
        float wx = sx + (float)world_map.layers[1].x + (float)picture.layer[LAYER_2].scroll_x_part / 256.0f;
        float wy = sy + (float)world_map.layers[1].y + (float)picture.layer[LAYER_2].scroll_y_part / 256.0f;
        *out_wx = wrap_world_f(wx, (float)WORLD_WIDTH);
        *out_wy = wrap_world_f(wy, (float)WORLD_HEIGHT);
        return true;
    }
    if (!in_field_scene()) {
        return false;
    }
    bool shakes = !field_map.layers[LAYER_1].on_its_own;
    int across = MapLayerX(&field_map.layers[LAYER_1]) + (shakes ? field_screen.shake_x : 0) - FieldLayerSlideX(LAYER_1);
    int down   = MapLayerY(&field_map.layers[LAYER_1]) + (shakes ? field_screen.shake_y : 0) - FieldLayerSlideY(LAYER_1);
    *out_wx = (px - (float)view.margin) + (float)across;
    *out_wy = (py - (float)picture_rows_above()) + (float)down;
    return true;
}

bool dev_ui_world_to_picture(float wx, float wy, float *out_px, float *out_py)
{
    if (in_world_scene()) {
        int ix = (int)floorf(wx);
        int iy = (int)floorf(wy);
        float fx = wx - (float)ix;
        float fy = wy - (float)iy;
        float sx = (float)WorldOnScreenX(ix) + fx - (float)picture.layer[LAYER_2].scroll_x_part / 256.0f;
        float sy = (float)WorldOnScreenY(iy) + fy - (float)picture.layer[LAYER_2].scroll_y_part / 256.0f;
        *out_px = sx + (float)view.margin;
        *out_py = sy + (float)picture_rows_above();
        return true;
    }
    if (!in_field_scene()) {
        return false;
    }
    bool shakes = !field_map.layers[LAYER_1].on_its_own;
    int across = MapLayerX(&field_map.layers[LAYER_1]) + (shakes ? field_screen.shake_x : 0) - FieldLayerSlideX(LAYER_1);
    int down   = MapLayerY(&field_map.layers[LAYER_1]) + (shakes ? field_screen.shake_y : 0) - FieldLayerSlideY(LAYER_1);
    *out_px = (wx - (float)across) + (float)view.margin;
    *out_py = (wy - (float)down) + (float)picture_rows_above();
    return true;
}

bool dev_ui_pointer_to_world(float win_x, float win_y, float *out_wx, float *out_wy, float *out_px, float *out_py)
{
    int32_t ipx = 0, ipy = 0;
    if (!nshvc_window_to_picture(win_x, win_y, &ipx, &ipy)) {
        return false;
    }
    if (out_px) *out_px = (float)ipx;
    if (out_py) *out_py = (float)ipy;
    return picture_to_world((float)ipx, (float)ipy, out_wx, out_wy);
}

/* ---- Light selection, tile lookup, and state queries ---- */

void dev_ui_sync_selected_light(void)
{
    dev_ui.selected_light = -1;
    if (dev_ui.selected_source < 0 || dev_ui.selected_source >= dev_ui.live_scene.source_count) {
        return;
    }
    const char *sname = dev_ui.live_scene.sources[dev_ui.selected_source].name;
    for (int i = 0; i < dev_ui.live_scene.light_count; i++) {
        if (strcmp(dev_ui.live_scene.lights[i].source_name, sname) == 0) {
            dev_ui.selected_light = i;
            return;
        }
    }
}

bool dev_ui_source_has_tile_rule(const char *sname)
{
    for (int i = 0; i < dev_ui.live_scene.tile_rule_count; i++) {
        if (strcmp(dev_ui.live_scene.tile_rules[i].source_name, sname) == 0) {
            return true;
        }
    }
    return false;
}

bool dev_ui_find_visible_tile_rule_pos(int rule_idx, float *out_tile_wx, float *out_tile_wy,
                                       float *out_light_px, float *out_light_py)
{
    if (!in_field_scene() || rule_idx < 0 || rule_idx >= dev_ui.live_scene.tile_rule_count) {
        return false;
    }
    const TileLightRule *tr = &dev_ui.live_scene.tile_rules[rule_idx];
    if (tr->layer >= 3) {
        return false;
    }
    const MapLayer *ml = &field_map.layers[tr->layer];
    bool shakes = !ml->on_its_own;
    int across = MapLayerX(ml) + (shakes ? field_screen.shake_x : 0) - FieldLayerSlideX((int)tr->layer);
    int down   = MapLayerY(ml) + (shakes ? field_screen.shake_y : 0) - FieldLayerSlideY((int)tr->layer);
    float pic_w = (float)(SCREEN_WIDTH + view.margin * 2);
    float pic_h = (float)(SCREEN_LINES + picture_rows_above() * 2);
    float pad = dev_ui.live_scene.indoor ? 32.0f : 48.0f;

    for (unsigned r = tr->min_row; r < ml->rows && r < MAP_SIDE; r++) {
        for (unsigned c = 0; c < ml->columns && c < MAP_SIDE; c++) {
            if (field_map.tiles[tr->layer][r][c] != tr->tile_id) {
                continue;
            }
            float twx = (float)(c * 16);
            float twy = (float)(r * 16);
            float lpx = (twx + tr->offset_x - (float)across) + (float)view.margin;
            float lpy = (twy + tr->offset_y - (float)down) + (float)picture_rows_above();
            if (lpx < -pad || lpx > pic_w + pad || lpy < -pad || lpy > pic_h + pad) {
                continue;
            }
            if (out_tile_wx) *out_tile_wx = twx;
            if (out_tile_wy) *out_tile_wy = twy;
            if (out_light_px) *out_light_px = lpx;
            if (out_light_py) *out_light_py = lpy;
            return true;
        }
    }
    return false;
}

bool dev_ui_source_is_active_on_screen(const char *sname)
{
    for (int i = 0; i < dev_ui.live_scene.light_count; i++) {
        if (strcmp(dev_ui.live_scene.lights[i].source_name, sname) == 0 &&
            dev_ui_only_when_active(dev_ui.live_scene.lights[i].only_when)) {
            return true;
        }
    }
    for (int ri = 0; ri < dev_ui.live_scene.tile_rule_count; ri++) {
        if (strcmp(dev_ui.live_scene.tile_rules[ri].source_name, sname) == 0 &&
            dev_ui_only_when_active(dev_ui.live_scene.tile_rules[ri].only_when) &&
            dev_ui_find_visible_tile_rule_pos(ri, NULL, NULL, NULL, NULL)) {
            return true;
        }
    }
    return false;
}

const char *dev_ui_selected_source_only_when(void)
{
    if (dev_ui.selected_source < 0 || dev_ui.selected_source >= dev_ui.live_scene.source_count) {
        return "";
    }
    const char *sname = dev_ui.live_scene.sources[dev_ui.selected_source].name;
    if (dev_ui.selected_light >= 0 && dev_ui.selected_light < dev_ui.live_scene.light_count &&
        strcmp(dev_ui.live_scene.lights[dev_ui.selected_light].source_name, sname) == 0) {
        return dev_ui.live_scene.lights[dev_ui.selected_light].only_when;
    }
    for (int i = 0; i < dev_ui.live_scene.light_count; i++) {
        if (strcmp(dev_ui.live_scene.lights[i].source_name, sname) == 0) {
            return dev_ui.live_scene.lights[i].only_when;
        }
    }
    for (int ri = 0; ri < dev_ui.live_scene.tile_rule_count; ri++) {
        if (strcmp(dev_ui.live_scene.tile_rules[ri].source_name, sname) == 0) {
            return dev_ui.live_scene.tile_rules[ri].only_when;
        }
    }
    return "";
}

bool dev_ui_find_selected_source_anchor(float *out_wx, float *out_wy)
{
    if (dev_ui.selected_source < 0 || dev_ui.selected_source >= dev_ui.live_scene.source_count) {
        return false;
    }
    const char *sname = dev_ui.live_scene.sources[dev_ui.selected_source].name;
    if (dev_ui.selected_light >= 0 && dev_ui.selected_light < dev_ui.live_scene.light_count &&
        strcmp(dev_ui.live_scene.lights[dev_ui.selected_light].source_name, sname) == 0) {
        *out_wx = dev_ui.live_scene.lights[dev_ui.selected_light].wx;
        *out_wy = dev_ui.live_scene.lights[dev_ui.selected_light].wy;
        return true;
    }
    for (int i = 0; i < dev_ui.live_scene.light_count; i++) {
        if (strcmp(dev_ui.live_scene.lights[i].source_name, sname) == 0) {
            *out_wx = dev_ui.live_scene.lights[i].wx;
            *out_wy = dev_ui.live_scene.lights[i].wy;
            return true;
        }
    }
    for (int ri = 0; ri < dev_ui.live_scene.tile_rule_count; ri++) {
        const TileLightRule *tr = &dev_ui.live_scene.tile_rules[ri];
        float twx = 0.0f, twy = 0.0f;
        if (strcmp(tr->source_name, sname) == 0 &&
            dev_ui_find_visible_tile_rule_pos(ri, &twx, &twy, NULL, NULL)) {
            *out_wx = twx + tr->offset_x;
            *out_wy = twy + tr->offset_y;
            return true;
        }
    }
    return false;
}

/* ---- Light CRUD, clipboard, presets, and state cycling ---- */

static bool sources_tuning_equal(const LightSourceTuning *a, const LightSourceTuning *b)
{
    if (strcmp(a->preset_id, b->preset_id) != 0) {
        return false;
    }
    if (a->shape != b->shape
        || fabsf(a->r - b->r) >= 1e-3f || fabsf(a->g - b->g) >= 1e-3f || fabsf(a->b - b->b) >= 1e-3f
        || fabsf(a->core_r - b->core_r) >= 1e-3f || fabsf(a->core_g - b->core_g) >= 1e-3f || fabsf(a->core_b - b->core_b) >= 1e-3f
        || fabsf(a->radius - b->radius) >= 1e-2f || fabsf(a->inner_radius - b->inner_radius) >= 1e-2f
        || fabsf(a->intensity - b->intensity) >= 1e-3f || fabsf(a->falloff - b->falloff) >= 1e-3f
        || fabsf(a->flicker_amt - b->flicker_amt) >= 1e-3f || fabsf(a->core_intensity - b->core_intensity) >= 1e-3f
        || fabsf(a->shaft_strength - b->shaft_strength) >= 1e-3f
        || ((a->shaft_strength > 0.005f || a->shaft_gobo > 0.005f) &&
            (fabsf(a->shaft_contrast - b->shaft_contrast) >= 1e-2f ||
             fabsf(a->shaft_streaks - b->shaft_streaks) >= 0.2f ||
             strcmp(a->shaft_profile, b->shaft_profile) != 0 ||
             strcmp(a->shaft_secondary, b->shaft_secondary) != 0 ||
             a->shaft_motion != b->shaft_motion ||
             fabsf(a->shaft_blur - b->shaft_blur) >= 1e-2f ||
             fabsf(a->shaft_gobo - b->shaft_gobo) >= 1e-2f ||
             fabsf(a->shaft_uv_scale - b->shaft_uv_scale) >= 1e-2f ||
             fabsf(a->shaft_uv_offset - b->shaft_uv_offset) >= 1e-2f ||
             a->shaft_mirror != b->shaft_mirror))
        || a->has_particles != b->has_particles
        || (a->has_particles && (a->particle_kind != b->particle_kind
                                 || fabsf(a->particle_rate - b->particle_rate) >= 0.05f
                                 || fabsf(a->particle_alpha - b->particle_alpha) >= 1e-3f
                                 || fabsf(a->particle_swirl - b->particle_swirl) >= 1e-2f
                                 || fabsf(a->particle_pulse - b->particle_pulse) >= 1e-2f))
        || a->floor_up != b->floor_up || a->sigil_glow != b->sigil_glow || a->bg_only != b->bg_only) {
        return false;
    }
    if (a->shape != NSHVC_LIGHT_POINT) {
        if (fabsf(a->dir_angle - b->dir_angle) >= 0.1f || fabsf(a->cone_deg - b->cone_deg) >= 0.1f) {
            return false;
        }
        if (a->shape == NSHVC_LIGHT_AREA && fabsf(a->width - b->width) >= 0.1f) {
            return false;
        }
    }
    return true;
}

static void make_unique_source_name(const char *base, char *out, size_t cap)
{
    const char *src = (base != NULL && base[0] != '\0') ? base : "LIGHT";
    snprintf(out, cap, "%s", src);
    if (lighting_scene_find_source(&dev_ui.live_scene, out) < 0) {
        return;
    }
    char stem[16];
    snprintf(stem, sizeof stem, "%.14s", src);
    for (int n = 2; n <= 99; n++) {
        snprintf(out, cap, "%s %d", stem, n);
        if (lighting_scene_find_source(&dev_ui.live_scene, out) < 0) {
            return;
        }
    }
}

static bool add_light_from_tuning(const LightSourceTuning *tuning, float radius_scale, float intensity_scale,
                                  bool casts_shadows, bool jitter, const char *only_when, bool offset_from_selected)
{
    if (dev_ui.live_scene.light_count >= LIGHT_PLACED_MAX) {
        dev_ui_set_status_flash("MAX 32 PLACED LIGHTS");
        return false;
    }

    int si = lighting_scene_find_source(&dev_ui.live_scene, tuning->name);
    if (si < 0 || !sources_tuning_equal(&dev_ui.live_scene.sources[si], tuning)) {
        if (dev_ui.live_scene.source_count >= LIGHT_GROUPS_MAX) {
            dev_ui_set_status_flash("MAX 16 LIGHT GROUPS");
            return false;
        }
        char uname[20];
        make_unique_source_name(tuning->name, uname, sizeof uname);
        si = dev_ui.live_scene.source_count++;
        dev_ui.live_scene.sources[si] = *tuning;
        snprintf(dev_ui.live_scene.sources[si].name, sizeof dev_ui.live_scene.sources[si].name, "%s", uname);
        dev_ui.source_baselines[si] = dev_ui.live_scene.sources[si];
    }

    float wx = 128.0f, wy = 112.0f;
    if (offset_from_selected && dev_ui.selected_light >= 0 && dev_ui.selected_light < dev_ui.live_scene.light_count) {
        wx = dev_ui.live_scene.lights[dev_ui.selected_light].wx + 16.0f;
        wy = dev_ui.live_scene.lights[dev_ui.selected_light].wy + 8.0f;
        if (in_world_scene()) {
            wx = wrap_world_f(wx, (float)WORLD_WIDTH);
            wy = wrap_world_f(wy, (float)WORLD_HEIGHT);
        } else {
            wx = dev_clampf(wx, -512.0f, 4096.0f);
            wy = dev_clampf(wy, -512.0f, 4096.0f);
        }
    } else {
        picture_to_world((float)view.margin + (float)SCREEN_WIDTH * 0.5f,
                         (float)picture_rows_above() + (float)SCREEN_LINES * 0.5f,
                         &wx, &wy);
    }

    int li = dev_ui.live_scene.light_count++;
    dev_ui.live_scene.lights[li] = (PlacedLight){
        .wx = wx, .wy = wy,
        .radius_scale = radius_scale, .intensity_scale = intensity_scale,
        .phase = (float)li * 0.7f,
        .casts_shadows = casts_shadows, .jitter = jitter
    };
    snprintf(dev_ui.live_scene.lights[li].source_name, sizeof dev_ui.live_scene.lights[li].source_name,
             "%s", dev_ui.live_scene.sources[si].name);
    if (only_when != NULL && only_when[0] != '\0') {
        bool neg = (only_when[0] == '!');
        if (lighting_scene_find_state(&dev_ui.live_scene, neg ? (only_when + 1) : only_when) >= 0) {
            snprintf(dev_ui.live_scene.lights[li].only_when,
                     sizeof dev_ui.live_scene.lights[li].only_when, "%s", only_when);
        }
    } else if (dev_ui.preview_state >= 0 && dev_ui.preview_state < dev_ui.live_scene.state_count) {
        snprintf(dev_ui.live_scene.lights[li].only_when, sizeof dev_ui.live_scene.lights[li].only_when,
                 "%s", dev_ui.live_scene.states[dev_ui.preview_state].id);
    }

    dev_ui.selected_source = si;
    dev_ui.selected_light = li;
    dev_ui.guides_on = true;
    dev_ui.place_mode = true;
    dev_ui.active_slider = -1;
    dev_ui.dirty = true;
    return true;
}

void dev_ui_add_new_light(void)
{
    LightSourceTuning t = {
        .name = "LIGHT",
        .shape = NSHVC_LIGHT_POINT,
        .r = 1.00f, .g = 0.84f, .b = 0.56f,
        .core_r = 1.00f, .core_g = 0.96f, .core_b = 0.82f,
        .radius = 96.0f, .inner_radius = 8.0f,
        .intensity = 1.35f, .falloff = 1.70f, .flicker_amt = 0.00f, .core_intensity = 0.16f,
        .dir_angle = 90.0f, .cone_deg = 60.0f, .width = 28.0f,
        .shaft_motion = LIGHT_SHAFT_MOTION_AUTO, .shaft_blur = 0.45f, .shaft_uv_scale = 1.0f
    };
    for (int n = 1; n <= 99; n++) {
        snprintf(t.name, sizeof t.name, "LIGHT %d", n);
        if (lighting_scene_find_source(&dev_ui.live_scene, t.name) < 0) {
            break;
        }
    }
    if (add_light_from_tuning(&t, 1.0f, 1.0f, true, false, "", false)) {
        dev_ui_set_status_flash("ADDED NEW LIGHT");
    }
}

void dev_ui_copy_selected_light(void)
{
    if (dev_ui.live_scene.source_count <= 0 ||
        dev_ui.selected_source < 0 || dev_ui.selected_source >= dev_ui.live_scene.source_count) {
        return;
    }
    dev_ui.clipboard.valid = true;
    dev_ui.clipboard.source = dev_ui.live_scene.sources[dev_ui.selected_source];
    dev_ui.clipboard.radius_scale = 1.0f;
    dev_ui.clipboard.intensity_scale = 1.0f;
    dev_ui.clipboard.has_angle = false;
    dev_ui.clipboard.dir_angle = dev_ui.clipboard.source.dir_angle;
    dev_ui.clipboard.has_shaft_mirror = false;
    dev_ui.clipboard.shaft_mirror = dev_ui.clipboard.source.shaft_mirror;
    dev_ui.clipboard.has_shaft_offset = false;
    dev_ui.clipboard.shaft_uv_offset = dev_ui.clipboard.source.shaft_uv_offset;
    dev_ui.clipboard.casts_shadows = true;
    dev_ui.clipboard.jitter = false;
    dev_ui.clipboard.only_when[0] = '\0';
    const char *sname = dev_ui.clipboard.source.name;
    if (dev_ui.selected_light >= 0 && dev_ui.selected_light < dev_ui.live_scene.light_count &&
        strcmp(dev_ui.live_scene.lights[dev_ui.selected_light].source_name, sname) == 0) {
        const PlacedLight *pl = &dev_ui.live_scene.lights[dev_ui.selected_light];
        dev_ui.clipboard.radius_scale = pl->radius_scale;
        dev_ui.clipboard.intensity_scale = pl->intensity_scale;
        dev_ui.clipboard.has_angle = pl->has_angle;
        dev_ui.clipboard.dir_angle = pl->dir_angle;
        dev_ui.clipboard.has_shaft_mirror = pl->has_shaft_mirror;
        dev_ui.clipboard.shaft_mirror = pl->shaft_mirror;
        dev_ui.clipboard.has_shaft_offset = pl->has_shaft_offset;
        dev_ui.clipboard.shaft_uv_offset = pl->shaft_uv_offset;
        dev_ui.clipboard.casts_shadows = pl->casts_shadows;
        dev_ui.clipboard.jitter = pl->jitter;
        snprintf(dev_ui.clipboard.only_when, sizeof dev_ui.clipboard.only_when, "%s", pl->only_when);
    }
    char msg[44];
    snprintf(msg, sizeof msg, "COPIED: %.26s", dev_ui.clipboard.source.name);
    dev_ui_set_status_flash(msg);
}

void dev_ui_paste_new_light(void)
{
    if (!dev_ui.clipboard.valid) {
        return;
    }
    if (add_light_from_tuning(&dev_ui.clipboard.source, dev_ui.clipboard.radius_scale,
                              dev_ui.clipboard.intensity_scale, dev_ui.clipboard.casts_shadows,
                              dev_ui.clipboard.jitter, dev_ui.clipboard.only_when, true)) {
        if (dev_ui.clipboard.has_angle && dev_ui.selected_light >= 0 &&
            dev_ui.selected_light < dev_ui.live_scene.light_count) {
            dev_ui.live_scene.lights[dev_ui.selected_light].has_angle = true;
            dev_ui.live_scene.lights[dev_ui.selected_light].dir_angle = dev_ui.clipboard.dir_angle;
        }
        if (dev_ui.clipboard.has_shaft_mirror && dev_ui.selected_light >= 0 &&
            dev_ui.selected_light < dev_ui.live_scene.light_count) {
            dev_ui.live_scene.lights[dev_ui.selected_light].has_shaft_mirror = true;
            dev_ui.live_scene.lights[dev_ui.selected_light].shaft_mirror = dev_ui.clipboard.shaft_mirror;
        }
        if (dev_ui.clipboard.has_shaft_offset && dev_ui.selected_light >= 0 &&
            dev_ui.selected_light < dev_ui.live_scene.light_count) {
            dev_ui.live_scene.lights[dev_ui.selected_light].has_shaft_offset = true;
            dev_ui.live_scene.lights[dev_ui.selected_light].shaft_uv_offset = dev_ui.clipboard.shaft_uv_offset;
        }
        char msg[44];
        snprintf(msg, sizeof msg, "PASTED: %.26s", dev_ui.clipboard.source.name);
        dev_ui_set_status_flash(msg);
    }
}

static void apply_tuning_to_selected(const LightSourceTuning *tuning, bool casts_shadows, bool jitter,
                                     const char *flash_prefix)
{
    if (dev_ui.live_scene.source_count <= 0 ||
        dev_ui.selected_source < 0 || dev_ui.selected_source >= dev_ui.live_scene.source_count) {
        return;
    }
    char keep_name[20];
    snprintf(keep_name, sizeof keep_name, "%s", dev_ui.live_scene.sources[dev_ui.selected_source].name);
    dev_ui.live_scene.sources[dev_ui.selected_source] = *tuning;
    snprintf(dev_ui.live_scene.sources[dev_ui.selected_source].name,
             sizeof dev_ui.live_scene.sources[dev_ui.selected_source].name, "%s", keep_name);
    if (dev_ui.selected_light >= 0 && dev_ui.selected_light < dev_ui.live_scene.light_count &&
        strcmp(dev_ui.live_scene.lights[dev_ui.selected_light].source_name, keep_name) == 0) {
        dev_ui.live_scene.lights[dev_ui.selected_light].casts_shadows = casts_shadows;
        dev_ui.live_scene.lights[dev_ui.selected_light].jitter = jitter;
    }
    dev_ui.active_slider = -1;
    char msg[44];
    snprintf(msg, sizeof msg, "%s: %.25s", flash_prefix, tuning->name);
    dev_ui_set_status_flash(msg);
}

void dev_ui_paste_onto_selected_light(void)
{
    if (!dev_ui.clipboard.valid) {
        return;
    }
    apply_tuning_to_selected(&dev_ui.clipboard.source, dev_ui.clipboard.casts_shadows,
                             dev_ui.clipboard.jitter, "APPLIED");
}

int dev_ui_count_templates_in_era(int era)
{
    int total = lighting_config_light_template_count();
    int n = 0;
    for (int i = 0; i < total; i++) {
        if (lighting_config_light_template_at(i)->era_index == era) {
            n++;
        }
    }
    return n;
}

const LightTemplate *dev_ui_nth_template_in_era(int era, int slot)
{
    int total = lighting_config_light_template_count();
    int n = 0;
    for (int i = 0; i < total; i++) {
        const LightTemplate *lt = lighting_config_light_template_at(i);
        if (lt->era_index == era) {
            if (n == slot) {
                return lt;
            }
            n++;
        }
    }
    return total > 0 ? lighting_config_light_template_at(0) : NULL;
}

void dev_ui_cycle_preset_era(int delta)
{
    for (int step = 0; step < LIGHT_ERA_COUNT; step++) {
        dev_ui.preset_era = (dev_ui.preset_era + delta + LIGHT_ERA_COUNT) % LIGHT_ERA_COUNT;
        if (dev_ui_count_templates_in_era(dev_ui.preset_era) > 0) {
            break;
        }
    }
    dev_ui.preset_era_slot = 0;
    dev_ui.dirty = true;
}

void dev_ui_cycle_preset_slot(int delta)
{
    int n = dev_ui_count_templates_in_era(dev_ui.preset_era);
    if (n <= 0) {
        return;
    }
    dev_ui.preset_era_slot = (dev_ui.preset_era_slot + delta + n) % n;
    dev_ui.dirty = true;
}

void dev_ui_add_preset_light(void)
{
    int n = dev_ui_count_templates_in_era(dev_ui.preset_era);
    if (n <= 0) {
        return;
    }
    if (dev_ui.preset_era_slot >= n) {
        dev_ui.preset_era_slot = 0;
    }
    const LightTemplate *lt = dev_ui_nth_template_in_era(dev_ui.preset_era, dev_ui.preset_era_slot);
    if (lt == NULL) {
        return;
    }
    LightSourceTuning linked;
    lighting_source_apply_template(&linked, lt, false);
    if (add_light_from_tuning(&linked, 1.0f, 1.0f, lt->casts_shadows, lt->jitter, "", false)) {
        char msg[44];
        snprintf(msg, sizeof msg, "ADDED: %.28s", lt->tuning.name);
        dev_ui_set_status_flash(msg);
    }
}

void dev_ui_apply_preset_light(void)
{
    int n = dev_ui_count_templates_in_era(dev_ui.preset_era);
    if (n <= 0) {
        return;
    }
    if (dev_ui.preset_era_slot >= n) {
        dev_ui.preset_era_slot = 0;
    }
    const LightTemplate *lt = dev_ui_nth_template_in_era(dev_ui.preset_era, dev_ui.preset_era_slot);
    if (lt == NULL) {
        return;
    }
    LightSourceTuning linked;
    lighting_source_apply_template(&linked, lt, false);
    apply_tuning_to_selected(&linked, lt->casts_shadows, lt->jitter, "PRESET");
}

void dev_ui_delete_selected_light(void)
{
    if (dev_ui.live_scene.source_count <= 0 ||
        dev_ui.selected_source < 0 || dev_ui.selected_source >= dev_ui.live_scene.source_count) {
        return;
    }
    char sname[20];
    snprintf(sname, sizeof sname, "%s", dev_ui.live_scene.sources[dev_ui.selected_source].name);

    int placed_for_src = 0;
    for (int i = 0; i < dev_ui.live_scene.light_count; i++) {
        if (strcmp(dev_ui.live_scene.lights[i].source_name, sname) == 0) {
            placed_for_src++;
        }
    }

    if (placed_for_src > 1 && dev_ui.selected_light >= 0 && dev_ui.selected_light < dev_ui.live_scene.light_count &&
        strcmp(dev_ui.live_scene.lights[dev_ui.selected_light].source_name, sname) == 0) {
        for (int i = dev_ui.selected_light; i + 1 < dev_ui.live_scene.light_count; i++) {
            dev_ui.live_scene.lights[i] = dev_ui.live_scene.lights[i + 1];
        }
        dev_ui.live_scene.light_count--;
        dev_ui_sync_selected_light();
    } else {
        int dst = 0;
        for (int i = 0; i < dev_ui.live_scene.light_count; i++) {
            if (strcmp(dev_ui.live_scene.lights[i].source_name, sname) != 0) {
                dev_ui.live_scene.lights[dst++] = dev_ui.live_scene.lights[i];
            }
        }
        dev_ui.live_scene.light_count = dst;

        dst = 0;
        for (int i = 0; i < dev_ui.live_scene.tile_rule_count; i++) {
            if (strcmp(dev_ui.live_scene.tile_rules[i].source_name, sname) != 0) {
                dev_ui.live_scene.tile_rules[dst++] = dev_ui.live_scene.tile_rules[i];
            }
        }
        dev_ui.live_scene.tile_rule_count = dst;

        for (int i = dev_ui.selected_source; i + 1 < dev_ui.live_scene.source_count; i++) {
            dev_ui.live_scene.sources[i] = dev_ui.live_scene.sources[i + 1];
            dev_ui.source_baselines[i] = dev_ui.source_baselines[i + 1];
        }
        dev_ui.live_scene.source_count--;
        if (dev_ui.selected_source >= dev_ui.live_scene.source_count) {
            dev_ui.selected_source = dev_ui.live_scene.source_count > 0 ? dev_ui.live_scene.source_count - 1 : 0;
        }
        if (dev_ui.live_scene.source_count == 0) {
            dev_ui.place_mode = false;
        }
        dev_ui_sync_selected_light();
    }
    dev_ui.drag_light = -1;
    dev_ui.drag_tile_rule = -1;
    dev_ui.aiming_light = false;
    dev_ui.active_slider = -1;
    dev_ui.dirty = true;
}

void dev_ui_cycle_selected_light_only_when(void)
{
    if (dev_ui.live_scene.state_count <= 0 ||
        dev_ui.selected_source < 0 || dev_ui.selected_source >= dev_ui.live_scene.source_count) {
        return;
    }
    /* Cycle order: "", states[0].id, !states[0].id, states[1].id, !states[1].id, ... */
    int total = 1 + dev_ui.live_scene.state_count * 2;
    const char *cur = dev_ui_selected_source_only_when();
    int cur_slot = 0;
    if (cur[0] != '\0') {
        bool neg = (cur[0] == '!');
        int si = lighting_scene_find_state(&dev_ui.live_scene, neg ? (cur + 1) : cur);
        if (si >= 0) {
            cur_slot = 1 + si * 2 + (neg ? 1 : 0);
        }
    }
    int next_slot = (cur_slot + 1) % total;
    char next_cond[32];
    if (next_slot == 0) {
        next_cond[0] = '\0';
    } else {
        int si = (next_slot - 1) / 2;
        bool neg = ((next_slot - 1) % 2) != 0;
        snprintf(next_cond, sizeof next_cond, "%s%s", neg ? "!" : "", dev_ui.live_scene.states[si].id);
    }

    const char *sname = dev_ui.live_scene.sources[dev_ui.selected_source].name;
    if (dev_ui.selected_light >= 0 && dev_ui.selected_light < dev_ui.live_scene.light_count &&
        strcmp(dev_ui.live_scene.lights[dev_ui.selected_light].source_name, sname) == 0) {
        snprintf(dev_ui.live_scene.lights[dev_ui.selected_light].only_when,
                 sizeof dev_ui.live_scene.lights[dev_ui.selected_light].only_when, "%s", next_cond);
    } else {
        bool any_placed = false;
        for (int i = 0; i < dev_ui.live_scene.light_count; i++) {
            if (strcmp(dev_ui.live_scene.lights[i].source_name, sname) == 0) {
                snprintf(dev_ui.live_scene.lights[i].only_when,
                         sizeof dev_ui.live_scene.lights[i].only_when, "%s", next_cond);
                any_placed = true;
            }
        }
        if (!any_placed) {
            for (int ri = 0; ri < dev_ui.live_scene.tile_rule_count; ri++) {
                if (strcmp(dev_ui.live_scene.tile_rules[ri].source_name, sname) == 0) {
                    snprintf(dev_ui.live_scene.tile_rules[ri].only_when,
                             sizeof dev_ui.live_scene.tile_rules[ri].only_when, "%s", next_cond);
                }
            }
        }
    }
    dev_ui.dirty = true;
}

bool dev_ui_selected_light_casts_shadows(bool *out_has_target)
{
    if (out_has_target != NULL) {
        *out_has_target = false;
    }
    if (dev_ui.live_scene.source_count <= 0 ||
        dev_ui.selected_source < 0 || dev_ui.selected_source >= dev_ui.live_scene.source_count) {
        return false;
    }
    const char *sname = dev_ui.live_scene.sources[dev_ui.selected_source].name;
    if (dev_ui.selected_light >= 0 && dev_ui.selected_light < dev_ui.live_scene.light_count &&
        strcmp(dev_ui.live_scene.lights[dev_ui.selected_light].source_name, sname) == 0) {
        if (out_has_target != NULL) *out_has_target = true;
        return dev_ui.live_scene.lights[dev_ui.selected_light].casts_shadows;
    }
    for (int i = 0; i < dev_ui.live_scene.light_count; i++) {
        if (strcmp(dev_ui.live_scene.lights[i].source_name, sname) == 0) {
            if (out_has_target != NULL) *out_has_target = true;
            return dev_ui.live_scene.lights[i].casts_shadows;
        }
    }
    for (int ri = 0; ri < dev_ui.live_scene.tile_rule_count; ri++) {
        if (strcmp(dev_ui.live_scene.tile_rules[ri].source_name, sname) == 0) {
            if (out_has_target != NULL) *out_has_target = true;
            return dev_ui.live_scene.tile_rules[ri].casts_shadows;
        }
    }
    return false;
}

void dev_ui_toggle_selected_light_shadows(void)
{
    if (dev_ui.live_scene.source_count <= 0 ||
        dev_ui.selected_source < 0 || dev_ui.selected_source >= dev_ui.live_scene.source_count) {
        return;
    }
    const char *sname = dev_ui.live_scene.sources[dev_ui.selected_source].name;
    bool found = false;
    bool next = false;

    if (dev_ui.selected_light >= 0 && dev_ui.selected_light < dev_ui.live_scene.light_count &&
        strcmp(dev_ui.live_scene.lights[dev_ui.selected_light].source_name, sname) == 0) {
        PlacedLight *pl = &dev_ui.live_scene.lights[dev_ui.selected_light];
        pl->casts_shadows = !pl->casts_shadows;
        next = pl->casts_shadows;
        found = true;
    } else {
        for (int i = 0; i < dev_ui.live_scene.light_count; i++) {
            if (strcmp(dev_ui.live_scene.lights[i].source_name, sname) == 0) {
                PlacedLight *pl = &dev_ui.live_scene.lights[i];
                pl->casts_shadows = !pl->casts_shadows;
                next = pl->casts_shadows;
                found = true;
                break;
            }
        }
    }
    if (!found) {
        for (int ri = 0; ri < dev_ui.live_scene.tile_rule_count; ri++) {
            if (strcmp(dev_ui.live_scene.tile_rules[ri].source_name, sname) == 0) {
                if (!found) {
                    next = !dev_ui.live_scene.tile_rules[ri].casts_shadows;
                    found = true;
                }
                dev_ui.live_scene.tile_rules[ri].casts_shadows = next;
            }
        }
    }
    if (!found) {
        return;
    }
    dev_ui_set_status_flash(next ? "LIGHT SHADOWS: ON" : "LIGHT SHADOWS: OFF");
    dev_ui.dirty = true;
}

void dev_ui_cycle_preview_state(int delta)
{
    if (dev_ui.live_scene.state_count <= 0) {
        dev_ui.preview_state = DEV_STATE_AUTO;
        return;
    }
    /* Order: AUTO (-2), BASE (-1), state 0, ..., state N-1 */
    int total = 2 + dev_ui.live_scene.state_count;
    int slot = dev_ui.preview_state + 2;
    if (slot < 0 || slot >= total) {
        slot = 0;
    }
    slot = (slot + delta + total) % total;
    dev_ui.preview_state = slot - 2;
    dev_ui.active_slider = -1;
    dev_ui.dirty = true;
}

void dev_ui_cycle_default_preset(int delta)
{
    LightingGlobal *g = lighting_config_global();
    int n = lighting_config_preset_count();
    if (n <= 0) {
        return;
    }
    int cur = lighting_config_find_preset(g->default_preset);
    if (cur < 0) {
        cur = 0;
    }
    int next = (cur + delta + n) % n;
    const LightingPreset *p = lighting_config_preset_at(next);
    snprintf(g->default_preset, sizeof g->default_preset, "%s", p->id);
    dev_ui.dirty = true;
}

void dev_ui_cycle_scene_preset(int delta)
{
    int n = lighting_config_preset_count();
    if (n <= 0) {
        return;
    }
    int esi = dev_ui_editing_state_index();
    const char *cur_id = (esi >= 0) ? dev_ui.live_scene.states[esi].preset_id : dev_ui.live_scene.preset_id;
    int cur = lighting_config_find_preset(cur_id);
    if (cur < 0) {
        cur = delta > 0 ? -1 : 0;
    }
    int next = (cur + delta + n) % n;
    if (esi >= 0) {
        lighting_state_apply_preset(&dev_ui.live_scene.states[esi], next);
    } else {
        lighting_scene_apply_preset(&dev_ui.live_scene, next);
    }
    dev_ui.dirty = true;
}
