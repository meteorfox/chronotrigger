/*
 * picture_lighting.c: data-driven 2D lighting director for Chrono Trigger.
 *
 * Strictly light-source driven: only real world light sources (campfires, torches, flames, candles,
 * lit windows, sun, moon) emit light, never the party. Driven entirely by TOML-backed global,
 * preset, and per-scene configs (lighting_config.h) plus live in-game editor overrides (dev_lighting_ui.h).
 * Keeps no gameplay state (excluded from state/run-ahead in CMakeLists.txt).
 */
#include <math.h>
#include <string.h>

#include "field/field_map.h"
#ifdef CT_LIGHTING_EDITOR
#include "lighting/dev_lighting_ui.h"
#endif
#include "lighting/lighting.h"
#include "lighting/lighting_config.h"
#include "lighting/lighting_particles.h"
#include "lighting/lighting_scene_internal.h"
#include "nshvc/nshvc.h"
#include "system/game.h"
#include "system/settings.h"
#include "video/picture.h"
#include "video/view.h"
#include "world/world.h"
#include "world/world_map.h"

static const float DEG_TO_RAD = 0.01745329252f;

static float lerpf(float a, float b, float t)
{
    return a + (b - a) * t;
}

static float lerp_angle_deg(float a, float b, float t)
{
    float diff = fmodf(b - a + 540.0f, 360.0f) - 180.0f;
    float r = fmodf(a + diff * t, 360.0f);
    return r < 0.0f ? r + 360.0f : r;
}

/* Layered organic fire flicker: slow breath + medium dance + subtle crackle. */
static float fire_flicker(double t, float phase, float amount)
{
    float s = (float)t + phase;
    float wave = 0.055f * sinf(s * 7.3f)
               + 0.040f * sinf(s * 16.1f + 1.3f)
               + 0.025f * sinf(s * 29.7f + 2.7f);
    return 1.0f + wave * amount;
}

/* Synchronized specular rim shimmer: steady lights return 1.0; flickering flames drive a lively
   shimmering edge reflection in sync with flame flares plus high-frequency crackle sparks. */
static float fire_rim_shimmer(double t, float phase, float amount)
{
    if (amount <= 0.001f) {
        return 1.0f;
    }
    float s = (float)t + phase;
    float primary = 0.24f * sinf(s * 7.3f)
                  + 0.20f * sinf(s * 16.1f + 1.3f)
                  + 0.16f * sinf(s * 29.7f + 2.7f);
    float spark = 0.14f * sinf(s * 43.3f + 0.8f) * sinf(s * 11.9f + 2.1f);
    return ls_clampf(1.0f + (primary + spark) * amount, 0.25f, 2.20f);
}

static uint8_t source_light_flags(const LightSourceTuning *src)
{
    uint8_t fl = 0;
    if (src->floor_up)   fl |= NSHVC_PLIGHT_FLOOR_UP;
    if (src->sigil_glow) fl |= NSHVC_PLIGHT_SIGIL_GLOW;
    return fl;
}

/* ---- Optional In-Game Editor Hooks ---- */

#ifdef CT_LIGHTING_EDITOR
static const LightingScene *sync_scene_for_place(u16 place)
{
    return dev_lighting_sync_scene(place);
}
static int preview_state_mode(void) { return dev_lighting_preview_state(); }
static void report_live_state_mask(u32 mask) { dev_lighting_set_live_state_mask(mask); }
static bool editor_guides_on(void) { return dev_lighting_guides_on(); }
static bool editor_is_open(void) { return dev_lighting_is_open(); }
#else
static const LightingScene *sync_scene_for_place(u16 place)
{
    static LightingScene cached;
    static u16 cached_place = 0xFFFF;
    if (cached_place != place) {
        lighting_config_load_scene(place, &cached);
        cached_place = place;
    }
    return &cached;
}
static int preview_state_mode(void) { return LS_STATE_PREVIEW_AUTO; }
static void report_live_state_mask(u32 mask) { (void)mask; }
static bool editor_guides_on(void) { return false; }
static bool editor_is_open(void) { return false; }
#endif

/* ---- Generic Data-Driven Scene Lighting Builder ---- */

