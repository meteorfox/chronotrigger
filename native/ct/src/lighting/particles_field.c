/*
 * particles_field.c: general map particle archetypes (campfire embers, perimeter
 * fireflies, canopy moon-motes, spores, sparks, and sunlit dust).
 */
#include <math.h>

#include "lighting/particles_internal.h"

/* ---- Shared helpers for field emitters ---- */

static bool pick_perimeter_point(const ParticleEmitter *em, float excl_x, float excl_y, float excl_r,
                                 bool canopy_zone, float *out_x, float *out_y)
{
    for (int tries = 0; tries < 24; tries++) {
        float x, y;
        if (canopy_zone) {
            x = em->wx + lp_rand_range(-em->spread_x, em->spread_x);
            y = em->wy + lp_rand_range(-em->spread_y, em->spread_y);
        } else {
            /* Concentrate spawns in the outer 25% framing band: left/right trees and upper canopy. */
            float zone = lp_rand01();
            if (zone < 0.36f) {
                x = em->wx - lp_rand_range(em->spread_x * 0.56f, em->spread_x);
                y = em->wy + lp_rand_range(-em->spread_y, em->spread_y * 0.45f);
            } else if (zone < 0.72f) {
                x = em->wx + lp_rand_range(em->spread_x * 0.56f, em->spread_x);
                y = em->wy + lp_rand_range(-em->spread_y, em->spread_y * 0.45f);
            } else {
                x = em->wx + lp_rand_range(-em->spread_x * 0.92f, em->spread_x * 0.92f);
                y = em->wy - lp_rand_range(em->spread_y * 0.68f, em->spread_y);
            }
        }
        float dx = x - excl_x;
        float dy = y - excl_y;
        if (dx * dx + dy * dy >= excl_r * excl_r) {
            *out_x = x;
            *out_y = y;
            return true;
        }
    }
    return false;
}

static void pick_box_point(const ParticleEmitter *em, float excl_x, float excl_y, float excl_r,
                           float *out_x, float *out_y)
{
    float sx = em->wx + lp_rand_range(-em->spread_x, em->spread_x);
    float sy = em->wy + lp_rand_range(-em->spread_y, em->spread_y);
    if (em->excl_r > 0.5f) {
        for (int tries = 0; tries < 16; tries++) {
            float dx = sx - excl_x;
            float dy = sy - excl_y;
            if (dx * dx + dy * dy >= excl_r * excl_r) {
                break;
            }
            sx = em->wx + lp_rand_range(-em->spread_x, em->spread_x);
            sy = em->wy + lp_rand_range(-em->spread_y, em->spread_y);
        }
    }
    *out_x = sx;
    *out_y = sy;
}

static SimParticle *init_field_particle(int em_idx, const ParticleEmitter *em,
                                        float sx, float sy, float fade, uint8_t default_mask)
{
    SimParticle *pt = lp_alloc();
    pt->screen_space = false;
    pt->emitter_idx = (int8_t)em_idx;
    pt->kind = (uint8_t)em->kind;
    pt->shape = NSHVC_PARTICLE_PIXEL;
    pt->layer_mask = lp_emitter_layer_mask(em, default_mask);
    pt->x = sx;
    pt->y = sy;
    pt->spawn_x = sx;
    pt->spawn_y = sy;
    pt->phase = lp_rand_range(0.0f, 6.2831853f);
    pt->r = em->r;
    pt->g = em->g;
    pt->b = em->b;
    pt->alpha = em->alpha * fade;
    pt->size = 1.0f;
    return pt;
}

static bool render_plain_pixel(const ParticleRenderCtx *ctx, const SimParticle *pt,
                               float px, float py, nshvc_particle *out)
{
    (void)ctx;
    lp_emit_pixel(out, px, py, 1.0f, 1.0f, pt->r, pt->g, pt->b, pt->alpha, pt->layer_mask);
    return true;
}

/* ---- PARTICLE_EMBERS ---- */

