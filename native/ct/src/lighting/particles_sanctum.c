/*
 * particles_sanctum.c: game-event-coupled Magus's Inner Sanctum particle effects
 * (blue brazier tile tracker + ignition pops, black wind corridor gusts synced to
 * Song 0x28 / cape animation / dialogue, mana siphon, and altar floor static).
 */
#include <math.h>
#include <string.h>

#include "field/field_frame.h"
#include "field/field_map.h"
#include "field/field_objects.h"
#include "field/field_video.h"
#include "lighting/particles_internal.h"
#include "system/game.h"

enum {
    MAX_TRACKED_BRAZIERS = 32
};

typedef struct TrackedBrazier {
    bool  active;
    u8    layer;
    u16   col, row;
    float wx, wy;
    float idle_timer;       /* frames until next idle cold ember from this brazier */
} TrackedBrazier;

static TrackedBrazier tracked_braziers[MAX_TRACKED_BRAZIERS];
static bool  braziers_primed;
static bool  wind_gust_active[LIGHT_EMITTERS_MAX];
static float wind_gust_timer[LIGHT_EMITTERS_MAX];
static float song28_elapsed;
static bool  song28_was_playing;
static bool  black_wind_cue_prev;
static bool  black_wind_dlg_prev;

void lp_sanctum_reset(bool seed_timers)
{
    memset(tracked_braziers, 0, sizeof tracked_braziers);
    braziers_primed = false;
    memset(wind_gust_active, 0, sizeof wind_gust_active);
    memset(wind_gust_timer, 0, sizeof wind_gust_timer);
    song28_elapsed = 0.0f;
    song28_was_playing = false;
    black_wind_cue_prev = false;
    black_wind_dlg_prev = false;
    if (seed_timers) {
        for (int i = 0; i < LIGHT_EMITTERS_MAX; i++) {
            wind_gust_timer[i] = lp_rand_range(40.0f, 110.0f);
        }
    }
}

/* ---- PARTICLE_BRAZIER ---- */

static int count_brazier_idle(int em_idx, int brazier_slot)
{
    int count = 0;
    const SimParticle *pool = lp_pool(&count);
    int n = 0;
    for (int i = 0; i < count; i++) {
        const SimParticle *pt = &pool[i];
        if (pt->emitter_idx == em_idx && pt->kind == PARTICLE_BRAZIER && pt->variant == 0) {
            if (brazier_slot < 0 || (int)pt->u.brazier.slot == brazier_slot) {
                n++;
            }
        }
    }
    return n;
}

static void spawn_brazier_ignition_pop(int em_idx, const ParticleEmitter *em,
                                       float wx, float wy, float fade)
{
    /* One-shot ignition pop: 4..5 upward sparks (2x2 -> 1x1), dying in 14 frames. */
    int count = 4 + (lp_rand01() < 0.50f ? 1 : 0);
    for (int k = 0; k < count; k++) {
        SimParticle *pt = lp_alloc();
        pt->screen_space = false;
        pt->emitter_idx = (int8_t)em_idx;
        pt->kind = PARTICLE_BRAZIER;
        pt->shape = NSHVC_PARTICLE_PIXEL;
        pt->layer_mask = lp_emitter_layer_mask(em, NSHVC_LIGHT_ALL);
        pt->variant = 1; /* 1 = ignition pop */
        pt->x = wx + lp_rand_range(-2.0f, 2.0f);
        pt->y = wy - 4.0f + lp_rand_range(-1.0f, 1.0f);
        pt->spawn_x = pt->x;
        pt->spawn_y = pt->y;
        pt->vx = lp_rand_range(-0.30f, 0.30f) * 60.0f * em->speed;
        pt->vy = -lp_rand_range(1.20f, 1.80f) * 60.0f * em->speed;
        pt->life = 14.0f / 60.0f;
        pt->size = 2.0f;
        pt->alpha = em->alpha * fade;
    }
}

