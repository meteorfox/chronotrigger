/*
 * lighting_particles.c: dense-pool 16-bit 2D particle engine, deterministic RNG,
 * scene lifecycle/pre-warm, per-kind dispatch table, live FX-editor zone overrides,
 * and transient screen-space battle bursts.
 *
 * Archetype behaviors live in:
 *   - particles_field.c   (embers, fireflies, canopy, spores, sparks, dust)
 *   - particles_sanctum.c (blue braziers, black wind, mana siphon, altar static)
 *   - particles_gates.c   (auto Time Gate tracker & inward spiral motes)
 *   - particles_era.c     (all five Era Ambient passes & micro accents)
 *
 * Keeps no gameplay state (excluded from state/run-ahead in CMakeLists.txt).
 */
#include <math.h>
#include <string.h>

#include "field/field_map.h"
#include "lighting/lighting_particles.h"
#include "lighting/particles_internal.h"
#include "video/picture.h"
#include "video/view.h"
#define OBJECT_LEADER WORLD_OBJECT_LEADER
#include "world/world_map.h"
#undef OBJECT_LEADER

static SimParticle pool[SIM_PARTICLES_MAX];
static int pool_count;
static float emit_timer[LIGHT_EMITTERS_MAX];
static float light_emit_timer[LIGHT_PLACED_MAX];
static float last_cam_x, last_cam_y;
static bool cam_valid;
static u16 last_place = 0xFFFF;
static bool last_world;
static bool last_battle;
static double last_t = -1.0;
static u32 rng_state = 0x9E3779B9u;

static const ParticleKindOps *const kind_ops[PARTICLE_KIND_COUNT] = {
    [PARTICLE_EMBERS]       = &lp_ops_embers,
    [PARTICLE_FIREFLIES]    = &lp_ops_fireflies,
    [PARTICLE_SPORES]       = &lp_ops_spores,
    [PARTICLE_SPARKS]       = &lp_ops_sparks,
    [PARTICLE_DUST]         = &lp_ops_dust,
    [PARTICLE_CANOPY]       = &lp_ops_canopy,
    [PARTICLE_BRAZIER]      = &lp_ops_brazier,
    [PARTICLE_BLACK_WIND]   = &lp_ops_black_wind,
    [PARTICLE_MANA_SIPHON]  = &lp_ops_mana_siphon,
    [PARTICLE_ALTAR_STATIC] = &lp_ops_altar_static,
    [PARTICLE_TIME_GATE]    = &lp_ops_time_gate,
    [PARTICLE_ERA_FAIR]     = &lp_ops_era,
    [PARTICLE_ERA_WOODS]    = &lp_ops_era,
    [PARTICLE_ERA_FUTURE]   = &lp_ops_era,
    [PARTICLE_ERA_ZEAL]     = &lp_ops_era,
    [PARTICLE_ERA_VOLCANIC] = &lp_ops_era,
    [PARTICLE_GLIMMER]      = &lp_ops_glimmer,
    [PARTICLE_ERA_SNOW]     = &lp_ops_era
};

/* ---- Shared dense pool, RNG & helper functions ---- */

float lp_rand01(void)
{
    u32 x = rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_state = x ? x : 0xA5A5A5A5u;
    return (float)(rng_state & 0x00FFFFFFu) * (1.0f / 16777216.0f);
}

float lp_rand_range(float lo, float hi)
{
    return lo + (hi - lo) * lp_rand01();
}

SimParticle *lp_alloc(void)
{
    SimParticle *pt;
    if (pool_count < SIM_PARTICLES_MAX) {
        pt = &pool[pool_count++];
    } else {
        int oldest = 0;
        float best_frac = -1.0f;
        for (int i = 0; i < pool_count; i++) {
            float frac = pool[i].life > 0.001f ? (pool[i].age / pool[i].life) : 1.0f;
            if (frac > best_frac) {
                best_frac = frac;
                oldest = i;
            }
        }
        pt = &pool[oldest];
    }
    memset(pt, 0, sizeof *pt);
    return pt;
}