static void embers_step_emitter(const ParticleStepCtx *ctx, int em_idx,
                                const ParticleEmitter *em, float fade)
{
    int cap = (int)roundf(em->rate);
    if (cap < 1) cap = 1;
    if (cap > 12) cap = 12;

    float *timer = lp_emit_timer(em_idx);
    *timer -= ctx->dt_frames;
    if (*timer > 0.0f) {
        return;
    }
    if (lp_count_emitter(em_idx) < cap) {
        float ex = em->wx, ey = em->wy, er = 68.0f;
        lp_find_exclusion_anchor(ctx->scene, em, &ex, &ey, &er);
        float sx, sy;
        pick_box_point(em, ex, ey, er, &sx, &sy);

        float life_frames = lp_rand_range(50.0f, 85.0f);
        float period_frames = lp_rand_range(90.0f, 120.0f);
        SimParticle *pt = init_field_particle(em_idx, em, sx, sy, fade, NSHVC_LIGHT_ALL);
        pt->variant = (lp_rand01() < 0.50f) ? 1 : 0; /* 2x2 or 1x2 at ignition */
        pt->life = life_frames / 60.0f;
        pt->vy = -lp_rand_range(0.35f, 0.50f) * 60.0f * em->speed;
        pt->u.ember.vy_end = -0.15f * 60.0f * em->speed;
        pt->u.ember.max_rise = em->ceiling > 0.5f ? em->ceiling : lp_rand_range(20.0f, 28.0f);
        pt->u.ember.swirl_amp = lp_rand_range(1.0f, 2.0f);
        pt->u.ember.swirl_omega = (6.2831853f / period_frames) * 60.0f;
    }
    /* Jittered 18..40 frame spawn interval so embers never form a mechanical line. */
    *timer = lp_rand_range(18.0f, 40.0f);
}

static bool embers_step_particle(const ParticleStepCtx *ctx, SimParticle *pt)
{
    float frac = ls_clampf(pt->age / pt->life, 0.0f, 1.0f);
    float cur_vy = pt->vy + (pt->u.ember.vy_end - pt->vy) * frac;
    pt->y += cur_vy * ctx->dt;
    return (pt->spawn_y - pt->y) < pt->u.ember.max_rise;
}

static bool embers_render_particle(const ParticleRenderCtx *ctx, const SimParticle *pt,
                                   float px, float py, nshvc_particle *out)
{
    (void)ctx;
    int tick = 0;
    float step_frac = lp_tick15_frac(pt->age, pt->life, &tick);
    float sway = roundf(sinf(pt->age * pt->u.ember.swirl_omega + pt->phase) * pt->u.ember.swirl_amp);
    float pw = 1.0f, ph = 1.0f;
    float r, g, b;

    if (step_frac < 0.15f) {
        /* Stage 1: Ignition (#FFE699, 2x2 or 1x2) */
        pw = pt->variant ? 1.0f : 2.0f;
        ph = 2.0f;
        r = 255.0f / 255.0f; g = 230.0f / 255.0f; b = 153.0f / 255.0f;
    } else if (step_frac < 0.50f) {
        /* Stage 2: Drift (#FFA541, 1x1) */
        r = 255.0f / 255.0f; g = 165.0f / 255.0f; b = 65.0f / 255.0f;
    } else if (step_frac < 0.80f) {
        /* Stage 3: Cooling (#FF5514, 1x1) */
        r = 255.0f / 255.0f; g = 85.0f / 255.0f; b = 20.0f / 255.0f;
    } else {
        /* Stage 4: Burnout (#8A2410, 1x1 blinking every other 4-frame tick) */
        if ((tick & 1) != 0) {
            return false;
        }
        r = 138.0f / 255.0f; g = 36.0f / 255.0f; b = 16.0f / 255.0f;
    }
    lp_emit_pixel(out, px + sway, py, pw, ph, r, g, b, pt->alpha, pt->layer_mask);
    return true;
}

const ParticleKindOps lp_ops_embers = {
    .step_emitter    = embers_step_emitter,
    .step_particle   = embers_step_particle,
    .render_particle = embers_render_particle
};

