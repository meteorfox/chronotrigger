/*
 * lighting_particles.c: deterministic, run-ahead-safe 2D atmospheric particle simulator
 * for Chrono Trigger scenes (embers, fireflies, cave spores, rising sparks, sunlit dust)
 * and transient screen-space bursts (battle magic sparks).
 *
 * Keeps no gameplay state (excluded from state/run-ahead in CMakeLists.txt).
 */
#include <math.h>
#include <string.h>

#include "field/field_map.h"
#include "lighting/lighting_particles.h"
#include "lighting/lighting_scene_internal.h"
#include "video/picture.h"
#include "video/view.h"

enum { SIM_PARTICLES_MAX = NSHVC_PARTICLES_MAX };

typedef struct SimParticle {
    bool  active;
    bool  screen_space;     /* false: map world-space; true: picture-dot screen-space */
    uint8_t kind;           /* PARTICLE_EMBERS..PARTICLE_DUST, or 0xFF for burst */
    uint8_t shape;          /* NSHVC_PARTICLE_SOFT or NSHVC_PARTICLE_SPARK */
    float x, y;
    float vx, vy;
    float ax, ay;           /* constant acceleration (gravity / buoyancy) */
    float drag;             /* velocity damping per second */
    float swirl_amp;        /* sinusoidal horizontal/vertical wander */
    float swirl_freq;
    float phase;
    float age, life;
    float size;
    float r, g, b;
    float alpha;
    float additivity;
    float softness;
    bool  pulse_glow;       /* bioluminescent firefly blink */
    bool  cool_color;       /* ember cooling from gold-orange toward deep crimson */
} SimParticle;

static SimParticle pool[SIM_PARTICLES_MAX];
static float emit_accum[LIGHT_EMITTERS_MAX];
static u16 last_place = 0xFFFF;
static bool last_world;
static bool last_battle;
static double last_t = -1.0;
static u32 rng_state = 0x9E3779B9u;

static float rand01(void)
{
    u32 x = rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_state = x ? x : 0xA5A5A5A5u;
    return (float)(rng_state & 0x00FFFFFFu) * (1.0f / 16777216.0f);
}

static float rand_range(float lo, float hi)
{
    return lo + (hi - lo) * rand01();
}

static SimParticle *alloc_slot(void)
{
    int oldest = 0;
    float best_frac = -1.0f;
    for (int i = 0; i < SIM_PARTICLES_MAX; i++) {
        if (!pool[i].active) {
            return &pool[i];
        }
        float frac = pool[i].life > 0.001f ? (pool[i].age / pool[i].life) : 1.0f;
        if (frac > best_frac) {
            best_frac = frac;
            oldest = i;
        }
    }
    return &pool[oldest];
}

void lighting_particles_reset(void)
{
    memset(pool, 0, sizeof pool);
    memset(emit_accum, 0, sizeof emit_accum);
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
        SimParticle *pt = alloc_slot();
        memset(pt, 0, sizeof *pt);
        float ang = burst->full_circle
                  ? rand_range(0.0f, 6.2831853f)
                  : (burst->angle_center + rand_range(-burst->angle_spread, burst->angle_spread));
        float sp = rand_range(burst->speed_min, burst->speed_max);
        float rad = rand01() * burst->spread;
        float pos_ang = rand_range(0.0f, 6.2831853f);

        pt->active = true;
        pt->screen_space = true;
        pt->kind = 0xFF;
        pt->shape = burst->shape;
        pt->x = burst->x + cosf(pos_ang) * rad;
        pt->y = burst->y + sinf(pos_ang) * rad;
        pt->vx = cosf(ang) * sp;
        pt->vy = sinf(ang) * sp;
        pt->ax = 0.0f;
        pt->ay = burst->gravity;
        pt->drag = burst->drag > 0.0f ? burst->drag : 1.8f;
        pt->swirl_amp = (burst->shape == NSHVC_PARTICLE_SOFT) ? 6.0f : 0.0f;
        pt->swirl_freq = rand_range(3.0f, 6.5f);
        pt->phase = rand_range(0.0f, 6.2831853f);
        pt->age = 0.0f;
        pt->life = rand_range(burst->life_min, burst->life_max);
        pt->size = rand_range(burst->size_min, burst->size_max);
        pt->r = burst->r;
        pt->g = burst->g;
        pt->b = burst->b;
        pt->alpha = burst->alpha;
        pt->additivity = burst->additivity;
        pt->softness = (burst->shape == NSHVC_PARTICLE_SPARK) ? 0.45f : 0.72f;
        pt->cool_color = (burst->r > 0.85f && burst->g > 0.30f && burst->b < 0.35f);
    }
}