const SimParticle *lp_pool(int *out_count)
{
    if (out_count != NULL) {
        *out_count = pool_count;
    }
    return pool;
}

float *lp_emit_timer(int em_idx)
{
    if (em_idx < 0 || em_idx >= LIGHT_EMITTERS_MAX) {
        return &emit_timer[0];
    }
    return &emit_timer[em_idx];
}

int lp_count_emitter(int em_idx)
{
    int n = 0;
    for (int i = 0; i < pool_count; i++) {
        if (pool[i].emitter_idx == em_idx) {
            n++;
        }
    }
    return n;
}

int lp_count_kind_variant(int em_idx, uint8_t kind, uint8_t variant)
{
    int n = 0;
    for (int i = 0; i < pool_count; i++) {
        const SimParticle *pt = &pool[i];
        if (pt->emitter_idx == em_idx && pt->kind == kind && pt->variant == variant) {
            n++;
        }
    }
    return n;
}

uint8_t lp_emitter_layer_mask(const ParticleEmitter *em, uint8_t default_mask)
{
    if (em == NULL || em->z_layer == PARTICLE_Z_AUTO) {
        return default_mask;
    }
    if (em->z_layer == PARTICLE_Z_BEHIND) {
        return (uint8_t)(NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP);
    }
    if (em->z_layer == PARTICLE_Z_FLOOR) {
        return (uint8_t)(NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP);
    }
    return NSHVC_LIGHT_ALL;
}

void lp_find_exclusion_anchor(const LightingScene *S, const ParticleEmitter *em,
                              float *out_x, float *out_y, float *out_r)
{
    if (em != NULL && em->excl_r > 0.5f) {
        *out_x = em->excl_x;
        *out_y = em->excl_y;
        *out_r = em->excl_r;
        return;
    }
    if (S != NULL && S->light_count > 0) {
        *out_x = S->lights[0].wx;
        *out_y = S->lights[0].wy;
        *out_r = 68.0f;
        return;
    }
    *out_x = em != NULL ? em->wx : 128.0f;
    *out_y = em != NULL ? em->wy : 112.0f;
    *out_r = 68.0f;
}

bool lp_step_ballistic(const ParticleStepCtx *ctx, SimParticle *pt)
{
    float damp = expf(-pt->u.burst.drag * ctx->dt);
    pt->vx = pt->vx * damp + pt->u.burst.ax * ctx->dt;
    pt->vy = pt->vy * damp + pt->u.burst.ay * ctx->dt;
    float swirl_vx = pt->u.burst.swirl_amp * sinf(pt->age * pt->u.burst.swirl_omega + pt->phase);
    pt->x += (pt->vx + swirl_vx) * ctx->dt;
    pt->y += pt->vy * ctx->dt;
    return true;
}