/* ---- PARTICLE_FIREFLIES ---- */

static int count_lit_fireflies(void)
{
    int count = 0;
    const SimParticle *pool = lp_pool(&count);
    int lit = 0;
    for (int i = 0; i < count; i++) {
        if (pool[i].kind == PARTICLE_FIREFLIES && pool[i].u.firefly.state != FF_OFF) {
            lit++;
        }
    }
    return lit;
}

static void fireflies_step_emitter(const ParticleStepCtx *ctx, int em_idx,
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
    float ex = em->wx, ey = em->wy, er = 68.0f;
    lp_find_exclusion_anchor(ctx->scene, em, &ex, &ey, &er);
    float sx, sy;
    if (!pick_perimeter_point(em, ex, ey, er + 6.0f, false, &sx, &sy)) {
        return;
    }

    float ang = lp_rand_range(0.0f, 6.2831853f);
    float spd = lp_rand_range(0.08f, 0.15f) * 60.0f * em->speed;
    uint8_t def_mask = (lp_rand01() < 0.60f)
                     ? (uint8_t)(NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP)
                     : (uint8_t)(NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP);
    SimParticle *pt = init_field_particle(em_idx, em, sx, sy, fade, def_mask);
    pt->life = lp_rand_range(18.0f, 30.0f);
    pt->vx = cosf(ang) * spd;
    pt->vy = sinf(ang) * spd;
    pt->u.firefly.state = FF_OFF;
    pt->u.firefly.dying = false;
    pt->u.firefly.timer = lp_rand_range(150.0f, 300.0f);
    pt->u.firefly.peak_len = lp_rand_range(16.0f, 24.0f);
    pt->u.firefly.dir_timer = lp_rand_range(35.0f, 65.0f);
    pt->u.firefly.excl_x = ex;
    pt->u.firefly.excl_y = ey;
    pt->u.firefly.excl_r = er;

    *timer = lp_rand_range(24.0f, 60.0f);
}

static bool fireflies_step_particle(const ParticleStepCtx *ctx, SimParticle *pt)
{
    pt->x += pt->vx * ctx->dt;
    pt->y += pt->vy * ctx->dt;

    /* Gentle aimless direction update every ~60 frames. */
    pt->u.firefly.dir_timer -= ctx->dt_frames;
    if (pt->u.firefly.dir_timer <= 0.0f) {
        float cur_ang = atan2f(pt->vy, pt->vx);
        float next_ang = cur_ang + lp_rand_range(-1.05f, 1.05f);
        float spd = lp_rand_range(0.08f, 0.15f) * 60.0f;
        pt->vx = cosf(next_ang) * spd;
        pt->vy = sinf(next_ang) * spd;
        pt->u.firefly.dir_timer = lp_rand_range(50.0f, 70.0f);
    }

    /* Enforce hard circular exclusion zone around the campfire. */
    float dx = pt->x - pt->u.firefly.excl_x;
    float dy = pt->y - pt->u.firefly.excl_y;
    float er = pt->u.firefly.excl_r;
    if (!pt->u.firefly.dying && (dx * dx + dy * dy < er * er)) {
        pt->u.firefly.dying = true;
        if (pt->u.firefly.state == FF_OFF) {
            return false;
        }
        pt->u.firefly.state = FF_FALL_DIM;
        pt->u.firefly.timer = 4.0f;
    }

    /* Blink FSM: Off (150-300f) -> Dim (4f) -> Peak (16-24f) -> Dim (4f) -> Off. */
    pt->u.firefly.timer -= ctx->dt_frames;
    if (pt->u.firefly.timer <= 0.0f) {
        if (pt->u.firefly.state == FF_OFF) {
            if (count_lit_fireflies() < 2) {
                pt->u.firefly.state = FF_RISE_DIM;
                pt->u.firefly.timer = 4.0f;
            } else {
                pt->u.firefly.timer = lp_rand_range(24.0f, 60.0f);
            }
        } else if (pt->u.firefly.state == FF_RISE_DIM) {
            pt->u.firefly.state = FF_PEAK;
            pt->u.firefly.timer = pt->u.firefly.peak_len;
        } else if (pt->u.firefly.state == FF_PEAK) {
            pt->u.firefly.state = FF_FALL_DIM;
            pt->u.firefly.timer = 4.0f;
        } else {
            if (pt->u.firefly.dying) {
                return false;
            }
            pt->u.firefly.state = FF_OFF;
            pt->u.firefly.timer = lp_rand_range(150.0f, 300.0f);
            pt->u.firefly.peak_len = lp_rand_range(16.0f, 24.0f);
        }
    }
    return true;
}