static void spawn_from_emitter(const ParticleEmitter *em, float fade)
{
    SimParticle *pt = alloc_slot();
    memset(pt, 0, sizeof *pt);
    pt->active = true;
    pt->screen_space = false;
    pt->kind = (uint8_t)em->kind;
    pt->x = em->wx + rand_range(-em->spread_x, em->spread_x);
    pt->y = em->wy + rand_range(-em->spread_y, em->spread_y);
    pt->phase = rand_range(0.0f, 6.2831853f);
    pt->age = 0.0f;
    pt->life = em->life * rand_range(0.68f, 1.35f);
    pt->size = em->size * rand_range(0.72f, 1.32f);
    pt->r = em->r;
    pt->g = em->g;
    pt->b = em->b;
    pt->alpha = em->alpha * fade * rand_range(0.75f, 1.05f);

    float sp = em->speed;
    switch (em->kind) {
    case PARTICLE_FIREFLIES:
        pt->shape = NSHVC_PARTICLE_SOFT;
        pt->vx = rand_range(-7.5f, 7.5f) * sp;
        pt->vy = rand_range(-6.0f, 5.0f) * sp;
        pt->ay = -0.6f * sp;
        pt->drag = 0.35f;
        pt->swirl_amp = rand_range(6.0f, 13.0f) * sp;
        pt->swirl_freq = rand_range(1.2f, 2.4f);
        pt->additivity = 0.92f;
        pt->softness = 0.85f;
        pt->pulse_glow = true;
        break;
    case PARTICLE_SPORES:
        pt->shape = NSHVC_PARTICLE_SOFT;
        pt->vx = rand_range(-5.0f, 5.0f) * sp;
        pt->vy = rand_range(-7.5f, -2.0f) * sp;
        pt->ay = -0.4f * sp;
        pt->drag = 0.25f;
        pt->swirl_amp = rand_range(5.0f, 10.0f) * sp;
        pt->swirl_freq = rand_range(0.9f, 1.9f);
        pt->additivity = 0.55f;
        pt->softness = 0.82f;
        pt->pulse_glow = true;
        break;
    case PARTICLE_SPARKS:
        pt->shape = NSHVC_PARTICLE_SPARK;
        pt->vx = rand_range(-16.0f, 16.0f) * sp;
        pt->vy = rand_range(-34.0f, -14.0f) * sp;
        pt->ay = -5.0f * sp;
        pt->drag = 1.15f;
        pt->swirl_amp = rand_range(6.0f, 14.0f) * sp;
        pt->swirl_freq = rand_range(3.5f, 6.0f);
        pt->additivity = 1.0f;
        pt->softness = 0.45f;
        break;
    case PARTICLE_DUST:
        pt->shape = NSHVC_PARTICLE_SOFT;
        pt->vx = rand_range(-3.0f, 4.5f) * sp;
        pt->vy = rand_range(2.0f, 6.5f) * sp;
        pt->ay = 0.3f * sp;
        pt->drag = 0.20f;
        pt->swirl_amp = rand_range(2.5f, 5.5f) * sp;
        pt->swirl_freq = rand_range(0.8f, 1.5f);
        pt->additivity = 0.25f;
        pt->softness = 0.78f;
        break;
    default: /* PARTICLE_EMBERS */
        pt->shape = (rand01() < 0.35f) ? NSHVC_PARTICLE_SPARK : NSHVC_PARTICLE_SOFT;
        pt->vx = rand_range(-8.5f, 8.5f) * sp;
        pt->vy = rand_range(-28.0f, -13.0f) * sp;
        pt->ay = -4.5f * sp;
        pt->drag = 0.65f;
        pt->swirl_amp = rand_range(7.0f, 16.0f) * sp;
        pt->swirl_freq = rand_range(2.2f, 4.6f);
        pt->additivity = 0.96f;
        pt->softness = 0.62f;
        pt->cool_color = true;
        break;
    }
}