static void spawn_brazier_idle_ember(int em_idx, int brazier_slot, const ParticleEmitter *em,
                                     float wx, float wy, float fade)
{
    /* Straight cold idle ember: 1x1, faster straighter draft (-0.55 px/f), minimal 1px sway, 35..50f life. */
    SimParticle *pt = lp_alloc();
    float period_frames = lp_rand_range(80.0f, 110.0f);
    pt->screen_space = false;
    pt->emitter_idx = (int8_t)em_idx;
    pt->kind = PARTICLE_BRAZIER;
    pt->shape = NSHVC_PARTICLE_PIXEL;
    pt->layer_mask = lp_emitter_layer_mask(em, NSHVC_LIGHT_ALL);
    pt->variant = 0; /* 0 = idle cold ember */
    pt->x = wx + lp_rand_range(-2.0f, 2.0f);
    pt->y = wy - 5.0f + lp_rand_range(-1.0f, 1.0f);
    pt->spawn_x = pt->x;
    pt->spawn_y = pt->y;
    pt->vy = -lp_rand_range(0.48f, 0.62f) * 60.0f * em->speed;
    pt->phase = lp_rand_range(0.0f, 6.2831853f);
    pt->life = lp_rand_range(35.0f, 50.0f) / 60.0f;
    pt->size = 1.0f;
    pt->alpha = em->alpha * fade;
    pt->u.brazier.slot = (uint8_t)brazier_slot;
    pt->u.brazier.max_rise = em->ceiling > 0.5f ? em->ceiling : lp_rand_range(22.0f, 28.0f);
    pt->u.brazier.swirl_amp = 1.0f;
    pt->u.brazier.swirl_omega = (6.2831853f / period_frames) * 60.0f;
}