bool lp_render_soft_spark(const ParticleRenderCtx *ctx, const SimParticle *pt,
                          float px, float py, nshvc_particle *out)
{
    (void)ctx;
    float frac = pt->life > 0.001f ? ls_clampf(pt->age / pt->life, 0.0f, 1.0f) : 1.0f;
    float env_in = (pt->kind == PARTICLE_KIND_BURST) ? ls_clampf(frac / 0.06f, 0.0f, 1.0f)
                                                     : ls_clampf(frac / 0.16f, 0.0f, 1.0f);
    float env_out = 1.0f - ls_clampf((frac - 0.55f) / 0.45f, 0.0f, 1.0f);
    float env = env_in * env_out * env_out;
    float a = ls_clampf(pt->alpha * env, 0.0f, 1.0f);
    if (a <= 0.005f) {
        return false;
    }
    float r = pt->r, g = pt->g, b = pt->b;
    if (pt->u.burst.cool_color) {
        float cool = ls_clampf(frac * 1.15f, 0.0f, 1.0f);
        float hot = (1.0f - cool) * (1.0f - cool);
        r = ls_clampf(r + hot * 0.20f, 0.0f, 1.0f);
        g = ls_clampf(g * (1.0f - cool * 0.62f) + hot * 0.28f, 0.0f, 1.0f);
        b = ls_clampf(b * (1.0f - cool * 0.85f) + hot * 0.16f, 0.0f, 1.0f);
    }
    float sz = pt->size * (1.0f - 0.42f * frac);
    float eff_vx = pt->vx + pt->u.burst.swirl_amp * sinf(pt->age * pt->u.burst.swirl_omega + pt->phase);
    *out = (nshvc_particle){
        .x = px,
        .y = py,
        .size = sz,
        .r = r, .g = g, .b = b,
        .alpha = a,
        .additivity = pt->additivity,
        .vx = eff_vx,
        .vy = pt->vy,
        .shape = pt->shape,
        .layer_mask = pt->layer_mask,
        .softness = pt->softness
    };
    return true;
}

/* ---- Reset & transient battle bursts ---- */

static void reset_all(bool seed_timers)
{
    pool_count = 0;
    memset(emit_timer, 0, sizeof emit_timer);
    memset(light_emit_timer, 0, sizeof light_emit_timer);
    cam_valid = false;
    lp_sanctum_reset(seed_timers);
    lp_gates_reset();
    lp_era_reset(seed_timers);
    lp_battle_reset();
}

void lighting_particles_reset(void)
{
    reset_all(false);
    last_place = 0xFFFF;
    last_t = -1.0;
}

void lighting_particles_burst(const ParticleBurst *burst)
{
    if (burst == NULL || burst->count <= 0) {
        return;
    }
    int n = burst->count;
    if (n > 96) n = 96;
    for (int i = 0; i < n; i++) {
        SimParticle *pt = lp_alloc();
        float ang = burst->full_circle
                  ? lp_rand_range(0.0f, 6.2831853f)
                  : (burst->angle_center + lp_rand_range(-burst->angle_spread, burst->angle_spread));
        float sp = lp_rand_range(burst->speed_min, burst->speed_max);
        float rad = lp_rand01() * burst->spread;
        float pos_ang = lp_rand_range(0.0f, 6.2831853f);

        pt->screen_space = true;
        pt->emitter_idx = -1;
        pt->kind = PARTICLE_KIND_BURST;
        pt->shape = burst->shape;
        pt->layer_mask = NSHVC_LIGHT_ALL;
        pt->x = burst->x + cosf(pos_ang) * rad;
        pt->y = burst->y + sinf(pos_ang) * rad;
        pt->vx = cosf(ang) * sp;
        pt->vy = sinf(ang) * sp;
        pt->phase = lp_rand_range(0.0f, 6.2831853f);
        pt->life = lp_rand_range(burst->life_min, burst->life_max);
        pt->size = lp_rand_range(burst->size_min, burst->size_max);
        pt->r = burst->r;
        pt->g = burst->g;
        pt->b = burst->b;
        pt->alpha = burst->alpha;
        pt->additivity = burst->additivity;
        pt->softness = (burst->shape == NSHVC_PARTICLE_SPARK) ? 0.45f : 0.72f;
        pt->u.burst.ay = burst->gravity;
        pt->u.burst.drag = burst->drag > 0.0f ? burst->drag : 1.8f;
        pt->u.burst.swirl_amp = (burst->shape == NSHVC_PARTICLE_SOFT) ? 6.0f : 0.0f;
        pt->u.burst.swirl_omega = lp_rand_range(3.0f, 6.5f);
        pt->u.burst.cool_color = (burst->r > 0.85f && burst->g > 0.30f && burst->b < 0.35f);
    }
}

/* ---- Simulation tick & live FX-editor zone enforcement ---- */