static void step_pool(const LightingScene *S, const float smooth_w[LIGHT_STATES_MAX],
                      float dt, bool world, bool battle)
{
    /* Spawn from scene TOML emitters (field/world only; battle arenas keep world emitters quiet
       unless explicitly authored, while letting transient battle spell sparks shine cleanly). */
    if (!battle && S != NULL && S->emitter_count > 0) {
        for (int i = 0; i < S->emitter_count && i < LIGHT_EMITTERS_MAX; i++) {
            const ParticleEmitter *em = &S->emitters[i];
            float fade = ls_eval_only_when_weight(S, em->only_when, smooth_w);
            if (!world && em->fade_scroll_y0 > em->fade_scroll_y1) {
                float sf = (em->fade_scroll_y0 - (float)MapLayerY(&field_map.layers[LAYER_1]))
                         / (em->fade_scroll_y0 - em->fade_scroll_y1);
                fade *= ls_clampf(sf, 0.0f, 1.0f);
            }
            if (fade <= 0.01f) {
                emit_accum[i] = 0.0f;
                continue;
            }
            emit_accum[i] += em->rate * fade * dt;
            int spawns = 0;
            while (emit_accum[i] >= 1.0f && spawns < 8) {
                emit_accum[i] -= 1.0f;
                spawn_from_emitter(em, fade);
                spawns++;
            }
            if (emit_accum[i] > 4.0f) {
                emit_accum[i] = 0.0f;
            }
        }
    }

    /* Integrate active particles. */
    for (int i = 0; i < SIM_PARTICLES_MAX; i++) {
        SimParticle *pt = &pool[i];
        if (!pt->active) {
            continue;
        }
        pt->age += dt;
        if (pt->age >= pt->life) {
            pt->active = false;
            continue;
        }
        float damp = expf(-pt->drag * dt);
        pt->vx = pt->vx * damp + pt->ax * dt;
        pt->vy = pt->vy * damp + pt->ay * dt;
        float swirl_vx = pt->swirl_amp * sinf(pt->age * pt->swirl_freq + pt->phase);
        float swirl_vy = (pt->kind == PARTICLE_FIREFLIES || pt->kind == PARTICLE_SPORES)
                       ? (pt->swirl_amp * 0.55f * cosf(pt->age * pt->swirl_freq * 0.78f + pt->phase))
                       : 0.0f;
        pt->x += (pt->vx + swirl_vx) * dt;
        pt->y += (pt->vy + swirl_vy) * dt;
    }
}