static void brazier_step_emitter(const ParticleStepCtx *ctx, int em_idx,
                                 const ParticleEmitter *em, float fade)
{
    const LightingScene *S = ctx->scene;
    if (ctx->world || S == NULL) {
        return;
    }

    /* If a scene has no tile_rules (e.g. user stamped BRAZIER onto another map), emit from em->wx/wy. */
    if (S->tile_rule_count <= 0) {
        int cap = (int)roundf(em->rate);
        if (cap < 1) cap = 1;
        if (cap > 12) cap = 12;
        float *timer = lp_emit_timer(em_idx);
        *timer -= ctx->dt_frames;
        if (*timer <= 0.0f) {
            if (count_brazier_idle(em_idx, -1) < cap) {
                spawn_brazier_idle_ember(em_idx, 0, em, em->wx, em->wy, fade);
            }
            *timer = lp_rand_range(16.0f, 30.0f);
        }
        return;
    }

    bool still_lit[MAX_TRACKED_BRAZIERS];
    memset(still_lit, 0, sizeof still_lit);

    bool layer_used[3] = { false, false, false };
    for (int ri = 0; ri < S->tile_rule_count; ri++) {
        if (S->tile_rules[ri].layer < 3) {
            layer_used[S->tile_rules[ri].layer] = true;
        }
    }

    for (unsigned layer = 0; layer < 3; layer++) {
        if (!layer_used[layer]) {
            continue;
        }
        const MapLayer *ml = &field_map.layers[layer];
        for (unsigned r = 0; r < ml->rows && r < MAP_SIDE; r++) {
            for (unsigned c = 0; c < ml->columns && c < MAP_SIDE; c++) {
                u16 tid = field_map.tiles[layer][r][c];
                if (tid == 0) {
                    continue;
                }
                for (int ri = 0; ri < S->tile_rule_count; ri++) {
                    const TileLightRule *tr = &S->tile_rules[ri];
                    if (tr->layer != layer || tr->tile_id != tid || r < tr->min_row) {
                        continue;
                    }
                    if (ls_eval_only_when_weight(S, tr->only_when, ctx->smooth_w) <= 0.001f) {
                        continue;
                    }
                    float wx = (float)(c * 16) + tr->offset_x;
                    float wy = (float)(r * 16) + tr->offset_y;

                    int slot = -1;
                    int free_slot = -1;
                    for (int b = 0; b < MAX_TRACKED_BRAZIERS; b++) {
                        if (tracked_braziers[b].active) {
                            if (tracked_braziers[b].layer == (u8)layer &&
                                tracked_braziers[b].col == (u16)c &&
                                tracked_braziers[b].row == (u16)r) {
                                slot = b;
                                break;
                            }
                        } else if (free_slot < 0) {
                            free_slot = b;
                        }
                    }
                    if (slot >= 0) {
                        still_lit[slot] = true;
                        tracked_braziers[slot].wx = wx;
                        tracked_braziers[slot].wy = wy;
                    } else if (free_slot >= 0) {
                        tracked_braziers[free_slot] = (TrackedBrazier){
                            .active = true,
                            .layer = (u8)layer,
                            .col = (u16)c,
                            .row = (u16)r,
                            .wx = wx,
                            .wy = wy,
                            .idle_timer = lp_rand_range(12.0f, 32.0f)
                        };
                        still_lit[free_slot] = true;
                        if (ctx->allow_pop && braziers_primed) {
                            spawn_brazier_ignition_pop(em_idx, em, wx, wy, fade);
                        }
                    }
                    break;
                }
            }
        }
    }

    int global_cap = (int)roundf(em->rate);
    if (global_cap < 1) global_cap = 1;
    if (global_cap > 12) global_cap = 12;

    int global_active = count_brazier_idle(em_idx, -1);
    for (int b = 0; b < MAX_TRACKED_BRAZIERS; b++) {
        if (!tracked_braziers[b].active) {
            continue;
        }
        if (!still_lit[b]) {
            tracked_braziers[b].active = false;
            continue;
        }
        float lx = ls_layer_world_to_pic_x(tracked_braziers[b].layer, tracked_braziers[b].wx);
        float ly = ls_layer_world_to_pic_y(tracked_braziers[b].layer, tracked_braziers[b].wy);
        if (lx < -4.0f || lx > ctx->pic_w + 4.0f || ly < -4.0f || ly > ctx->pic_h + 4.0f) {
            continue;
        }
        tracked_braziers[b].idle_timer -= ctx->dt_frames;
        if (tracked_braziers[b].idle_timer <= 0.0f) {
            if (global_active < global_cap && count_brazier_idle(em_idx, b) < 2) {
                spawn_brazier_idle_ember(em_idx, b, em, tracked_braziers[b].wx, tracked_braziers[b].wy, fade);
                global_active++;
            }
            tracked_braziers[b].idle_timer = lp_rand_range(18.0f, 36.0f);
        }
    }
    braziers_primed = true;
}

static bool brazier_step_particle(const ParticleStepCtx *ctx, SimParticle *pt)
{
    if (pt->variant == 1) {
        pt->x += pt->vx * ctx->dt;
        pt->y += pt->vy * ctx->dt;
        pt->vy *= expf(-2.6f * ctx->dt);
        return true;
    }
    pt->y += pt->vy * ctx->dt;
    return (pt->spawn_y - pt->y) < pt->u.brazier.max_rise;
}