static bool apply_live_emitter_overrides(const ParticleStepCtx *ctx, SimParticle *pt)
{
    /* Light-attached beam particles (emitter_idx = -(16 + light_idx)): cull behind walls or when light turns off. */
    if (pt->emitter_idx <= -16) {
        int li = -(int)pt->emitter_idx - 16;
        if (ctx->scene == NULL || li < 0 || li >= ctx->scene->light_count) {
            return false;
        }
        const PlacedLight *pl = &ctx->scene->lights[li];
        int si = lighting_scene_find_source(ctx->scene, pl->source_name);
        if (si < 0 || !ctx->scene->sources[si].has_particles ||
            (uint8_t)ctx->scene->sources[si].particle_kind != pt->kind) {
            return false;
        }
        if (ls_eval_only_when_weight(ctx->scene, pl->only_when, ctx->smooth_w) <= 0.01f) {
            return false;
        }
        if (ls_point_blocked_by_wall(ctx->scene, ctx->smooth_w, pl->wx, pl->wy, pt->x, pt->y)) {
            return false;
        }
        const LightSourceTuning *src = &ctx->scene->sources[si];
        if (src->shape != NSHVC_LIGHT_POINT) {
            float rad = ls_clampf(src->radius * pl->radius_scale, 16.0f, 240.0f);
            float ang = (pl->has_angle ? pl->dir_angle : src->dir_angle) * 0.01745329252f;
            float ex = cosf(ang), ey = sinf(ang);
            float rx = pt->x - pl->wx, ry = pt->y - pl->wy;
            float fwd = rx * ex + ry * ey;
            float lat = fabsf(-rx * ey + ry * ex);
            float half_w = (src->shape == NSHVC_LIGHT_AREA) ? (src->width * pl->radius_scale * 0.5f) : 2.0f;
            float tan_cone = tanf(ls_clampf(src->cone_deg, 10.0f, 82.0f) * 0.01745329252f);
            float max_lat = half_w + fmaxf(fwd, 0.0f) * tan_cone * 0.65f + 4.0f;
            if (fwd < -3.0f || fwd > rad * 0.78f || lat > max_lat) {
                return false;
            }
        }
        /* Live editor feedback for beam-attached motes */
        pt->alpha = ls_clampf(src->particle_alpha, 0.05f, 1.0f);
        if (pt->kind == PARTICLE_DUST) {
            pt->u.mote.pulse_depth = ls_clampf(src->particle_pulse, 0.0f, 1.0f);
        }
        return true;
    }
    if (pt->emitter_idx < 0 || ctx->scene == NULL || pt->emitter_idx >= ctx->scene->emitter_count) {
        return true;
    }
    const ParticleEmitter *em = &ctx->scene->emitters[pt->emitter_idx];
    if ((uint8_t)em->kind != pt->kind) {
        return false;
    }
    if (em->z_layer != PARTICLE_Z_AUTO) {
        pt->layer_mask = lp_emitter_layer_mask(em, pt->layer_mask);
    }
    if (em->ceiling > 0.5f) {
        float ceil_line = pt->screen_space
                        ? (ls_scene_world_to_pic_y(ctx->world, em->wy) - em->ceiling)
                        : (em->wy - em->ceiling);
        if (pt->y <= ceil_line) {
            return false;
        }
    }
    if (em->excl_r > 0.5f) {
        float ex = pt->screen_space ? ls_scene_world_to_pic_x(ctx->world, em->excl_x) : em->excl_x;
        float ey = pt->screen_space ? ls_scene_world_to_pic_y(ctx->world, em->excl_y) : em->excl_y;
        float dx = pt->x - ex;
        float dy = pt->y - ey;
        if (dx * dx + dy * dy < em->excl_r * em->excl_r) {
            if (pt->kind == PARTICLE_FIREFLIES &&
                pt->u.firefly.state != FF_OFF && !pt->u.firefly.dying) {
                pt->u.firefly.dying = true;
                pt->u.firefly.state = FF_FALL_DIM;
                pt->u.firefly.timer = 4.0f;
            } else {
                return false;
            }
        }
    }
    return true;
}

