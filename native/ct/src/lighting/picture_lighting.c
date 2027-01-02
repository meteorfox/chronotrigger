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
#include "field/field_objects.h"
#ifdef CT_LIGHTING_EDITOR
#include "lighting/dev_lighting_ui.h"
#endif
#include "lighting/lighting.h"
#include "lighting/lighting_battle.h"
#include "lighting/lighting_config.h"
#include "lighting/lighting_particles.h"
#include "lighting/lighting_scene_internal.h"
#include "nshvc/nshvc.h"
#include "system/game.h"
#include "system/settings.h"
#include "video/picture.h"
#include "video/view.h"
#define OBJECT_LEADER WORLD_OBJECT_LEADER
#include "world/world.h"
#include "world/world_map.h"
#undef OBJECT_LEADER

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

/* Calm 3-state breathing fire cycle (Base Glow -> Warm Surge -> Base Glow -> Subtle Dip)
   locked to a gentle 15 FPS animation rhythm so pixel art never suffers harsh per-frame strobe. */
static void fire_breathe(double t, float phase, float amount, float *out_int, float *out_rad_px)
{
    if (amount <= 0.001f) {
        *out_int = 1.0f;
        *out_rad_px = 0.0f;
        return;
    }
    /* 104-frame (~1.73s) breathing sequence matching Base (14-24f), Surge (6-10f), Dip (6-12f). */
    int frame = (int)floor((t + (double)phase * 0.37) * 60.0) % 104;
    if (frame < 0) frame += 104;
    float d_int = 0.0f;
    float d_rad = 0.0f;
    if (frame >= 20 && frame < 28) {
        /* Warm Surge (8 frames): +12% intensity, +4 px reach */
        d_int = 0.12f;
        d_rad = 4.0f;
    } else if (frame >= 46 && frame < 55) {
        /* Subtle Dip (9 frames): -10% intensity, -3 px reach */
        d_int = -0.10f;
        d_rad = -3.0f;
    } else if (frame >= 71 && frame < 79) {
        /* Secondary gentle surge (8 frames): +9% intensity, +3 px reach */
        d_int = 0.09f;
        d_rad = 3.0f;
    } else if (frame >= 94 && frame < 102) {
        /* Secondary gentle dip (8 frames): -8% intensity, -2.5 px reach */
        d_int = -0.08f;
        d_rad = -2.5f;
    }
    /* Smooth the step over 2 frames at transitions? No, 15 FPS stepped cadence feels native 16-bit! */
    *out_int = 1.0f + d_int * amount;
    *out_rad_px = d_rad * amount;
}

/* Synchronized specular rim shimmer following the same calm 3-state breathing fire cadence. */
static float fire_rim_shimmer(double t, float phase, float amount)
{
    if (amount <= 0.001f) {
        return 1.0f;
    }
    float fi, fr;
    fire_breathe(t, phase, amount, &fi, &fr);
    return ls_clampf(1.0f + (fi - 1.0f) * 2.2f, 0.70f, 1.35f);
}

static uint8_t source_light_flags(const LightSourceTuning *src)
{
    uint8_t fl = 0;
    if (src->floor_up)   fl |= NSHVC_PLIGHT_FLOOR_UP;
    if (src->sigil_glow) fl |= NSHVC_PLIGHT_SIGIL_GLOW;
    if (src->bg_only)    fl |= NSHVC_PLIGHT_BG_ONLY;
    return fl;
}

/* When Magus stands at the Sanctum altar (0x0AC) with his back facing us, lit only by the
   ignited blue flames in front of him, cast a crisp cold-blue rim highlight onto the front
   silhouette edges (head, shoulders, raised arms) of his sprite without washing out his back
   or touching the party further down the hall. */