static bool brazier_render_particle(const ParticleRenderCtx *ctx, const SimParticle *pt,
                                    float px, float py, nshvc_particle *out)
{
    (void)ctx;
    /* 4-Step Cold Flame Ramp: #FFFFFF -> #8CE8FF -> #3068D8 -> #1C1854 (blinking). */
    float r, g, b;
    float pw = 1.0f, ph = 1.0f;
    float sway = 0.0f;

    if (pt->variant == 1) {
        float frac = pt->life > 0.001f ? ls_clampf(pt->age / pt->life, 0.0f, 1.0f) : 1.0f;
        int fnum = (int)floorf(pt->age * 60.0f);
        if (frac < 0.20f) {
            pw = 2.0f; ph = 2.0f;
            r = 1.0f; g = 1.0f; b = 1.0f;
        } else if (frac < 0.55f) {
            r = 140.0f / 255.0f; g = 232.0f / 255.0f; b = 255.0f / 255.0f;
        } else if (frac < 0.85f) {
            r = 48.0f / 255.0f; g = 104.0f / 255.0f; b = 216.0f / 255.0f;
        } else {
            if ((fnum & 1) != 0) {
                return false;
            }
            r = 28.0f / 255.0f; g = 24.0f / 255.0f; b = 84.0f / 255.0f;
        }
    } else {
        int tick = 0;
        float step_frac = lp_tick15_frac(pt->age, pt->life, &tick);
        sway = roundf(sinf(pt->age * pt->u.brazier.swirl_omega + pt->phase) * pt->u.brazier.swirl_amp);
        if (step_frac < 0.45f) {
            r = 140.0f / 255.0f; g = 232.0f / 255.0f; b = 255.0f / 255.0f;
        } else if (step_frac < 0.80f) {
            r = 48.0f / 255.0f; g = 104.0f / 255.0f; b = 216.0f / 255.0f;
        } else {
            if ((tick & 1) != 0) {
                return false;
            }
            r = 28.0f / 255.0f; g = 24.0f / 255.0f; b = 84.0f / 255.0f;
        }
    }
    lp_emit_pixel(out, px + sway, py, pw, ph, r, g, b, pt->alpha, pt->layer_mask);
    return true;
}

const ParticleKindOps lp_ops_brazier = {
    .step_emitter    = brazier_step_emitter,
    .step_particle   = brazier_step_particle,
    .render_particle = brazier_render_particle
};

/* ---- PARTICLE_BLACK_WIND ---- */

static bool sanctum_black_wind_cue(float dt, bool allow_pop, bool *out_dlg_open)
{
    enum {
        SONG_BATTLE_WITH_MAGUS = 0x28,
        MAGUS_DIALOGUE_LIST    = 10,
        MAGUS_BLACK_WIND_TEXT  = 0x5B,
        MAGUS_CAPE_WIND_ANIM   = 0x22
    };

    if (!allow_pop) {
        *out_dlg_open = false;
        return false;
    }

    if (game.song == SONG_BATTLE_WITH_MAGUS) {
        if (!song28_was_playing) {
            song28_was_playing = true;
            song28_elapsed = 0.0f;
        } else {
            song28_elapsed += dt;
        }
    } else {
        song28_was_playing = false;
        song28_elapsed = 0.0f;
    }

    /* Song 0x28 Tracks 4 & 5 play the PMOD howling wind intro from ~8.0s to ~21.5s. */
    bool howl_audio = (game.song == SONG_BATTLE_WITH_MAGUS &&
                       song28_elapsed >= 7.8f && song28_elapsed <= 21.5f);

    /* Magus's billowing cape animation (AA 22) plays during the wind buildup & dialogue. */
    bool magus_cape_wind = false;
    for (unsigned oi = 0; oi < object_count && oi < FIELD_OBJECTS; oi++) {
        const FieldObject *o = &field_objects[oi];
        if (o->type == 3 && o->kind == 0x06 && o->drawing_state > 0 && o->in_picture != 0) {
            if (o->animation_kind == ANIMATE_LOOP && o->animation == MAGUS_CAPE_WIND_ANIM) {
                magus_cape_wind = true;
            }
            break;
        }
    }

    bool wind_dlg = (dialogue_is_open() && !dialogue.own_text &&
                     dialogue.list == MAGUS_DIALOGUE_LIST &&
                     dialogue.text == MAGUS_BLACK_WIND_TEXT);
    *out_dlg_open = wind_dlg;

    return howl_audio || magus_cape_wind || wind_dlg;
}