static bool fireflies_render_particle(const ParticleRenderCtx *ctx, const SimParticle *pt,
                                      float px, float py, nshvc_particle *out)
{
    (void)ctx;
    if (pt->u.firefly.state == FF_OFF) {
        return false;
    }
    float r, g, b;
    if (pt->u.firefly.state == FF_PEAK) {
        /* Peak muted chartreuse: #9EC46B */
        r = 158.0f / 255.0f; g = 196.0f / 255.0f; b = 107.0f / 255.0f;
    } else {
        /* Dim step-on / step-off: #3B5238 */
        r = 59.0f / 255.0f; g = 82.0f / 255.0f; b = 56.0f / 255.0f;
    }
    lp_emit_pixel(out, px, py, 1.0f, 1.0f, r, g, b, pt->alpha, pt->layer_mask);
    return true;
}

const ParticleKindOps lp_ops_fireflies = {
    .step_emitter    = fireflies_step_emitter,
    .step_particle   = fireflies_step_particle,
    .render_particle = fireflies_render_particle
};

/* ---- PARTICLE_CANOPY ---- */

static void canopy_step_emitter(const ParticleStepCtx *ctx, int em_idx,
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
    float ex = em->wx, ey = em->wy, er = 68.0f;
    lp_find_exclusion_anchor(ctx->scene, em, &ex, &ey, &er);
    float sx, sy;
    if (!pick_perimeter_point(em, ex, ey, er, true, &sx, &sy)) {
        return;
    }

    uint8_t def_mask = (uint8_t)(NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP);
    SimParticle *pt = init_field_particle(em_idx, em, sx, sy, fade, def_mask);
    pt->life = em->life * lp_rand_range(0.75f, 1.35f);
    pt->vx = 0.06f * 60.0f * em->speed;
    pt->vy = 0.08f * 60.0f * em->speed;
    pt->u.mote.glint_start = lp_rand_range(0.18f, 0.78f);
    pt->u.mote.jitter_timer = lp_rand_range(20.0f, 45.0f);
    pt->u.mote.excl_x = ex;
    pt->u.mote.excl_y = ey;
    pt->u.mote.excl_r = er;

    *timer = lp_rand_range(24.0f, 60.0f);
}

static bool canopy_step_particle(const ParticleStepCtx *ctx, SimParticle *pt)
{
    pt->x += pt->vx * ctx->dt;
    pt->y += pt->vy * ctx->dt;
    pt->u.mote.jitter_timer -= ctx->dt_frames;
    if (pt->u.mote.jitter_timer <= 0.0f) {
        pt->x += (lp_rand01() < 0.5f) ? -1.0f : 1.0f;
        pt->u.mote.jitter_timer = 45.0f;
    }
    float dx = pt->x - pt->u.mote.excl_x;
    float dy = pt->y - pt->u.mote.excl_y;
    float er = pt->u.mote.excl_r;
    return (dx * dx + dy * dy) >= er * er;
}