void lighting_particles_update_and_submit(const LightingScene *S,
                                          const float smooth_w[LIGHT_STATES_MAX],
                                          const nshvc_rect *clip_rects,
                                          uint32_t clip_rect_count,
                                          uint8_t style,
                                          double t,
                                          bool world,
                                          bool battle)
{
    u16 cur_place = S != NULL ? S->place : 0xFFFF;
    bool mode_changed = (cur_place != last_place || world != last_world || battle != last_battle);
    float dt = (last_t >= 0.0 && t >= last_t) ? (float)(t - last_t) : (1.0f / 60.0f);
    if (dt > 0.10f) dt = 0.10f;
    last_t = t;

    if (mode_changed) {
        memset(pool, 0, sizeof pool);
        memset(emit_accum, 0, sizeof emit_accum);
        last_place = cur_place;
        last_world = world;
        last_battle = battle;
        rng_state = 0x9E3779B9u ^ ((u32)cur_place * 2654435761u) ^ (battle ? 0x517CC1B7u : 0u);
        if (rng_state == 0) rng_state = 0x12345678u;

        /* Pre-warm atmospheric emitters on scene entry so embers/fireflies/dust are alive on frame 1. */
        if (!battle && S != NULL && S->emitter_count > 0) {
            const int warmup_steps = 150;
            for (int w = 0; w < warmup_steps; w++) {
                step_pool(S, smooth_w, 1.0f / 60.0f, world, false);
            }
        }
    } else if (dt > 0.0001f) {
        step_pool(S, smooth_w, dt, world, battle);
    }

    float pic_w = (float)(SCREEN_WIDTH + view.margin * 2);
    float pic_h = (float)(SCREEN_LINES + picture_rows_above() * 2);

    nshvc_particle out[NSHVC_PARTICLES_MAX];
    uint32_t out_count = 0;

    for (int i = 0; i < SIM_PARTICLES_MAX && out_count < NSHVC_PARTICLES_MAX; i++) {
        const SimParticle *pt = &pool[i];
        if (!pt->active) {
            continue;
        }
        float px = pt->screen_space ? pt->x : ls_scene_world_to_pic_x(world, pt->x);
        float py = pt->screen_space ? pt->y : ls_scene_world_to_pic_y(world, pt->y);
        float pad = pt->size * 4.0f + 8.0f;
        if (px < -pad || px > pic_w + pad || py < -pad || py > pic_h + pad) {
            continue;
        }

        float frac = pt->life > 0.001f ? ls_clampf(pt->age / pt->life, 0.0f, 1.0f) : 1.0f;
        float env_in = (pt->kind == 0xFF) ? ls_clampf(frac / 0.06f, 0.0f, 1.0f)
                                          : ls_clampf(frac / 0.16f, 0.0f, 1.0f);
        float env_out = 1.0f - ls_clampf((frac - 0.55f) / 0.45f, 0.0f, 1.0f);
        float env = env_in * env_out * env_out;

        if (pt->pulse_glow) {
            float blink = 0.52f + 0.48f * sinf(pt->age * 3.1f + pt->phase);
            env *= (0.30f + 0.70f * blink * blink);
        }

        float a = ls_clampf(pt->alpha * env, 0.0f, 1.0f);
        if (a <= 0.005f) {
            continue;
        }

        float r = pt->r, g = pt->g, b = pt->b;
        if (pt->cool_color) {
            /* Hot golden-yellow core cools to ember orange and deep red near end of life. */
            float cool = ls_clampf(frac * 1.15f, 0.0f, 1.0f);
            float hot = (1.0f - cool) * (1.0f - cool);
            r = ls_clampf(r + hot * 0.20f, 0.0f, 1.0f);
            g = ls_clampf(g * (1.0f - cool * 0.62f) + hot * 0.28f, 0.0f, 1.0f);
            b = ls_clampf(b * (1.0f - cool * 0.85f) + hot * 0.16f, 0.0f, 1.0f);
        }

        float sz = pt->size * (pt->kind == PARTICLE_EMBERS || pt->kind == 0xFF
                               ? (1.0f - 0.42f * frac) : (0.85f + 0.25f * sinf(frac * 3.14159f)));

        float eff_vx = pt->vx + pt->swirl_amp * sinf(pt->age * pt->swirl_freq + pt->phase);
        float eff_vy = pt->vy;

        out[out_count++] = (nshvc_particle){
            .x = px,
            .y = py,
            .size = sz,
            .r = r, .g = g, .b = b,
            .alpha = a,
            .additivity = pt->additivity,
            .vx = eff_vx,
            .vy = eff_vy,
            .shape = pt->shape,
            .softness = pt->softness
        };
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