static void add_magus_flame_rim(nshvc_point_light *lights, uint32_t *light_count,
                                const LightingScene *S, float light_mul, double t)
{
    if (S == NULL || S->place != 0x0AC || S->tile_rule_count <= 0) {
        return;
    }
    /* Only while the altar is lit by the blue flames alone (before the warm statue fireballs fade in). */
    if (MapLayerY(&field_map.layers[LAYER_1]) <= 120) {
        return;
    }

    const FieldObject *magus = NULL;
    for (unsigned i = 0; i < object_count && i < FIELD_OBJECTS; i++) {
        const FieldObject *o = &field_objects[i];
        if (o->type == 3 && o->kind == 0x06 && o->drawing_state > 0 && o->in_picture != 0) {
            magus = o;
            break;
        }
    }
    if (magus == NULL || magus->facing != FACE_UP) {
        return;
    }

    float mx = (float)magus->x / 16.0f;
    float my = (float)magus->y / 16.0f - 23.0f; /* aim at crown, shoulders, and outstretched arms */
    float mpx = ls_layer_world_to_pic_x(LAYER_1, mx);
    float mpy = ls_layer_world_to_pic_y(LAYER_1, my);

    const MapLayer *ml = &field_map.layers[LAYER_2];
    int added = 0;
    for (unsigned r = 0; r < ml->rows && r < MAP_SIDE && added < 3 && *light_count < NSHVC_LIGHTS_MAX; r++) {
        for (unsigned c = 0; c < ml->columns && c < MAP_SIDE && added < 3 && *light_count < NSHVC_LIGHTS_MAX; c++) {
            u16 tid = field_map.tiles[LAYER_2][r][c];
            if (tid == 0) {
                continue;
            }
            for (int ri = 0; ri < S->tile_rule_count; ri++) {
                const TileLightRule *tr = &S->tile_rules[ri];
                if (tr->layer != LAYER_2 || tr->tile_id != tid || r < tr->min_row) {
                    continue;
                }
                float wx = (float)(c * 16) + tr->offset_x;
                float wy = (float)(r * 16) + tr->offset_y;
                /* Only the 3 front flames ahead of Magus (top-center, upper-left, upper-right). */
                float dx = mx - wx;
                float dy = my - wy;
                if (dy < -4.0f || dy > 54.0f || fabsf(dx) > 58.0f) {
                    break;
                }
                float lx = ls_layer_world_to_pic_x(LAYER_2, wx);
                float ly = ls_layer_world_to_pic_y(LAYER_2, wy);
                float pdx = mpx - lx;
                float pdy = mpy - ly;
                float dist = sqrtf(pdx * pdx + pdy * pdy);
                if (dist < 4.0f) {
                    break;
                }
                float ang_deg = atan2f(pdy, pdx) * (180.0f / 3.14159265f);
                float phase = (float)(r * 1.7 + c * 0.9);
                /* Follow the blue flame flicker cleanly (15 FPS quantized breath + subtle flame dance). */
                float flk = 1.0f, drad = 0.0f;
                fire_breathe(t, phase, 0.85f, &flk, &drad);
                double t_step = floor(t * 15.0) / 15.0;
                float dance = 1.0f + 0.16f * sinf((float)(t_step * 9.3 + phase))
                            + 0.10f * sinf((float)(t_step * 17.1 + phase * 1.7f));
                float shm = ls_clampf(fire_rim_shimmer(t, phase, 0.85f) * dance, 0.55f, 1.45f);
                bool center_flame = (fabsf(dx) < 16.0f);
                float base_int = center_flame ? 0.52f : 0.36f;
                lights[(*light_count)++] = (nshvc_point_light){
                    .x = lx, .y = ly,
                    .radius = dist + (center_flame ? 15.0f : 18.0f) + drad * 0.5f,
                    .inner_radius = 4.0f,
                    .r = 0.08f, .g = 0.28f, .b = 0.72f,
                    .intensity = base_int * light_mul * flk * dance,
                    .falloff = 1.55f,
                    .casts_shadows = 0,
                    .flags = NSHVC_PLIGHT_RIM_ONLY,
                    .shape = NSHVC_LIGHT_SPOT,
                    .shimmer = shm,
                    .dir_angle = ang_deg,
                    .cone_deg = center_flame ? 42.0f : 36.0f,
                    .width = 0.0f
                };
                added++;
                break;
            }
        }
    }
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
static bool editor_bypass_particles(void) { return dev_lighting_bypass_particles(); }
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
static bool editor_bypass_particles(void) { return false; }
#endif

/* ---- Dynamic BG & Sprite Tilemap Gobo Capture ---- */

typedef struct DynamicGoboCache {
    bool valid;
    u16 place;
    int source;
    float rx, ry, rw, rh, thresh;
    u32 bg_ver;
    u32 pal_hash;
    u32 frame_tag;
} DynamicGoboCache;

static DynamicGoboCache dyn_gobos[NSHVC_GOBOS_MAX];

static float smoothstep_pl(float e0, float e1, float x)
{
    float t = e1 > e0 ? (x - e0) / (e1 - e0) : (x >= e0 ? 1.0f : 0.0f);
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

static u32 hash_palette_fnv(void)
{
    u32 h = 2166136261u;
    for (int i = 0; i < 256; i++) {
        u16 c = picture.colours[i];
        h ^= (u32)(c & 0xFFu);
        h *= 16777619u;
        h ^= (u32)(c >> 8);
        h *= 16777619u;
    }
    return h;
}

static u32 bg_version_sig(void)
{
    u32 h = 2166136261u;
    for (int i = 0; i < 3; i++) {
        const Layer *ly = &picture.layer[i];
        h ^= ly->tiles ? ly->tiles->version : 0u;
        h *= 16777619u;
        h ^= ly->map ? ly->map->version : 0u;
        h *= 16777619u;
    }
    h ^= (u32)(picture.main | (picture.sub << 8));
    h *= 16777619u;
    return h;
}

static bool sample_bg_layer_pixel(int layer, int prio, int wx, int wy, u16 *out_bgr15)
{
    const Layer *ly = &picture.layer[layer];
    if (ly->tiles == NULL || ly->tiles->tiles == NULL || ly->map == NULL || ly->map->cells == NULL) {
        return false;
    }
    int mw = (int)ly->map->width;
    int mh = (int)ly->map->height;
    if (mw <= 0 || mh <= 0) {
        return false;
    }
    int cx = (wx >> 3) % mw;
    int cy = (wy >> 3) % mh;
    if (cx < 0) cx += mw;
    if (cy < 0) cy += mh;
    const Cell *cell = &ly->map->cells[cy * mw + cx];
    if ((int)cell->priority != prio) {
        return false;
    }
    u32 tid = (u32)ly->first_tile + (u32)cell->tile;
    if (tid >= ly->tiles->count) {
        return false;
    }
    int tx = wx & 7;
    int ty = wy & 7;
    if (cell->hflip) tx = 7 - tx;
    if (cell->vflip) ty = 7 - ty;
    u8 idx = ly->tiles->tiles[tid].dots[ty][tx];
    if (idx == 0) {
        return false;
    }
    u32 col_idx = (u32)cell->palette * (u32)ly->tiles->colours + (u32)idx;
    if (col_idx >= 256u) {
        return false;
    }
    *out_bgr15 = picture.colours[col_idx];
    return true;
}

static bool capture_bg_pixel(int wx, int wy, int cap_src, u16 *out_bgr15)
{
    static const int order[6][2] = {
        { LAYER_3, 1 }, { LAYER_1, 1 }, { LAYER_2, 1 },
        { LAYER_1, 0 }, { LAYER_2, 0 }, { LAYER_3, 0 }
    };
    if (cap_src == LIGHT_GOBO_CAP_BG1 || cap_src == LIGHT_GOBO_CAP_BG2 || cap_src == LIGHT_GOBO_CAP_BG3) {
        int l = cap_src == LIGHT_GOBO_CAP_BG1 ? LAYER_1
              : cap_src == LIGHT_GOBO_CAP_BG2 ? LAYER_2 : LAYER_3;
        return sample_bg_layer_pixel(l, 1, wx, wy, out_bgr15)
            || sample_bg_layer_pixel(l, 0, wx, wy, out_bgr15);
    }
    u8 shown = (u8)(picture.main | picture.sub);
    for (int i = 0; i < 6; i++) {
        int l = order[i][0];
        if ((shown & (SHOW_1 << l)) == 0) {
            continue;
        }
        if (sample_bg_layer_pixel(l, order[i][1], wx, wy, out_bgr15)) {
            return true;
        }
    }
    return false;
}

static bool capture_sprite_pixel(int wx, int wy, u16 *out_bgr15)
{
    int px = wx - MapLayerX(&field_map.layers[LAYER_1]);
    int py = wy - MapLayerY(&field_map.layers[LAYER_1]);
    for (unsigned i = 0; i < SPRITES; i++) {
        const Sprite *sp = &picture.sprites[i];
        if (!sp->shown) {
            continue;
        }
        const TileSet *ts = sp->set == 0 ? picture.sprite_tiles : picture.more_sprite_tiles[sp->set - 1];
        if (ts == NULL || ts->tiles == NULL) {
            continue;
        }
        int sz = sp->large ? picture.sprite_large : picture.sprite_small;
        int sw = sp->wide != 0 ? (int)sp->wide * 8 : sz;
        int sh = sp->high != 0 ? (int)sp->high * 8 : sz;
        int sx = px - (int)sp->x;
        int sy = py - (int)sp->y;
        if (sx < 0 || sx >= sw || sy < 0 || sy >= sh) {
            continue;
        }
        if (sp->hflip) sx = sw - 1 - sx;
        if (sp->vflip) sy = sh - 1 - sy;
        u32 row_t = (((u32)sp->tile >> 4) + (u32)(sy >> 3)) & 0x0Fu;
        u32 col_t = (((u32)sp->tile & 0x0Fu) + (u32)(sx >> 3)) & 0x0Fu;
        u32 tid = ((u32)sp->tile & ~0xFFu) | (row_t << 4) | col_t;
        if (tid >= ts->count) {
            continue;
        }
        u8 idx = ts->tiles[tid].dots[sy & 7][sx & 7];
        if (idx == 0) {
            continue;
        }
        if (sp->palette < 8) {
            *out_bgr15 = picture.colours[128u + (u32)sp->palette * 16u + (u32)idx];
        } else {
            u32 mi = (u32)(sp->palette - 8) * 16u + (u32)idx;
            if (mi >= (u32)((SPRITE_PALETTES - 8) * 16)) {
                continue;
            }
            *out_bgr15 = picture.more_colours[mi];
        }
        return true;
    }
    return false;
}

static uint8_t resolve_captured_gobo_slot(u16 place, int cap_src,
                                          float rx, float ry, float rw, float rh,
                                          float thresh, int *next_slot)
{
    if (*next_slot < 1) *next_slot = 1;
    if (*next_slot >= NSHVC_GOBOS_MAX || rw < 2.0f || rh < 2.0f || cap_src == LIGHT_GOBO_CAP_NONE) {
        return 0;
    }
    int slot = (*next_slot)++;
    u32 bg_ver = bg_version_sig();
    u32 pal_hash = hash_palette_fnv();
    bool has_spr = (cap_src == LIGHT_GOBO_CAP_SPRITES || cap_src == LIGHT_GOBO_CAP_BG_SPRITES);
    u32 ftag = has_spr ? (u32)(nshvc_updates() & 0xFFFFFFFFu) : 0u;
    DynamicGoboCache *c = &dyn_gobos[slot];
    if (c->valid && !has_spr && c->place == place && c->source == cap_src
        && fabsf(c->rx - rx) < 0.05f && fabsf(c->ry - ry) < 0.05f
        && fabsf(c->rw - rw) < 0.05f && fabsf(c->rh - rh) < 0.05f
        && fabsf(c->thresh - thresh) < 0.005f
        && c->bg_ver == bg_ver && c->pal_hash == pal_hash) {
        return (uint8_t)slot;
    }
    if (c->valid && has_spr && c->frame_tag == ftag && c->place == place && c->source == cap_src) {
        return (uint8_t)slot;
    }

    u32 cw = (u32)lroundf(rw);
    u32 ch = (u32)lroundf(rh);
    if (cw < 2u) cw = 2u;
    if (cw > NSHVC_GOBO_SIZE) cw = NSHVC_GOBO_SIZE;
    if (ch < 2u) ch = 2u;
    if (ch > NSHVC_GOBO_SIZE) ch = NSHVC_GOBO_SIZE;

    uint32_t rgba[NSHVC_GOBO_SIZE * NSHVC_GOBO_SIZE];
    for (u32 y = 0; y < ch; y++) {
        int wy = (int)floorf(ry + ((float)y + 0.5f) * rh / (float)ch);
        for (u32 x = 0; x < cw; x++) {
            int wx = (int)floorf(rx + ((float)x + 0.5f) * rw / (float)cw);
            u16 bgr15 = 0;
            bool hit = false;
            if (cap_src == LIGHT_GOBO_CAP_SPRITES) {
                hit = capture_sprite_pixel(wx, wy, &bgr15);
            } else if (cap_src == LIGHT_GOBO_CAP_BG_SPRITES) {
                hit = capture_sprite_pixel(wx, wy, &bgr15)
                   || capture_bg_pixel(wx, wy, LIGHT_GOBO_CAP_BG, &bgr15);
            } else {
                hit = capture_bg_pixel(wx, wy, cap_src, &bgr15);
            }
            float a = 0.0f, rr = 1.0f, gg = 1.0f, bb = 1.0f;
            if (hit) {
                u32 rv = (u32)(bgr15 & 31u);
                u32 gv = (u32)((bgr15 >> 5) & 31u);
                u32 bv = (u32)((bgr15 >> 10) & 31u);
                float r = (float)((rv << 3) | (rv >> 2)) / 255.0f;
                float g = (float)((gv << 3) | (gv >> 2)) / 255.0f;
                float b = (float)((bv << 3) | (bv >> 2)) / 255.0f;
                float luma = 0.299f * r + 0.587f * g + 0.114f * b;
                float maxc = fmaxf(r, fmaxf(g, b));
                float sig = fmaxf(luma, maxc * 0.85f);
                a = smoothstep_pl(thresh, thresh + 0.22f, sig);
                if (a >= 0.004f) {
                    /* Gentle saturation boost so authentic stained-glass colors read richly on stone. */
                    rr = ls_clampf(luma + (r - luma) * 1.28f, 0.0f, 1.0f);
                    gg = ls_clampf(luma + (g - luma) * 1.28f, 0.0f, 1.0f);
                    bb = ls_clampf(luma + (b - luma) * 1.28f, 0.0f, 1.0f);
                }
            }
            u32 au = (u32)(a * 255.0f + 0.5f);
            u32 ru = (u32)(rr * 255.0f + 0.5f);
            u32 gu = (u32)(gg * 255.0f + 0.5f);
            u32 bu = (u32)(bb * 255.0f + 0.5f);
            rgba[y * cw + x] = (au << 24) | (ru << 16) | (gu << 8) | bu;
        }
    }
    nshvc_lighting_gobo_set((uint8_t)slot, rgba, cw, ch, 0u);
    c->valid = true;
    c->place = place;
    c->source = cap_src;
    c->rx = rx; c->ry = ry; c->rw = rw; c->rh = rh;
    c->thresh = thresh;
    c->bg_ver = bg_ver;
    c->pal_hash = pal_hash;
    c->frame_tag = ftag;
    return (uint8_t)slot;
}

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
    float canopy_dapple    = S->canopy_dapple;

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
        if (m & LIGHT_MOOD_CANOPY_DAPPLE)   canopy_dapple    = lerpf(canopy_dapple, st->canopy_dapple, w);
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
    L->time_sec = (float)t;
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
    } else {
        L->lit_layers = NSHVC_LIGHT_ALL;
        L->shadow_layers = S->shadow_bg2_only
                         ? (NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP)
                         : (NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP);
        L->mask_void = S->indoor ? 1 : 0;
        L->water_shimmer = ls_clampf(water_shimmer, 0.0f, 1.0f);
        L->canopy_dapple = ls_clampf(canopy_dapple, 0.0f, 1.0f);
        L->map_offset_x = (float)MapLayerX(&field_map.layers[LAYER_1]) - (float)view.margin;
        L->map_offset_y = (float)MapLayerY(&field_map.layers[LAYER_1]) - (float)picture_rows_above();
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
    int next_gobo_slot = lighting_config_gobo_count();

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

        float flk = 1.0f, drad = 0.0f;
        fire_breathe(t, pl->phase, src->flicker_amt, &flk, &drad);
        float shm = fire_rim_shimmer(t, pl->phase, src->flicker_amt);
        /* Quantize flame sway to 15 FPS so cast shadows dance gently with the fire
           at a native 16-bit cadence without harsh 60 Hz jitter. */
        double t_step = floor(t * 15.0) / 15.0;
        float surge_y = (flk - 1.0f) * -6.0f; /* flame rises slightly on surge, settles on dip */
        float jx = pl->jitter
                 ? (1.15f * src->flicker_amt * sinf((float)(t_step * 5.2 + pl->phase))
                    + 0.45f * src->flicker_amt * sinf((float)(t_step * 11.7 + pl->phase * 1.9f)))
                 : 0.0f;
        float jy = pl->jitter
                 ? (0.75f * src->flicker_amt * cosf((float)(t_step * 6.4 + pl->phase)) + surge_y)
                 : 0.0f;
        /* Shift subtly toward warmer #FFA541 on Warm Surge and deeper #E0651E on Subtle Dip. */
        float lr = src->r, lg = src->g, lb = src->b;
        if (src->flicker_amt > 0.05f && src->core_intensity > 0.001f) {
            if (flk > 1.01f) {
                float surge = ls_clampf((flk - 1.0f) / 0.12f, 0.0f, 1.0f) * 0.45f;
                lr = lerpf(lr, src->core_r, surge);
                lg = lerpf(lg, src->core_g, surge);
                lb = lerpf(lb, src->core_b, surge);
            } else if (flk < 0.99f) {
                float dip = ls_clampf((1.0f - flk) / 0.10f, 0.0f, 1.0f) * 0.22f;
                lr = ls_clampf(lr * (1.0f - dip * 0.35f), 0.0f, 1.0f);
                lg = ls_clampf(lg * (1.0f - dip * 0.55f), 0.0f, 1.0f);
                lb = ls_clampf(lb * (1.0f - dip * 0.65f), 0.0f, 1.0f);
            }
        }

        uint8_t sflags = source_light_flags(src);
        uint8_t sshape = (src->shape >= NSHVC_LIGHT_POINT && src->shape <= NSHVC_LIGHT_AREA)
                       ? (uint8_t)src->shape : (uint8_t)NSHVC_LIGHT_POINT;
        float pl_angle = pl->has_angle ? pl->dir_angle : src->dir_angle;
        uint8_t sh_prof = 0, sh_sec = 0, sh_motion = 0;
        lighting_config_resolve_shaft(src, &sh_prof, &sh_sec, &sh_motion);
        uint8_t gobo_prof = (uint8_t)lighting_config_find_gobo(src->gobo_profile);
        if (!world && (pl->has_gobo_capture || (src->gobo_capture_w >= 2.0f && src->gobo_capture_h >= 2.0f))) {
            float rx = pl->has_gobo_capture ? pl->gobo_capture_x : src->gobo_capture_x;
            float ry = pl->has_gobo_capture ? pl->gobo_capture_y : src->gobo_capture_y;
            float rw = pl->has_gobo_capture ? pl->gobo_capture_w : src->gobo_capture_w;
            float rh = pl->has_gobo_capture ? pl->gobo_capture_h : src->gobo_capture_h;
            int cap_src = src->gobo_capture_source != LIGHT_GOBO_CAP_NONE
                        ? src->gobo_capture_source : LIGHT_GOBO_CAP_BG;
            uint8_t dyn_slot = resolve_captured_gobo_slot(S->place, cap_src, rx, ry, rw, rh,
                                                          src->gobo_capture_threshold, &next_gobo_slot);
            if (dyn_slot != 0) {
                gobo_prof = dyn_slot;
            }
        }
        bool sh_mirror = pl->has_shaft_mirror ? pl->shaft_mirror : src->shaft_mirror;
        float sh_offset = pl->has_shaft_offset ? pl->shaft_uv_offset : src->shaft_uv_offset;
        float gobo_angle = pl->has_gobo_angle ? pl->gobo_angle : src->gobo_angle;
        float gobo_offset_x = pl->has_gobo_offset ? pl->gobo_offset_x : src->gobo_offset_x;
        lights[(*light_count)++] = (nshvc_point_light){
            .x = lx + jx,
            .y = ly + jy,
            .radius = ls_clampf(r_base + drad, 8.0f, 280.0f),
            .inner_radius = src->inner_radius * pl->radius_scale,
            .r = lr, .g = lg, .b = lb,
            .intensity = src->intensity * pl->intensity_scale * light_mul * flk * fade,
            .falloff = src->falloff,
            .casts_shadows = pl->casts_shadows ? 1 : 0,
            .flags = sflags,
            .shape = sshape,
            .shimmer = shm,
            .dir_angle = pl_angle,
            .cone_deg = src->cone_deg,
            .width = src->width * pl->radius_scale,
            .shaft_strength = src->shaft_strength,
            .shaft_contrast = src->shaft_contrast,
            .shaft_streaks = src->shaft_streaks,
            .shaft_profile = sh_prof,
            .shaft_secondary_profile = sh_sec,
            .shaft_motion = sh_motion,
            .shaft_flags = sh_mirror ? NSHVC_SHAFT_MIRROR : 0u,
            .shaft_blur = src->shaft_blur,
            .shaft_gobo = src->shaft_gobo,
            .shaft_uv_scale = src->shaft_uv_scale,
            .shaft_uv_offset = sh_offset,
            .gobo_profile = gobo_prof,
            .gobo_start = src->gobo_start,
            .gobo_end = src->gobo_end,
            .gobo_width = src->gobo_width,
            .gobo_angle = gobo_angle,
            .gobo_offset_x = gobo_offset_x
        };

        if (src->core_intensity > 0.001f && core_count < NSHVC_LIGHTS_MAX) {
            float peak = ls_clampf((flk - 1.0f) / 0.12f, 0.0f, 1.0f);
            float core_flk = (src->flicker_amt > 0.05f) ? (flk * (0.94f + 0.14f * peak)) : flk;
            cores[core_count++] = (nshvc_point_light){
                .x = lx + jx * 0.5f,
                .y = ly + (pl->jitter ? -2.0f : 0.0f) + jy * 0.5f,
                .radius = ls_clampf(r_base * 0.36f + drad * 0.45f, 4.0f, 120.0f),
                .inner_radius = src->inner_radius * pl->radius_scale * 0.70f,
                .r = src->core_r, .g = src->core_g, .b = src->core_b,
                .intensity = src->core_intensity * pl->intensity_scale * light_mul * core_flk * fade,
                .falloff = src->falloff + 0.35f,
                .casts_shadows = 0,
                .flags = (uint8_t)((sflags & (NSHVC_PLIGHT_FLOOR_UP | NSHVC_PLIGHT_BG_ONLY)) | NSHVC_PLIGHT_CORE),
                .shape = sshape,
                .shimmer = shm,
                .dir_angle = pl_angle,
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
                        float flk = 1.0f, drad = 0.0f;
                        fire_breathe(t, phase, src->flicker_amt, &flk, &drad);
                        float shm = fire_rim_shimmer(t, phase, src->flicker_amt);
                        uint8_t sflags = source_light_flags(src);
                        uint8_t sshape = (src->shape >= NSHVC_LIGHT_POINT && src->shape <= NSHVC_LIGHT_AREA)
                                       ? (uint8_t)src->shape : (uint8_t)NSHVC_LIGHT_POINT;
                        uint8_t sh_prof = 0, sh_sec = 0, sh_motion = 0;
                        lighting_config_resolve_shaft(src, &sh_prof, &sh_sec, &sh_motion);
                        uint8_t gobo_prof = (uint8_t)lighting_config_find_gobo(src->gobo_profile);
                        lights[(*light_count)++] = (nshvc_point_light){
                            .x = lx, .y = ly,
                            .radius = ls_clampf(rad + drad, 4.0f, 280.0f),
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
                            .width = src->width * tr->scale,
                            .shaft_strength = src->shaft_strength,
                            .shaft_contrast = src->shaft_contrast,
                            .shaft_streaks = src->shaft_streaks,
                            .shaft_profile = sh_prof,
                            .shaft_secondary_profile = sh_sec,
                            .shaft_motion = sh_motion,
                            .shaft_flags = src->shaft_mirror ? NSHVC_SHAFT_MIRROR : 0u,
                            .shaft_blur = src->shaft_blur,
                            .shaft_gobo = src->shaft_gobo,
                            .shaft_uv_scale = src->shaft_uv_scale,
                            .shaft_uv_offset = src->shaft_uv_offset,
                            .gobo_profile = gobo_prof,
                            .gobo_start = src->gobo_start,
                            .gobo_end = src->gobo_end,
                            .gobo_width = src->gobo_width,
                            .gobo_angle = src->gobo_angle,
                            .gobo_offset_x = src->gobo_offset_x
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

    /* 2b. Magus Sanctum: front-edge blue-flame rim light exclusively on Magus when facing away. */
    if (!world) {
        add_magus_flame_rim(lights, light_count, S, light_mul, t);
    }

    /* 2c. Automatic Time Gate spatial lighting + 16-bit integer-snapped lensing halo. */
    if (!world) {
        LiveTimeGate gates[LS_TIME_GATES_MAX];
        int gate_count = ls_collect_time_gates(gates);
        double t15 = floor(t * 15.0) / 15.0;
        for (int gi = 0; gi < gate_count && *light_count < NSHVC_LIGHTS_MAX; gi++) {
            const LiveTimeGate *g = &gates[gi];
            float pulse = 1.0f + 0.08f * sinf((float)t15 * 4.2f + g->wx * 0.13f);
            float open_u = g->expanded ? ls_clampf((g->rim_r - 4.0f) / 26.0f, 0.0f, 1.0f) : 0.0f;
            float rad = (g->expanded ? (44.0f + 50.0f * open_u) : 44.0f) * pulse;
            float inten = (g->expanded ? (0.55f + 0.50f * open_u) : 0.54f) * light_mul * pulse;
            float lr = lerpf(0.16f, 0.22f, open_u);
            float lg = lerpf(0.68f, 0.58f, open_u);
            float lb = 1.00f;
            float shim = 1.0f + (g->expanded ? 0.18f : 0.10f) * sinf((float)t15 * 6.5f + g->wy * 0.11f);
            lights[(*light_count)++] = (nshvc_point_light){
                .x = g->px,
                .y = g->py,
                .radius = rad,
                .inner_radius = g->rim_r,
                .r = lr, .g = lg, .b = lb,
                .intensity = inten,
                .falloff = g->expanded ? 1.80f : 2.00f,
                .casts_shadows = 1,
                .flags = NSHVC_PLIGHT_RIFT_LENS,
                .shape = NSHVC_LIGHT_POINT,
                .shimmer = shim
            };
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

void lighting_adjust_sprites(nshvc_sprite *list, uint32_t count)
{
    if (list == NULL || count == 0 || settings_lighting() == LIGHTING_OFF || !ls_in_battle()) {
        return;
    }
    lighting_particles_battle_adjust_sprites(list, count);
}

void lighting_draw_scene(void)
{
    bool field = ls_in_field();
    bool battle = ls_in_battle();
    bool world = ls_in_world();
    if (!field && !battle && !world) {
        lighting_battle_reset();
        lighting_particles_reset();
        nshvc_lighting_set(NULL);
        nshvc_particles_set(NULL);
        return;
    }

    LightingMode mode = settings_lighting();
    u16 scene_place = world ? (u16)(FIRST_WORLD + world_map.number) : game.arrival.place;
    const LightingScene *S = (mode != LIGHTING_OFF || editor_is_open())
                           ? sync_scene_for_place(scene_place) : NULL;
    if (mode == LIGHTING_OFF || S == NULL || picture.off || picture.brightness == 0) {
        lighting_battle_reset();
        lighting_particles_reset();
        nshvc_lighting_set(NULL);
        nshvc_particles_set(NULL);
        return;
    }
    if (!battle) {
        lighting_battle_reset();
    }

    ls_debug_dump_state();

    nshvc_point_light lights[NSHVC_LIGHTS_MAX];
    nshvc_shadow_caster shadows[NSHVC_SHADOWS_MAX];
    nshvc_rect unlit_rects[NSHVC_UNLIT_RECTS_MAX];
    nshvc_light_blocker blockers[NSHVC_BLOCKERS_MAX];
    uint32_t light_count = 0;
    uint32_t shadow_count = 0;
    uint32_t unlit_rect_count = 0;
    uint32_t blocker_count = 0;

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
        .blockers = blockers,
        .debug_guides = editor_guides_on() ? 1 : 0
    };

    double t = (double)nshvc_updates() / 60.0;
    float smooth_w[LIGHT_STATES_MAX];
    const LightingGlobal *G = lighting_config_global();
    build_scene_lighting(&L, lights, &light_count, shadows, &shadow_count,
                         smooth_w, S, G, t, world);
    if (!battle) {
        ls_collect_light_blockers(S, smooth_w, world, blockers, &blocker_count);
    }
    if (battle) {
        lighting_battle_apply(&L, lights, &light_count, shadows, shadow_count, G, t);
    }

    bool bypass_fx = editor_bypass_particles();
    if (bypass_fx) {
        L.water_shimmer = 0.0f;
        L.canopy_dapple = 0.0f;
    }

    L.light_count = light_count;
    L.shadow_count = shadow_count;
    L.blocker_count = blocker_count;
    nshvc_lighting_set(&L);

    if (settings_particles() && !bypass_fx) {
        lighting_particles_update_and_submit(S, smooth_w, unlit_rects, unlit_rect_count,
                                             L.style, t, world, battle,
                                             (int)L.shake_x, (int)L.shake_y);
    } else if (bypass_fx) {
        /* Hold-Spacebar A/B bypass: hide particles immediately without clearing the pool. */
        nshvc_particles_set(NULL);
    } else {
        lighting_particles_reset();
        nshvc_particles_set(NULL);
    }
}