static bool canopy_render_particle(const ParticleRenderCtx *ctx, const SimParticle *pt,
                                   float px, float py, nshvc_particle *out)
{
    (void)ctx;
    float frac = pt->life > 0.001f ? ls_clampf(pt->age / pt->life, 0.0f, 1.0f) : 1.0f;
    bool glint = (frac >= pt->u.mote.glint_start && frac <= pt->u.mote.glint_start + 0.10f);
    /* Low-contrast slate (#2B3B5C) with optional 10% glint (#4A628A). */
    float r = glint ? (74.0f / 255.0f) : (43.0f / 255.0f);
    float g = glint ? (98.0f / 255.0f) : (59.0f / 255.0f);
    float b = glint ? (138.0f / 255.0f) : (92.0f / 255.0f);
    lp_emit_pixel(out, px, py, 1.0f, 1.0f, r, g, b, pt->alpha, pt->layer_mask);
    return true;
}

const ParticleKindOps lp_ops_canopy = {
    .step_emitter    = canopy_step_emitter,
    .step_particle   = canopy_step_particle,
    .render_particle = canopy_render_particle
};

/* ---- Generic rate-driven field archetypes: SPORES, SPARKS, DUST ---- */

static void step_rate_accumulator(const ParticleStepCtx *ctx, int em_idx,
                                  const ParticleEmitter *em, float fade,
                                  void (*spawn_fn)(const ParticleStepCtx *, int, const ParticleEmitter *, float))
{
    float *timer = lp_emit_timer(em_idx);
    *timer += em->rate * fade * ctx->dt;
    int spawns = 0;
    while (*timer >= 1.0f && spawns < 8) {
        *timer -= 1.0f;
        spawn_fn(ctx, em_idx, em, fade);
        spawns++;
    }
    if (*timer > 4.0f) {
        *timer = 0.0f;
    }
}

static void spawn_spore(const ParticleStepCtx *ctx, int em_idx, const ParticleEmitter *em, float fade)
{
    float ex = em->wx, ey = em->wy, er = 68.0f;
    lp_find_exclusion_anchor(ctx->scene, em, &ex, &ey, &er);
    float sx, sy;
    pick_box_point(em, ex, ey, er, &sx, &sy);

    SimParticle *pt = init_field_particle(em_idx, em, sx, sy, fade,
                                          (uint8_t)(NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP));
    pt->life = em->life * lp_rand_range(0.75f, 1.25f);
    pt->vx = lp_rand_range(-3.0f, 3.0f) * em->speed;
    pt->vy = lp_rand_range(-4.5f, -1.5f) * em->speed;
}

static void spores_step_emitter(const ParticleStepCtx *ctx, int em_idx,
                                const ParticleEmitter *em, float fade)
{
    step_rate_accumulator(ctx, em_idx, em, fade, spawn_spore);
}

const ParticleKindOps lp_ops_spores = {
    .step_emitter    = spores_step_emitter,
    .step_particle   = lp_step_ballistic,
    .render_particle = render_plain_pixel
};

static void spawn_spark(const ParticleStepCtx *ctx, int em_idx, const ParticleEmitter *em, float fade)
{
    float ex = em->wx, ey = em->wy, er = 68.0f;
    lp_find_exclusion_anchor(ctx->scene, em, &ex, &ey, &er);
    float sx, sy;
    pick_box_point(em, ex, ey, er, &sx, &sy);

    SimParticle *pt = init_field_particle(em_idx, em, sx, sy, fade, NSHVC_LIGHT_ALL);
    pt->shape = NSHVC_PARTICLE_SPARK;
    pt->life = em->life * lp_rand_range(0.68f, 1.35f);
    pt->size = em->size * lp_rand_range(0.75f, 1.25f);
    pt->vx = lp_rand_range(-16.0f, 16.0f) * em->speed;
    pt->vy = lp_rand_range(-34.0f, -14.0f) * em->speed;
    pt->additivity = 1.0f;
    pt->softness = 0.45f;
    pt->u.burst.ay = -5.0f * em->speed;
    pt->u.burst.drag = 1.15f;
    pt->u.burst.swirl_amp = lp_rand_range(6.0f, 14.0f) * em->speed;
    pt->u.burst.swirl_omega = lp_rand_range(3.5f, 6.0f);
}