static void spawn_black_wind_streak(const ParticleStepCtx *ctx, int em_idx,
                                    const ParticleEmitter *em, float fade)
{
    float y_lo = 74.0f;
    float y_hi = ctx->pic_h - 14.0f;
    if (dialogue_is_open()) {
        if (dialogue.place == DIALOGUE_BOTTOM) {
            y_hi = ctx->pic_h - 82.0f;
        } else if (dialogue.place == DIALOGUE_TOP) {
            y_lo = 84.0f;
        }
    }
    if (y_hi < y_lo + 16.0f) {
        y_hi = y_lo + 16.0f;
    }

    SimParticle *pt = lp_alloc();
    pt->screen_space = true;
    pt->emitter_idx = (int8_t)em_idx;
    pt->kind = PARTICLE_BLACK_WIND;
    pt->shape = NSHVC_PARTICLE_PIXEL;
    pt->layer_mask = lp_emitter_layer_mask(
        em, (uint8_t)(NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP));
    pt->variant = (lp_rand01() < 0.50f) ? 4 : 6; /* 4x1 or 6x1 horizontal pixel line */
    pt->x = lp_rand_range(-8.0f, ctx->pic_w - 48.0f);
    pt->y = lp_rand_range(y_lo, y_hi);
    pt->spawn_x = pt->x;
    pt->spawn_y = pt->y;
    pt->vx = lp_rand_range(2.5f, 3.5f) * 60.0f * em->speed;
    pt->life = lp_rand_range(20.0f, 30.0f) / 60.0f;
    pt->size = 1.0f;
    pt->alpha = em->alpha * fade;
}

static void black_wind_step_emitter(const ParticleStepCtx *ctx, int em_idx,
                                    const ParticleEmitter *em, float fade)
{
    int cap = (int)roundf(em->rate);
    if (cap < 4) cap = 4;
    if (cap > 6) cap = 6;

    float *timer = lp_emit_timer(em_idx);
    if (!ctx->world && ctx->place == 0x0AC) {
        bool wind_dlg = false;
        bool cue = sanctum_black_wind_cue(ctx->dt, ctx->allow_pop, &wind_dlg);
        bool edge = (cue && !black_wind_cue_prev) || (wind_dlg && !black_wind_dlg_prev);
        black_wind_cue_prev = cue;
        black_wind_dlg_prev = wind_dlg;

        if (!cue) {
            wind_gust_active[em_idx] = false;
            wind_gust_timer[em_idx] = 0.0f;
            return;
        }
        if (edge) {
            wind_gust_active[em_idx] = true;
            wind_gust_timer[em_idx] = 38.0f;
            *timer = 0.0f;
        } else {
            wind_gust_timer[em_idx] -= ctx->dt_frames;
            if (wind_gust_timer[em_idx] <= 0.0f) {
                wind_gust_active[em_idx] = !wind_gust_active[em_idx];
                if (wind_gust_active[em_idx]) {
                    wind_gust_timer[em_idx] = lp_rand_range(32.0f, 42.0f);
                    *timer = 0.0f;
                } else {
                    wind_gust_timer[em_idx] = lp_rand_range(18.0f, 30.0f);
                }
            }
        }
    } else {
        /* Fallback for non-Sanctum maps: quiet 120..180f, then 30f gust of 4..6 streaks. */
        wind_gust_timer[em_idx] -= ctx->dt_frames;
        if (wind_gust_timer[em_idx] <= 0.0f) {
            wind_gust_active[em_idx] = !wind_gust_active[em_idx];
            if (wind_gust_active[em_idx]) {
                wind_gust_timer[em_idx] = 30.0f;
                *timer = 0.0f;
            } else {
                wind_gust_timer[em_idx] = lp_rand_range(120.0f, 180.0f);
            }
        }
    }

    if (wind_gust_active[em_idx]) {
        *timer -= ctx->dt_frames;
        if (*timer <= 0.0f && lp_count_emitter(em_idx) < cap) {
            spawn_black_wind_streak(ctx, em_idx, em, fade);
            *timer = lp_rand_range(4.0f, 7.0f);
        }
    }
}

static bool black_wind_step_particle(const ParticleStepCtx *ctx, SimParticle *pt)
{
    pt->x += pt->vx * ctx->dt;
    return true;
}