/* Spawns beam-aligned atmospheric particles for placed lights whose source/preset defines
   attached particles (e.g. sunlit window dust motes, Zeal glimmers, brazier embers). */
static void step_light_attached_emitters(const ParticleStepCtx *ctx)
{
    const LightingScene *S = ctx->scene;
    if (ctx->battle || S == NULL || S->light_count <= 0) {
        return;
    }
    for (int li = 0; li < S->light_count && li < LIGHT_PLACED_MAX; li++) {
        const PlacedLight *pl = &S->lights[li];
        int si = lighting_scene_find_source(S, pl->source_name);
        if (si < 0) {
            continue;
        }
        const LightSourceTuning *src = &S->sources[si];
        if (!src->has_particles || src->particle_rate <= 0.05f) {
            light_emit_timer[li] = 0.0f;
            continue;
        }
        float fade = ls_eval_only_when_weight(S, pl->only_when, ctx->smooth_w);
        if (!ctx->world && pl->fade_scroll_y0 > pl->fade_scroll_y1) {
            float sf = (pl->fade_scroll_y0 - (float)MapLayerY(&field_map.layers[LAYER_1]))
                     / (pl->fade_scroll_y0 - pl->fade_scroll_y1);
            fade *= ls_clampf(sf, 0.0f, 1.0f);
        }
        if (fade <= 0.01f) {
            light_emit_timer[li] = 0.0f;
            continue;
        }

        light_emit_timer[li] += src->particle_rate * fade * ctx->dt;
        int spawns = 0;
        float rad = ls_clampf(src->radius * pl->radius_scale, 16.0f, 240.0f);
        float ang = (pl->has_angle ? pl->dir_angle : src->dir_angle) * 0.01745329252f;
        float ex = cosf(ang), ey = sinf(ang);
        float tx = -ey, ty = ex;
        float half_w = (src->shape == NSHVC_LIGHT_AREA) ? (src->width * pl->radius_scale * 0.5f) : 2.0f;
        float tan_cone = tanf(ls_clampf(src->cone_deg, 10.0f, 82.0f) * 0.01745329252f);

        while (light_emit_timer[li] >= 1.0f && spawns < 3) {
            light_emit_timer[li] -= 1.0f;
            spawns++;

            float sx = pl->wx, sy = pl->wy;
            bool ok = false;
            for (int attempt = 0; attempt < 4; attempt++) {
                if (src->shape == NSHVC_LIGHT_POINT) {
                    float a = lp_rand_range(0.0f, 6.2831853f);
                    float d = sqrtf(lp_rand01()) * rad * 0.58f;
                    sx = pl->wx + cosf(a) * d;
                    sy = pl->wy + sinf(a) * d;
                } else {
                    float fwd = lp_rand_range(0.06f, 0.60f) * rad;
                    float beam_hw = half_w * 0.85f + fwd * tan_cone * 0.42f;
                    /* Triangular distribution keeps motes concentrated inside the visible sunbeam. */
                    float lat = (lp_rand01() + lp_rand01() - 1.0f) * beam_hw;
                    sx = pl->wx + ex * fwd + tx * lat;
                    sy = pl->wy + ey * fwd + ty * lat;
                }
                if (!ls_point_blocked_by_wall(S, ctx->smooth_w, pl->wx, pl->wy, sx, sy)) {
                    ok = true;
                    break;
                }
            }
            if (!ok) {
                continue;
            }

            SimParticle *pt = lp_alloc();
            pt->screen_space = false;
            pt->emitter_idx = (int8_t)(-(16 + li));
            pt->kind = (uint8_t)src->particle_kind;
            pt->shape = NSHVC_PARTICLE_PIXEL;
            pt->layer_mask = NSHVC_LIGHT_ALL;
            pt->x = sx;
            pt->y = sy;
            pt->spawn_x = sx;
            pt->spawn_y = sy;
            pt->phase = lp_rand_range(0.0f, 6.2831853f);
            pt->size = 1.0f;
            pt->r = ls_clampf(src->r * 0.80f + 0.20f, 0.0f, 1.0f);
            pt->g = ls_clampf(src->g * 0.80f + 0.20f, 0.0f, 1.0f);
            pt->b = ls_clampf(src->b * 0.80f + 0.20f, 0.0f, 1.0f);
            pt->alpha = ls_clampf(src->particle_alpha * fade, 0.05f, 1.0f);

            if (src->particle_kind == PARTICLE_GLIMMER) {
                pt->life = lp_rand_range(0.9f, 1.5f);
                pt->vx = lp_rand_range(-0.5f, 0.5f);
                pt->vy = lp_rand_range(-0.4f, 0.4f);
            } else if (src->particle_kind == PARTICLE_EMBERS) {
                pt->life = lp_rand_range(0.85f, 1.45f);
                pt->vx = lp_rand_range(-3.0f, 3.0f);
                pt->vy = lp_rand_range(-16.0f, -10.0f);
                pt->u.ember.vy_end = -5.0f;
                pt->u.ember.max_rise = 28.0f;
                pt->u.ember.swirl_amp = lp_rand_range(2.5f, 5.5f);
                pt->u.ember.swirl_omega = lp_rand_range(2.8f, 4.6f);
            } else if (src->particle_kind == PARTICLE_SPORES) {
                pt->life = lp_rand_range(3.2f, 5.2f);
                pt->vx = lp_rand_range(-3.0f, 3.0f);
                pt->vy = lp_rand_range(-3.5f, 1.5f);
                pt->u.burst.drag = 0.65f;
                pt->u.burst.swirl_amp = lp_rand_range(3.5f, 6.5f);
                pt->u.burst.swirl_omega = lp_rand_range(1.2f, 2.2f);
            } else if (src->particle_kind == PARTICLE_SPARKS) {
                pt->shape = NSHVC_PARTICLE_SPARK;
                pt->life = lp_rand_range(0.85f, 1.45f);
                pt->size = lp_rand_range(1.0f, 1.6f);
                pt->vx = lp_rand_range(-10.0f, 10.0f);
                pt->vy = lp_rand_range(-24.0f, -10.0f);
                pt->additivity = 1.0f;
                pt->softness = 0.45f;
                pt->u.burst.ay = -4.0f;
                pt->u.burst.drag = 1.2f;
                pt->u.burst.swirl_amp = lp_rand_range(4.0f, 9.0f);
                pt->u.burst.swirl_omega = lp_rand_range(3.2f, 5.4f);
            } else {
                /* Default PARTICLE_DUST: sparse, softly turbulent circling motes that pop in/out. */
                pt->kind = PARTICLE_DUST;
                pt->life = lp_rand_range(3.8f, 6.2f);
                float swirl = ls_clampf(src->particle_swirl, 0.0f, 2.5f);
                float drift = (src->shape == NSHVC_LIGHT_POINT) ? 0.0f : 0.45f;
                pt->vx = ex * drift + lp_rand_range(-0.55f, 0.55f);
                pt->vy = ey * drift + lp_rand_range(-0.35f, 0.65f);
                pt->u.mote.glint_start = lp_rand_range(0.18f, 0.72f);
                pt->u.mote.swirl_amp = lp_rand_range(2.8f, 6.0f) * swirl;
                pt->u.mote.swirl_omega = lp_rand_range(0.65f, 1.45f) * (0.45f + 0.55f * swirl)
                                       * (lp_rand01() < 0.5f ? -1.0f : 1.0f);
                pt->u.mote.pulse_freq = lp_rand_range(1.20f, 2.40f);
                pt->u.mote.pulse_depth = ls_clampf(src->particle_pulse, 0.0f, 1.0f);
            }
        }
    }
}