static void sparks_step_emitter(const ParticleStepCtx *ctx, int em_idx,
                                const ParticleEmitter *em, float fade)
{
    step_rate_accumulator(ctx, em_idx, em, fade, spawn_spark);
}

const ParticleKindOps lp_ops_sparks = {
    .step_emitter    = sparks_step_emitter,
    .step_particle   = lp_step_ballistic,
    .render_particle = lp_render_soft_spark
};

static void spawn_dust(const ParticleStepCtx *ctx, int em_idx, const ParticleEmitter *em, float fade)
{
    float ex = em->wx, ey = em->wy, er = 68.0f;
    lp_find_exclusion_anchor(ctx->scene, em, &ex, &ey, &er);
    float sx, sy;
    pick_box_point(em, ex, ey, er, &sx, &sy);

    SimParticle *pt = init_field_particle(em_idx, em, sx, sy, fade, NSHVC_LIGHT_ALL);
    pt->life = em->life * lp_rand_range(0.75f, 1.25f);
    pt->vx = lp_rand_range(-0.6f, 0.7f) * em->speed;
    pt->vy = lp_rand_range(-0.3f, 0.9f) * em->speed;
    pt->u.mote.glint_start = lp_rand_range(0.18f, 0.68f);
    pt->u.mote.swirl_amp = lp_rand_range(2.6f, 5.2f) * em->speed;
    pt->u.mote.swirl_omega = lp_rand_range(0.65f, 1.35f) * (lp_rand01() < 0.5f ? -1.0f : 1.0f);
    pt->u.mote.pulse_freq = lp_rand_range(1.25f, 2.35f);
    pt->u.mote.pulse_depth = 0.72f;
}

static void dust_step_emitter(const ParticleStepCtx *ctx, int em_idx,
                              const ParticleEmitter *em, float fade)
{
    step_rate_accumulator(ctx, em_idx, em, fade, spawn_dust);
}

static bool dust_step_particle(const ParticleStepCtx *ctx, SimParticle *pt)
{
    /* Layered soft turbulent air currents: motes float, curl, and gently circle. */
    float t = pt->age;
    float p = pt->phase;
    float w1 = pt->u.mote.swirl_omega;
    float amp = pt->u.mote.swirl_amp;
    float w2 = fabsf(w1) * 0.57f + 0.31f;

    float turb_x = cosf(t * w1 + p) * amp
                 + sinf(t * w2 + p * 1.73f) * (amp * 0.48f);
    float turb_y = sinf(t * w1 + p) * (amp * 0.82f)
                 + cosf(t * w2 * 0.83f + p * 2.17f) * (amp * 0.42f);

    pt->x += (pt->vx + turb_x) * ctx->dt;
    pt->y += (pt->vy + turb_y) * ctx->dt;
    return true;
}

static bool dust_render_particle(const ParticleRenderCtx *ctx, const SimParticle *pt,
                                 float px, float py, nshvc_particle *out)
{
    (void)ctx;
    int tick = 0;
    float frac = lp_tick15_frac(pt->age, pt->life, &tick);
    /* Smooth life fade-in / fade-out envelope */
    float env = frac < 0.18f ? (frac / 0.18f)
              : frac > 0.76f ? (1.0f - (frac - 0.76f) / 0.24f)
              : 1.0f;

    /* Pop-in / pop-out visibility modulation as motes drift through turbulent sunlit eddies. */
    float pw = 0.5f + 0.5f * sinf(pt->age * pt->u.mote.pulse_freq + pt->phase * 1.9f);
    float pop_vis = ls_clampf((pw - 0.24f) / 0.52f, 0.0f, 1.0f);
    pop_vis = pop_vis * pop_vis * (3.0f - 2.0f * pop_vis);
    float vis = 1.0f + (pop_vis - 1.0f) * ls_clampf(pt->u.mote.pulse_depth, 0.0f, 1.0f);

    bool glint = (vis > 0.76f && frac >= pt->u.mote.glint_start && frac <= pt->u.mote.glint_start + 0.22f);
    float r = pt->r + (1.0f - pt->r) * (glint ? 0.65f : 0.22f);
    float g = pt->g + (1.0f - pt->g) * (glint ? 0.65f : 0.22f);
    float b = pt->b + (1.0f - pt->b) * (glint ? 0.65f : 0.22f);
    float a = pt->alpha * env * vis * (glint ? 1.00f : 0.85f);
    if (a <= 0.03f) {
        return false;
    }
    lp_emit_pixel(out, px, py, 1.0f, 1.0f, r, g, b, a, pt->layer_mask);
    out->additivity = (glint ? 0.65f : 0.42f) * vis;
    return true;
}