static bool black_wind_render_particle(const ParticleRenderCtx *ctx, const SimParticle *pt,
                                       float px, float py, nshvc_particle *out)
{
    (void)ctx;
    float step_frac = lp_tick15_frac(pt->age, pt->life, NULL);
    float r, g, b;
    if (step_frac < 0.55f) {
        r = 74.0f / 255.0f; g = 62.0f / 255.0f; b = 110.0f / 255.0f;
    } else {
        r = 46.0f / 255.0f; g = 38.0f / 255.0f; b = 74.0f / 255.0f;
    }
    lp_emit_pixel(out, px, py, (float)(pt->variant ? pt->variant : 4), 1.0f,
                  r, g, b, pt->alpha, pt->layer_mask);
    return true;
}

const ParticleKindOps lp_ops_black_wind = {
    .step_emitter    = black_wind_step_emitter,
    .step_particle   = black_wind_step_particle,
    .render_particle = black_wind_render_particle
};

/* ---- PARTICLE_MANA_SIPHON ---- */

static void mana_siphon_step_emitter(const ParticleStepCtx *ctx, int em_idx,
                                     const ParticleEmitter *em, float fade)
{
    int cap = (int)roundf(em->rate);
    if (cap < 1) cap = 1;
    if (cap > 8) cap = 8;

    float *timer = lp_emit_timer(em_idx);
    *timer -= ctx->dt_frames;
    if (*timer > 0.0f || lp_count_emitter(em_idx) >= cap) {
        return;
    }

    float side = (lp_rand01() < 0.5f) ? -1.0f : 1.0f;
    float ang = lp_rand_range(-0.85f, 0.85f);
    float rx = lp_rand_range(em->spread_x * 0.66f, em->spread_x);
    float ry = lp_rand_range(em->spread_y * 0.50f, em->spread_y);

    SimParticle *pt = lp_alloc();
    pt->screen_space = false;
    pt->emitter_idx = (int8_t)em_idx;
    pt->kind = PARTICLE_MANA_SIPHON;
    pt->shape = NSHVC_PARTICLE_PIXEL;
    pt->layer_mask = lp_emitter_layer_mask(
        em, (uint8_t)(NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP));
    pt->x = em->wx + side * cosf(ang) * rx;
    pt->y = em->wy + sinf(ang) * ry;
    pt->spawn_x = pt->x;
    pt->spawn_y = pt->y;
    pt->life = lp_rand_range(40.0f, 60.0f) / 60.0f;
    pt->size = 1.0f;
    pt->alpha = em->alpha * fade;
    pt->u.siphon.target_x = em->wx;
    pt->u.siphon.target_y = em->wy;
    pt->u.siphon.right_hand = (side > 0.0f);

    *timer = lp_rand_range(6.0f, 14.0f);
}

static bool mana_siphon_step_particle(const ParticleStepCtx *ctx, SimParticle *pt)
{
    float dx = pt->u.siphon.target_x - pt->x;
    float dy = pt->u.siphon.target_y - pt->y;
    float dist = sqrtf(dx * dx + dy * dy);
    if (dist < 7.0f) {
        return false;
    }
    float frac = ls_clampf(pt->age / pt->life, 0.0f, 1.0f);
    float spd = (0.40f + 1.40f * frac * frac) * 60.0f;
    float nx = dx / dist;
    float ny = dy / dist;
    float hand = pt->u.siphon.right_hand ? 1.0f : -1.0f;
    float swirl = 0.42f * (1.0f - frac);
    float dir_x = nx * 1.15f - ny * swirl * hand;
    float dir_y = ny * 0.85f + nx * swirl * hand;
    float dl = sqrtf(dir_x * dir_x + dir_y * dir_y);
    if (dl > 0.001f) {
        dir_x /= dl;
        dir_y /= dl;
    }
    pt->x += dir_x * spd * ctx->dt;
    pt->y += dir_y * spd * ctx->dt;
    return true;
}