static void build_scene_lighting(nshvc_lighting *L,
                                 nshvc_point_light *lights, uint32_t *light_count,
                                 nshvc_shadow_caster *shadows, uint32_t *shadow_count,
                                 float smooth_w[LIGHT_STATES_MAX],
                                 const LightingScene *S, const LightingGlobal *G, double t, bool world)
{
    float pic_w = (float)(SCREEN_WIDTH + view.margin * 2);
    float pic_h = (float)(SCREEN_LINES + picture_rows_above() * 2);
    bool tilted = world && ls_world_tilted();

    memset(smooth_w, 0, sizeof(float) * LIGHT_STATES_MAX);
    u32 live_mask = 0;
    ls_update_scene_states(S, pic_w, pic_h, t, preview_state_mode(), smooth_w, &live_mask);
    report_live_state_mask(live_mask);

    /* Blend base [scene] mood with any active/transitioning [[states]]. */
    float ambient_r        = S->ambient_r;
    float ambient_g        = S->ambient_g;
    float ambient_b        = S->ambient_b;
    float dir_r            = S->dir_r;
    float dir_g            = S->dir_g;
    float dir_b            = S->dir_b;
    float dir_intensity    = S->dir_intensity;
    float dir_angle        = S->dir_angle;
    float dir_shadow_scale = S->dir_shadow_scale;
    float warmth_lift      = S->warmth_lift;
    int   shadow_style     = S->shadow_style;
    float shadow_opacity   = S->shadow_opacity;
    float shadow_length    = S->shadow_length;
    float shadow_softness  = S->shadow_softness;
    float rim_strength     = S->rim_strength;
    float body_shade       = S->body_shade;
    float contact_ao       = S->contact_ao;
    float cloud_shadow     = S->cloud_shadow;
    float water_shimmer    = S->water_shimmer;

    for (int i = 0; i < S->state_count && i < LIGHT_STATES_MAX; i++) {
        float w = smooth_w[i];
        if (w <= 0.001f) {
            continue;
        }
        const LightingState *st = &S->states[i];
        u32 m = st->mood_mask;
        if (m & LIGHT_MOOD_AMBIENT) {
            ambient_r = lerpf(ambient_r, st->ambient_r, w);
            ambient_g = lerpf(ambient_g, st->ambient_g, w);
            ambient_b = lerpf(ambient_b, st->ambient_b, w);
        }
        if (m & LIGHT_MOOD_DIR_COLOR) {
            dir_r = lerpf(dir_r, st->dir_r, w);
            dir_g = lerpf(dir_g, st->dir_g, w);
            dir_b = lerpf(dir_b, st->dir_b, w);
        }
        if (m & LIGHT_MOOD_DIR_INTENSITY)   dir_intensity    = lerpf(dir_intensity, st->dir_intensity, w);
        if (m & LIGHT_MOOD_DIR_ANGLE)       dir_angle        = lerp_angle_deg(dir_angle, st->dir_angle, w);
        if (m & LIGHT_MOOD_DIR_SHADOW_SCL)  dir_shadow_scale = lerpf(dir_shadow_scale, st->dir_shadow_scale, w);
        if (m & LIGHT_MOOD_WARMTH_LIFT)     warmth_lift      = lerpf(warmth_lift, st->warmth_lift, w);
        if ((m & LIGHT_MOOD_SHADOW_STYLE) && w >= 0.5f) shadow_style = st->shadow_style;
        if (m & LIGHT_MOOD_SHADOW_OPACITY)  shadow_opacity   = lerpf(shadow_opacity, st->shadow_opacity, w);
        if (m & LIGHT_MOOD_SHADOW_LENGTH)   shadow_length    = lerpf(shadow_length, st->shadow_length, w);
        if (m & LIGHT_MOOD_SHADOW_SOFTNESS) shadow_softness  = lerpf(shadow_softness, st->shadow_softness, w);
        if (m & LIGHT_MOOD_RIM_STRENGTH)    rim_strength     = lerpf(rim_strength, st->rim_strength, w);
        if (m & LIGHT_MOOD_BODY_SHADE)      body_shade       = lerpf(body_shade, st->body_shade, w);
        if (m & LIGHT_MOOD_CONTACT_AO)      contact_ao       = lerpf(contact_ao, st->contact_ao, w);
        if (m & LIGHT_MOOD_CLOUD_SHADOW)    cloud_shadow     = lerpf(cloud_shadow, st->cloud_shadow, w);
        if (m & LIGHT_MOOD_WATER_SHIMMER)   water_shimmer    = lerpf(water_shimmer, st->water_shimmer, w);
    }

    float rad_angle = dir_angle * DEG_TO_RAD;
    L->ambient_r = ls_clampf(ambient_r + G->ambient_lift, 0.0f, 1.0f);
    L->ambient_g = ls_clampf(ambient_g + G->ambient_lift, 0.0f, 1.0f);
    L->ambient_b = ls_clampf(ambient_b + G->ambient_lift, 0.0f, 1.0f);
    L->dir_x = cosf(rad_angle);
    L->dir_y = sinf(rad_angle);
    L->dir_r = dir_r;
    L->dir_g = dir_g;
    L->dir_b = dir_b;
    L->dir_intensity = dir_intensity;
    L->dir_shadow_scale = dir_shadow_scale;
    L->dir_casts_shadows = tilted ? 0 : 1;
    L->shadow_style = (uint8_t)shadow_style;
    L->shadow_length = shadow_length;
    L->shadow_softness = shadow_softness;
    L->rim_strength = ls_clampf(rim_strength * G->rim_scale, 0.0f, 2.0f);
    L->body_shade = body_shade;
    L->contact_ao = contact_ao;
    L->warmth_lift = warmth_lift;
    if (world) {
        L->lit_layers = NSHVC_LIGHT_ALL;
        /* Never cast shadows onto BG3 floating clouds (or below-island clouds in Zeal); disable during Mode 7. */
        L->shadow_layers = tilted ? 0
                         : (world_is(WORLD_OVER_CLOUDS) || S->shadow_bg2_only) ? NSHVC_LIGHT_BG2
                         : (NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2);
        if (!tilted) {
            float mx = (float)world_map.layers[1].x + (float)picture.layer[LAYER_2].scroll_x_part / 256.0f
                     - (float)view.margin;
            float my = (float)world_map.layers[1].y + (float)picture.layer[LAYER_2].scroll_y_part / 256.0f
                     - (float)picture_rows_above();
            /* Sync cloud shadow drift velocity directly to WorldLayer3Drift (-0.25 X, +0.125 Y dots/frame). */
            float cx = fmodf(mx - (float)(t * 15.0) + L->dir_x * 28.0f, 512.0f);
            float cy = fmodf(my + (float)(t * 7.5)  + L->dir_y * 28.0f, 512.0f);
            if (cx < 0.0f) cx += 512.0f;
            if (cy < 0.0f) cy += 512.0f;
            L->cloud_shadow = ls_clampf(cloud_shadow, 0.0f, 1.0f);
            L->cloud_offset_x = cx;
            L->cloud_offset_y = cy;
            L->water_shimmer = ls_clampf(water_shimmer, 0.0f, 1.0f);
            L->map_offset_x = mx;
            L->map_offset_y = my;
            L->time_sec = (float)t;
        }
    } else if (S->indoor) {
        L->lit_layers = (uint8_t)(NSHVC_LIGHT_ALL & ~NSHVC_LIGHT_BACKDROP);
        L->shadow_layers = S->shadow_bg2_only
                         ? NSHVC_LIGHT_BG2
                         : (NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2);
    } else {
        L->lit_layers = NSHVC_LIGHT_ALL;
        L->shadow_layers = S->shadow_bg2_only
                         ? (NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP)
                         : (NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP);
    }

    if (tilted) {
        /* Mode 7 tilted overworld cutscene: era ambient + directional mood only, skip flat 2D lights/shadows. */
        return;
    }

    float light_mul = G->light_scale;
    float shadow_op = ls_clampf(shadow_opacity * G->shadow_strength, 0.0f, 1.0f);

    /* Deferred core-glow sub-lights so every primary light gets a slot before cores fill remaining budget. */
    nshvc_point_light cores[NSHVC_LIGHTS_MAX];
    uint32_t core_count = 0;

    /* 1. World-space placed lights ([[lights]]). */
    for (int i = 0; i < S->light_count && *light_count < NSHVC_LIGHTS_MAX; i++) {
        const PlacedLight *pl = &S->lights[i];
        int sidx = lighting_scene_find_source(S, pl->source_name);
        if (sidx < 0) {
            continue;
        }
        const LightSourceTuning *src = &S->sources[sidx];

        float fade = ls_eval_only_when_weight(S, pl->only_when, smooth_w);
        if (!world && pl->fade_scroll_y0 > pl->fade_scroll_y1) {
            float sf = (pl->fade_scroll_y0 - (float)MapLayerY(&field_map.layers[LAYER_1]))
                     / (pl->fade_scroll_y0 - pl->fade_scroll_y1);
            fade *= ls_clampf(sf, 0.0f, 1.0f);
        }
        if (fade <= 0.001f) {
            continue;
        }

        float lx = ls_scene_world_to_pic_x(world, pl->wx);
        float ly = ls_scene_world_to_pic_y(world, pl->wy);
        float r_base = src->radius * pl->radius_scale;
        if (lx < -r_base || lx > pic_w + r_base || ly < -r_base || ly > pic_h + r_base) {
            continue;
        }

        float flk = fire_flicker(t, pl->phase, src->flicker_amt);
        float shm = fire_rim_shimmer(t, pl->phase, src->flicker_amt);
        float jx = pl->jitter ? (0.9f * src->flicker_amt * sinf((float)(t * 13.7 + pl->phase))) : 0.0f;
        float jy = pl->jitter ? (0.6f * src->flicker_amt * cosf((float)(t * 17.3 + pl->phase))) : 0.0f;
        /* On bright flame peaks, shift flickering fire light smoothly toward its hotter core color. */
        float peak = (src->flicker_amt > 0.05f && src->core_intensity > 0.001f)
                   ? ls_clampf((flk - 0.98f) / 0.14f, 0.0f, 1.0f) : 0.0f;
        float peak_blend = peak * 0.55f;
        float lr = lerpf(src->r, src->core_r, peak_blend);
        float lg = lerpf(src->g, src->core_g, peak_blend);
        float lb = lerpf(src->b, src->core_b, peak_blend);

        uint8_t sflags = source_light_flags(src);
        uint8_t sshape = (src->shape >= NSHVC_LIGHT_POINT && src->shape <= NSHVC_LIGHT_AREA)
                       ? (uint8_t)src->shape : (uint8_t)NSHVC_LIGHT_POINT;
        lights[(*light_count)++] = (nshvc_point_light){
            .x = lx + jx,
            .y = ly + jy,
            .radius = r_base * (0.97f + 0.03f * flk),
            .inner_radius = src->inner_radius * pl->radius_scale,
            .r = lr, .g = lg, .b = lb,
            .intensity = src->intensity * pl->intensity_scale * light_mul * flk * fade,
            .falloff = src->falloff,
            .casts_shadows = pl->casts_shadows ? 1 : 0,
            .flags = sflags,
            .shape = sshape,
            .shimmer = shm,
            .dir_angle = src->dir_angle,
            .cone_deg = src->cone_deg,
            .width = src->width * pl->radius_scale
        };

        if (src->core_intensity > 0.001f && core_count < NSHVC_LIGHTS_MAX) {
            float core_flk = (src->flicker_amt > 0.05f) ? (flk * (0.90f + 0.25f * peak)) : flk;
            cores[core_count++] = (nshvc_point_light){
                .x = lx + jx * 0.5f,
                .y = ly + (pl->jitter ? -2.0f : 0.0f) + jy * 0.5f,
                .radius = r_base * 0.36f * (0.95f + 0.05f * flk),
                .inner_radius = src->inner_radius * pl->radius_scale * 0.70f,
                .r = src->core_r, .g = src->core_g, .b = src->core_b,
                .intensity = src->core_intensity * pl->intensity_scale * light_mul * core_flk * fade,
                .falloff = src->falloff + 0.35f,
                .casts_shadows = 0,
                .flags = (uint8_t)((sflags & NSHVC_PLIGHT_FLOOR_UP) | NSHVC_PLIGHT_CORE),
                .shape = sshape,
                .shimmer = shm,
                .dir_angle = src->dir_angle,
                .cone_deg = src->cone_deg,
                .width = src->width * pl->radius_scale * 0.75f
            };
        }
    }

    /* 2. Dynamic tile-detected lights ([[tile_lights]]), scanned row-major per referenced map layer (field only). */
    if (!world && S->tile_rule_count > 0) {
        bool layer_used[3] = { false, false, false };
        int rule_src[LIGHT_TILE_RULES_MAX];
        for (int i = 0; i < S->tile_rule_count; i++) {
            rule_src[i] = lighting_scene_find_source(S, S->tile_rules[i].source_name);
            if (rule_src[i] >= 0 && S->tile_rules[i].layer < 3) {
                layer_used[S->tile_rules[i].layer] = true;
            }
        }
        for (unsigned layer = 0; layer < 3 && *light_count < NSHVC_LIGHTS_MAX; layer++) {
            if (!layer_used[layer]) {
                continue;
            }
            const MapLayer *ml = &field_map.layers[layer];
            for (unsigned r = 0; r < ml->rows && r < MAP_SIDE && *light_count < NSHVC_LIGHTS_MAX; r++) {
                for (unsigned c = 0; c < ml->columns && c < MAP_SIDE && *light_count < NSHVC_LIGHTS_MAX; c++) {
                    u16 tid = field_map.tiles[layer][r][c];
                    if (tid == 0) {
                        continue;
                    }
                    for (int ri = 0; ri < S->tile_rule_count; ri++) {
                        const TileLightRule *tr = &S->tile_rules[ri];
                        if (rule_src[ri] < 0 || tr->layer != layer || tr->tile_id != tid || r < tr->min_row) {
                            continue;
                        }
                        float sw = ls_eval_only_when_weight(S, tr->only_when, smooth_w);
                        if (sw <= 0.001f) {
                            continue;
                        }
                        const LightSourceTuning *src = &S->sources[rule_src[ri]];
                        float wx = (float)(c * 16) + tr->offset_x;
                        float wy = (float)(r * 16) + tr->offset_y;
                        float lx = ls_layer_world_to_pic_x(layer, wx);
                        float ly = ls_layer_world_to_pic_y(layer, wy);
                        float rad = src->radius * tr->scale;
                        float pad = S->indoor ? 32.0f : rad;
                        if (lx < -pad || lx > pic_w + pad || ly < -pad || ly > pic_h + pad) {
                            break;
                        }
                        float phase = (float)(r * 1.7 + c * 0.9);
                        float flk = fire_flicker(t, phase, src->flicker_amt);
                        float shm = fire_rim_shimmer(t, phase, src->flicker_amt);
                        uint8_t sflags = source_light_flags(src);
                        uint8_t sshape = (src->shape >= NSHVC_LIGHT_POINT && src->shape <= NSHVC_LIGHT_AREA)
                                       ? (uint8_t)src->shape : (uint8_t)NSHVC_LIGHT_POINT;
                        lights[(*light_count)++] = (nshvc_point_light){
                            .x = lx, .y = ly,
                            .radius = rad * (0.96f + 0.04f * flk),
                            .inner_radius = src->inner_radius * tr->scale,
                            .r = src->r, .g = src->g, .b = src->b,
                            .intensity = src->intensity * tr->scale * light_mul * flk * sw,
                            .falloff = src->falloff,
                            .casts_shadows = tr->casts_shadows ? 1 : 0,
                            .flags = sflags,
                            .shape = sshape,
                            .shimmer = shm,
                            .dir_angle = src->dir_angle,
                            .cone_deg = src->cone_deg,
                            .width = src->width * tr->scale
                        };
                        if (src->core_intensity > 0.001f && core_count < NSHVC_LIGHTS_MAX) {
                            cores[core_count++] = (nshvc_point_light){
                                .x = lx, .y = ly - 1.0f,
                                .radius = rad * 0.34f * (0.95f + 0.05f * flk),
                                .inner_radius = src->inner_radius * 0.7f,
                                .r = src->core_r, .g = src->core_g, .b = src->core_b,
                                .intensity = src->core_intensity * tr->scale * light_mul * flk * sw,
                                .falloff = src->falloff + 0.4f,
                                .casts_shadows = 0,
                                .flags = (uint8_t)((sflags & NSHVC_PLIGHT_FLOOR_UP) | NSHVC_PLIGHT_CORE),
                                .shape = sshape,
                                .shimmer = shm,
                                .dir_angle = src->dir_angle,
                                .cone_deg = src->cone_deg,
                                .width = src->width * tr->scale * 0.75f
                            };
                        }
                        break;
                    }
                }
            }
        }
    }

    /* 3. Append deferred core-glow lights into remaining light slots. */
    for (uint32_t i = 0; i < core_count && *light_count < NSHVC_LIGHTS_MAX; i++) {
        lights[(*light_count)++] = cores[i];
    }

    /* 4. Actor & prop shadow casters. */
    ls_collect_actor_shadows(shadows, shadow_count, shadow_op, world);
    for (int i = 0; i < S->prop_shadow_count; i++) {
        const PropShadow *ps = &S->prop_shadows[i];
        float pw = ls_eval_only_when_weight(S, ps->only_when, smooth_w);
        if (pw <= 0.001f) {
            continue;
        }
        float px = ls_scene_world_to_pic_x(world, ps->wx);
        float py = ls_scene_world_to_pic_y(world, ps->wy);
        float pad = ps->rx + ps->height + 48.0f;
        if (px < -pad || px > pic_w + pad || py < -pad || py > pic_h + pad) {
            continue;
        }
        ls_push_shadow(shadows, shadow_count, px, py,
                       ps->rx, ps->ry, ps->height, shadow_op * ps->opacity_scale * pw, 1);
    }
}