const ParticleKindOps lp_ops_dust = {
    .step_emitter    = dust_step_emitter,
    .step_particle   = dust_step_particle,
    .render_particle = dust_render_particle
};

/* ---- PARTICLE_GLIMMER (16-bit water, crystal, snow & glass twinkle glints) ---- */

static void spawn_glimmer(const ParticleStepCtx *ctx, int em_idx, const ParticleEmitter *em, float fade)
{
    float ex = em->wx, ey = em->wy, er = 68.0f;
    lp_find_exclusion_anchor(ctx->scene, em, &ex, &ey, &er);
    float sx, sy;
    pick_box_point(em, ex, ey, er, &sx, &sy);

    SimParticle *pt = init_field_particle(em_idx, em, sx, sy, fade,
                                          (uint8_t)(NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP));
    pt->life = em->life * lp_rand_range(0.75f, 1.25f);
    pt->vx = lp_rand_range(-0.6f, 0.6f) * em->speed;
    pt->vy = lp_rand_range(-0.4f, 0.4f) * em->speed;
}

static void glimmer_step_emitter(const ParticleStepCtx *ctx, int em_idx,
                                 const ParticleEmitter *em, float fade)
{
    step_rate_accumulator(ctx, em_idx, em, fade, spawn_glimmer);
}

static bool glimmer_step_particle(const ParticleStepCtx *ctx, SimParticle *pt)
{
    pt->x += pt->vx * ctx->dt;
    pt->y += pt->vy * ctx->dt;
    return true;
}

static bool glimmer_render_particle(const ParticleRenderCtx *ctx, const SimParticle *pt,
                                    float px, float py, nshvc_particle *out)
{
    (void)ctx;
    int tick = 0;
    float frac = lp_tick15_frac(pt->age, pt->life, &tick);
    if (frac >= 0.88f && (tick & 1) != 0) {
        return false;
    }

    float r = pt->r, g = pt->g, b = pt->b;
    float a = pt->alpha;
    float pw = 1.0f, ph = 1.0f;
    float ox = 0.0f, oy = 0.0f;

    if (frac < 0.22f) {
        a *= 0.45f;
    } else if (frac < 0.36f) {
        a *= 0.82f;
    } else if (frac < 0.50f) {
        /* Peak horizontal cross flash (3x1) */
        pw = 3.0f; ox = -1.0f;
        r += (1.0f - r) * 0.65f;
        g += (1.0f - g) * 0.65f;
        b += (1.0f - b) * 0.65f;
    } else if (frac < 0.64f) {
        /* Peak vertical cross flash (1x3) */
        ph = 3.0f; oy = -1.0f;
        r += (1.0f - r) * 0.65f;
        g += (1.0f - g) * 0.65f;
        b += (1.0f - b) * 0.65f;
    } else if (frac < 0.80f) {
        a *= 0.72f;
    } else {
        a *= 0.35f;
    }

    if (a <= 0.02f) {
        return false;
    }
    lp_emit_pixel(out, px + ox, py + oy, pw, ph, r, g, b, a, pt->layer_mask);
    return true;
}

const ParticleKindOps lp_ops_glimmer = {
    .step_emitter    = glimmer_step_emitter,
    .step_particle   = glimmer_step_particle,
    .render_particle = glimmer_render_particle
};