static bool mana_siphon_render_particle(const ParticleRenderCtx *ctx, const SimParticle *pt,
                                        float px, float py, nshvc_particle *out)
{
    (void)ctx;
    /* #382068 (outer) -> #8E54E8 (mid) -> #E4C8FF (final 3 frames before vanishing). */
    float dx = pt->u.siphon.target_x - pt->x;
    float dy = pt->u.siphon.target_y - pt->y;
    float dist = sqrtf(dx * dx + dy * dy);
    float rem_frames = (pt->life - pt->age) * 60.0f;
    float step_frac = lp_tick15_frac(pt->age, pt->life, NULL);
    float r, g, b;

    if (rem_frames <= 3.5f || dist < 13.0f) {
        r = 228.0f / 255.0f; g = 200.0f / 255.0f; b = 255.0f / 255.0f;
    } else if (step_frac >= 0.45f) {
        r = 142.0f / 255.0f; g = 84.0f / 255.0f; b = 232.0f / 255.0f;
    } else {
        r = 56.0f / 255.0f; g = 32.0f / 255.0f; b = 104.0f / 255.0f;
    }
    lp_emit_pixel(out, px, py, 1.0f, 1.0f, r, g, b, pt->alpha, pt->layer_mask);
    return true;
}

const ParticleKindOps lp_ops_mana_siphon = {
    .step_emitter    = mana_siphon_step_emitter,
    .step_particle   = mana_siphon_step_particle,
    .render_particle = mana_siphon_render_particle
};

/* ---- PARTICLE_ALTAR_STATIC ---- */

static void altar_static_step_emitter(const ParticleStepCtx *ctx, int em_idx,
                                      const ParticleEmitter *em, float fade)
{
    int cap = (int)roundf(em->rate);
    if (cap < 1) cap = 1;
    if (cap > 3) cap = 3;

    float *timer = lp_emit_timer(em_idx);
    *timer -= ctx->dt_frames;
    if (*timer > 0.0f || lp_count_emitter(em_idx) >= cap) {
        return;
    }

    float ox = 0.0f, oy = 0.0f;
    for (int tries = 0; tries < 12; tries++) {
        ox = lp_rand_range(-em->spread_x, em->spread_x);
        oy = lp_rand_range(-em->spread_y, em->spread_y);
        if (ox * ox + oy * oy >= 16.0f * 16.0f) {
            break;
        }
    }

    SimParticle *pt = lp_alloc();
    pt->screen_space = false;
    pt->emitter_idx = (int8_t)em_idx;
    pt->kind = PARTICLE_ALTAR_STATIC;
    pt->shape = NSHVC_PARTICLE_PIXEL;
    pt->layer_mask = lp_emitter_layer_mask(
        em, (uint8_t)(NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP));
    pt->x = em->wx + ox;
    pt->y = em->wy + oy;
    pt->spawn_x = pt->x;
    pt->spawn_y = pt->y;
    pt->life = 4.0f / 60.0f;
    pt->size = 2.0f;
    pt->alpha = em->alpha * fade;

    *timer = lp_rand_range(22.0f, 52.0f);
}

static bool altar_static_step_particle(const ParticleStepCtx *ctx, SimParticle *pt)
{
    (void)ctx;
    (void)pt;
    return true;
}

static bool altar_static_render_particle(const ParticleRenderCtx *ctx, const SimParticle *pt,
                                         float px, float py, nshvc_particle *out)
{
    (void)ctx;
    int fnum = (int)floorf(pt->age * 60.0f);
    bool flash = (fnum == 2);
    float r = flash ? 1.0f : (216.0f / 255.0f);
    float g = flash ? 1.0f : (96.0f / 255.0f);
    lp_emit_pixel(out, px, py, 2.0f, 2.0f, r, g, 1.0f, pt->alpha, pt->layer_mask);
    out->size = 2.0f;
    return true;
}

const ParticleKindOps lp_ops_altar_static = {
    .step_emitter    = altar_static_step_emitter,
    .step_particle   = altar_static_step_particle,
    .render_particle = altar_static_render_particle
};