void lighting_draw_scene(void)
{
    bool field = ls_in_field();
    bool battle = ls_in_battle();
    bool world = ls_in_world();
    if (!field && !battle && !world) {
        nshvc_lighting_set(NULL);
        nshvc_particles_set(NULL);
        return;
    }

    LightingMode mode = settings_lighting();
    u16 scene_place = world ? (u16)(FIRST_WORLD + world_map.number) : game.arrival.place;
    const LightingScene *S = (mode != LIGHTING_OFF || editor_is_open())
                           ? sync_scene_for_place(scene_place) : NULL;
    if (mode == LIGHTING_OFF || S == NULL || picture.off || picture.brightness == 0) {
        nshvc_lighting_set(NULL);
        nshvc_particles_set(NULL);
        return;
    }

    ls_debug_dump_state();

    nshvc_point_light lights[NSHVC_LIGHTS_MAX];
    nshvc_shadow_caster shadows[NSHVC_SHADOWS_MAX];
    nshvc_rect unlit_rects[NSHVC_UNLIT_RECTS_MAX];
    uint32_t light_count = 0;
    uint32_t shadow_count = 0;
    uint32_t unlit_rect_count = 0;

    ls_collect_unlit_rects(unlit_rects, &unlit_rect_count, battle, world);

    nshvc_lighting L = {
        .enabled = 1,
        .style = (mode == LIGHTING_PIXEL) ? NSHVC_LIGHT_PIXEL : NSHVC_LIGHT_SMOOTH,
        .lit_layers = NSHVC_LIGHT_ALL,
        .shadow_layers = NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP,
        .rim_layers = NSHVC_LIGHT_SPRITES,
        .lights = lights,
        .shadows = shadows,
        .unlit_rects = unlit_rects,
        .unlit_rect_count = unlit_rect_count,
        .debug_guides = editor_guides_on() ? 1 : 0
    };

    double t = (double)nshvc_updates() / 60.0;
    float smooth_w[LIGHT_STATES_MAX];
    build_scene_lighting(&L, lights, &light_count, shadows, &shadow_count,
                         smooth_w, S, lighting_config_global(), t, world);

    L.light_count = light_count;
    L.shadow_count = shadow_count;
    nshvc_lighting_set(&L);

    lighting_particles_update_and_submit(S, smooth_w, unlit_rects, unlit_rect_count,
                                         L.style, t, world, battle);
}