static void step_pool(const ParticleStepCtx *ctx)
{
    const LightingScene *S = ctx->scene;

    /* 1. Spawn from TOML / FX-editor emitters and light-attached beam particles. */
    if (!ctx->battle && S != NULL && S->emitter_count > 0) {
        for (int i = 0; i < S->emitter_count && i < LIGHT_EMITTERS_MAX; i++) {
            const ParticleEmitter *em = &S->emitters[i];
            float fade = ls_eval_only_when_weight(S, em->only_when, ctx->smooth_w);
            if (!ctx->world && em->fade_scroll_y0 > em->fade_scroll_y1) {
                float sf = (em->fade_scroll_y0 - (float)MapLayerY(&field_map.layers[LAYER_1]))
                         / (em->fade_scroll_y0 - em->fade_scroll_y1);
                fade *= ls_clampf(sf, 0.0f, 1.0f);
            }
            if (fade <= 0.01f) {
                emit_timer[i] = 0.0f;
                continue;
            }
            if (em->kind >= 0 && em->kind < PARTICLE_KIND_COUNT && kind_ops[em->kind] != NULL) {
                kind_ops[em->kind]->step_emitter(ctx, i, em, fade);
            }
        }
    }
    step_light_attached_emitters(ctx);

    /* 2. Automatic outdoor Era Ambient, live Time Gate drivers, and battle ground residues. */
    lp_era_step_auto(ctx);
    lp_gates_step_auto(ctx);
    lp_battle_step(ctx);

    /* 3. Integrate dense active pool with O(1) swap-remove on despawn. */
    for (int i = 0; i < pool_count; ) {
        SimParticle *pt = &pool[i];
        pt->age += ctx->dt;
        bool alive = (pt->age < pt->life);
        if (alive) {
            if (pt->kind < PARTICLE_KIND_COUNT && kind_ops[pt->kind] != NULL) {
                alive = kind_ops[pt->kind]->step_particle(ctx, pt);
            } else if (pt->kind == PARTICLE_KIND_BATTLE) {
                alive = lp_ops_battle.step_particle(ctx, pt);
            } else {
                alive = lp_step_ballistic(ctx, pt);
            }
        }
        if (alive) {
            alive = apply_live_emitter_overrides(ctx, pt);
        }
        if (!alive) {
            pool[i] = pool[--pool_count];
            continue;
        }
        i++;
    }
}

void lighting_particles_update_and_submit(const LightingScene *S,
                                          const float smooth_w[LIGHT_STATES_MAX],
                                          const nshvc_rect *clip_rects,
                                          uint32_t clip_rect_count,
                                          uint8_t style,
                                          double t,
                                          bool world,
                                          bool battle,
                                          int shake_x,
                                          int shake_y)
{
    u16 cur_place = S != NULL ? S->place : 0xFFFF;
    bool mode_changed = (cur_place != last_place || world != last_world || battle != last_battle);
    float dt = (last_t >= 0.0 && t >= last_t) ? (float)(t - last_t) : (1.0f / 60.0f);
    if (dt > 0.10f) dt = 0.10f;
    last_t = t;

    float pic_w = (float)(SCREEN_WIDTH + view.margin * 2);
    float pic_h = (float)(SCREEN_LINES + picture_rows_above() * 2);

    if (mode_changed) {
        last_place = cur_place;
        last_world = world;
        last_battle = battle;
        rng_state = 0x9E3779B9u ^ ((u32)cur_place * 2654435761u) ^ (battle ? 0x517CC1B7u : 0u);
        if (rng_state == 0) rng_state = 0x12345678u;
        reset_all(true);

        /* Pre-warm atmospheric emitters and any already-open Time Gates on scene entry. */
        if (!battle && S != NULL) {
            ParticleStepCtx warm_ctx = {
                .scene = S, .smooth_w = smooth_w,
                .dt = 1.0f / 60.0f, .dt_frames = 1.0f,
                .pic_w = pic_w, .pic_h = pic_h,
                .place = cur_place, .world = world,
                .battle = false, .allow_pop = false
            };
            for (int w = 0; w < 300; w++) {
                step_pool(&warm_ctx);
            }
        }
    } else if (dt > 0.0001f) {
        float cam_dx = 0.0f, cam_dy = 0.0f;
        if (!battle) {
            float cur_cam_x = world
                ? ((float)world_map.layers[1].x + (float)picture.layer[LAYER_2].scroll_x_part / 256.0f)
                : (float)MapLayerX(&field_map.layers[LAYER_1]);
            float cur_cam_y = world
                ? ((float)world_map.layers[1].y + (float)picture.layer[LAYER_2].scroll_y_part / 256.0f)
                : (float)MapLayerY(&field_map.layers[LAYER_1]);
            if (cam_valid) {
                float dx = cur_cam_x - last_cam_x;
                float dy = cur_cam_y - last_cam_y;
                if (world) {
                    if (dx > 512.0f) dx -= 1024.0f;
                    else if (dx < -512.0f) dx += 1024.0f;
                    if (dy > 512.0f) dy -= 1024.0f;
                    else if (dy < -512.0f) dy += 1024.0f;
                }
                if (fabsf(dx) <= 16.0f) cam_dx = dx;
                if (fabsf(dy) <= 16.0f) cam_dy = dy;
            }
            last_cam_x = cur_cam_x;
            last_cam_y = cur_cam_y;
            cam_valid = true;
        }
        ParticleStepCtx step_ctx = {
            .scene = S, .smooth_w = smooth_w,
            .dt = dt, .dt_frames = dt * 60.0f,
            .pic_w = pic_w, .pic_h = pic_h,
            .cam_dx = cam_dx, .cam_dy = cam_dy,
            .place = cur_place, .world = world,
            .battle = battle, .allow_pop = true
        };
        step_pool(&step_ctx);
    }

    ParticleRenderCtx rctx = { .world = world };
    nshvc_particle out[NSHVC_PARTICLES_MAX];
    uint32_t out_count = 0;

    /* Emit battle floor residue decals first so sparks, auras, and dust layer cleanly on top. */
    if (battle) {
        lp_battle_emit_residues(out, &out_count, NSHVC_PARTICLES_MAX, shake_x, shake_y);
    }

    for (int i = 0; i < pool_count && out_count < NSHVC_PARTICLES_MAX; i++) {
        const SimParticle *pt = &pool[i];
        float px = (pt->screen_space ? pt->x : ls_scene_world_to_pic_x(world, pt->x)) - (float)shake_x;
        float py = (pt->screen_space ? pt->y : ls_scene_world_to_pic_y(world, pt->y)) - (float)shake_y;
        float pad = pt->size * 4.0f + 8.0f;
        if (px < -pad || px > pic_w + pad || py < -pad || py > pic_h + pad) {
            continue;
        }

        bool emitted = false;
        if (pt->kind < PARTICLE_KIND_COUNT && kind_ops[pt->kind] != NULL) {
            emitted = kind_ops[pt->kind]->render_particle(&rctx, pt, px, py, &out[out_count]);
        } else if (pt->kind == PARTICLE_KIND_BATTLE) {
            emitted = lp_ops_battle.render_particle(&rctx, pt, px, py, &out[out_count]);
        } else {
            emitted = lp_render_soft_spark(&rctx, pt, px, py, &out[out_count]);
        }
        if (emitted) {
            out_count++;
        }
    }

    if (out_count == 0) {
        nshvc_particles_set(NULL);
        return;
    }

    nshvc_particles P2 = {
        .items = out,
        .count = out_count,
        .style = style,
        .clip_rects = clip_rects,
        .clip_rect_count = clip_rect_count
    };
    nshvc_particles_set(&P2);
}
