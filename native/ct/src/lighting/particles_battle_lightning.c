/*
 * particles_battle_lightning.c: surface-aware battle Lightning center-out
 * dendritic branching trees, conductive bridges on metal/ethereal floors,
 * burning-nitrogen plasma sparks & embers, and shocked enemy sprite static/shake.
 *
 * Keeps no gameplay state (excluded from state/run-ahead in CMakeLists.txt).
 */
#include <math.h>
#include <stddef.h>
#include <string.h>

#include "battle/fighters.h"
#include "lighting/particles_battle_internal.h"

/* Physical surface-adaptation profile for battle Lightning ground discharges. */
typedef struct LightningSurfaceProfile {
    float   reach_mul;       /* radial arc span multiplier */
    float   patch_life;      /* primary residual discharge duration (s) */
    float   scorch_alpha;    /* compact strike-point singe opacity (0 = none) */
    float   scorch_r, scorch_g, scorch_b;
    uint8_t ozone_mode;      /* 0=dark singe wisp, 1=dusty puff, 255=none */
    float   arc_strength;    /* 0..1 crackling bolt density / frequency */
    float   spark_rate;      /* continuous residual popping static sparks per second */
    float   spark_life_mul;  /* airborne spark duration multiplier */
    bool    conductive;      /* true: metal conducts cross-node ground bolts */
    bool    upward_snap;     /* true: insulated stone snaps arcs erratically upward */
    bool    dark_outline;    /* true: add cobalt backing so cyan-white pops on bright snow */
} LightningSurfaceProfile;

static const LightningSurfaceProfile k_lightning_surface[7] = {
    [BATTLE_SURFACE_GRASS] = {
        .reach_mul = 1.05f, .patch_life = 1.15f,
        .scorch_alpha = 0.58f, .scorch_r = 0.04f, .scorch_g = 0.03f, .scorch_b = 0.02f,
        .ozone_mode = 0u, .arc_strength = 0.92f,
        .spark_rate = 12.0f, .spark_life_mul = 0.95f,
        .conductive = false, .upward_snap = false, .dark_outline = false
    },
    [BATTLE_SURFACE_WOOD] = {
        .reach_mul = 0.96f, .patch_life = 1.08f,
        .scorch_alpha = 0.54f, .scorch_r = 0.05f, .scorch_g = 0.03f, .scorch_b = 0.02f,
        .ozone_mode = 0u, .arc_strength = 0.88f,
        .spark_rate = 11.0f, .spark_life_mul = 0.92f,
        .conductive = false, .upward_snap = false, .dark_outline = false
    },
    [BATTLE_SURFACE_DIRT] = {
        .reach_mul = 0.98f, .patch_life = 1.02f,
        .scorch_alpha = 0.48f, .scorch_r = 0.07f, .scorch_g = 0.05f, .scorch_b = 0.04f,
        .ozone_mode = 1u, .arc_strength = 0.88f,
        .spark_rate = 11.0f, .spark_life_mul = 0.92f,
        .conductive = false, .upward_snap = false, .dark_outline = false
    },
    [BATTLE_SURFACE_STONE] = {
        .reach_mul = 0.92f, .patch_life = 0.95f,
        .scorch_alpha = 0.40f, .scorch_r = 0.05f, .scorch_g = 0.05f, .scorch_b = 0.06f,
        .ozone_mode = 255u, .arc_strength = 0.96f,
        .spark_rate = 13.0f, .spark_life_mul = 0.95f,
        .conductive = false, .upward_snap = true, .dark_outline = false
    },
    [BATTLE_SURFACE_METAL] = {
        .reach_mul = 1.38f, .patch_life = 1.05f,
        .scorch_alpha = 0.00f, .scorch_r = 0.0f, .scorch_g = 0.0f, .scorch_b = 0.0f,
        .ozone_mode = 255u, .arc_strength = 1.00f,
        .spark_rate = 18.0f, .spark_life_mul = 1.08f,
        .conductive = true, .upward_snap = false, .dark_outline = false
    },
    [BATTLE_SURFACE_ICE_SNOW] = {
        .reach_mul = 1.12f, .patch_life = 0.95f,
        .scorch_alpha = 0.00f, .scorch_r = 0.0f, .scorch_g = 0.0f, .scorch_b = 0.0f,
        .ozone_mode = 255u, .arc_strength = 0.96f,
        .spark_rate = 13.0f, .spark_life_mul = 0.95f,
        .conductive = false, .upward_snap = false, .dark_outline = true
    },
    [BATTLE_SURFACE_ETHEREAL] = {
        .reach_mul = 1.24f, .patch_life = 1.05f,
        .scorch_alpha = 0.00f, .scorch_r = 0.0f, .scorch_g = 0.0f, .scorch_b = 0.0f,
        .ozone_mode = 255u, .arc_strength = 1.00f,
        .spark_rate = 16.0f, .spark_life_mul = 1.05f,
        .conductive = true, .upward_snap = false, .dark_outline = false
    }
};

typedef struct BattleSpriteStatic {
    bool    active;
    uint8_t surface;
    float   age;
    float   life;
    float   strength;
    u32     seed;
} BattleSpriteStatic;

static BattleSpriteStatic g_sprite_static[FIGHTERS];

static const LightningSurfaceProfile *lightning_surface_profile(uint8_t surface)
{
    return &k_lightning_surface[(surface < 7u) ? surface : BATTLE_SURFACE_STONE];
}

void bfx_lightning_reset(void)
{
    memset(g_sprite_static, 0, sizeof g_sprite_static);
}

bool bfx_lightning_has_active(void)
{
    for (int f = 0; f < FIGHTERS; f++) {
        if (g_sprite_static[f].active) {
            return true;
        }
    }
    return false;
}

float bfx_lightning_patch_life(uint8_t surface)
{
    return lightning_surface_profile(surface)->patch_life;
}

void lighting_particles_battle_sprite_static(uint8_t fighter, float strength, float life,
                                             uint8_t surface)
{
    if (fighter >= FIGHTERS) {
        return;
    }
    BattleSpriteStatic *ss = &g_sprite_static[fighter];
    float eff_life = (life > 0.25f) ? life : 1.45f;
    u32 seed = (u32)(fighter + 1u) * 0xA24BAED4u ^ ((u32)(lp_rand01() * 16777215.0f) + 0x7F4A7C15u);
    if (seed == 0) seed = 0x7F4A7C15u;
    *ss = (BattleSpriteStatic){
        .active = true,
        .surface = (surface < 7u) ? surface : BATTLE_SURFACE_STONE,
        .age = 0.0f,
        .life = eff_life,
        .strength = ls_clampf(strength, 0.0f, 1.0f),
        .seed = seed
    };
}

void bfx_lightning_sprite_shake(uint8_t fighter, int *out_dx, int *out_dy)
{
    if (fighter >= FIGHTERS) {
        return;
    }
    const BattleSpriteStatic *ss = &g_sprite_static[fighter];
    if (!ss->active || ss->age < 0.0f || ss->age >= ss->life) {
        return;
    }
    float u = ss->age / fmaxf(ss->life, 0.08f);
    int step = (int)floorf(ss->age * 36.0f);
    if (u > 0.78f && ((step & 2) != 0)) {
        return;
    }
    *out_dx += (step & 1) ? 1 : -1;
    if (u < 0.65f && ((step & 3) == 1)) {
        *out_dy += -1;
    }
}

static void spawn_lightning_spark_particle(float x, float y, float tier, float life_mul,
                                           bool upward_snap, bool ethereal, bool dark_outline,
                                           bool back_layer)
{
    SimParticle *pt = bfx_alloc_pixel(BATTLE_FX_LIGHTNING, BFX_SUB_LIGHTNING_SPARK,
                                      back_layer ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL);
    float t_w = ls_clampf(tier, 0.0f, 1.0f);
    float lm = ls_clampf(life_mul, 0.45f, 1.40f);
    float ang = lp_rand_range(0.0f, 6.2831853f);
    float spd = lp_rand_range(54.0f, 108.0f + 22.0f * t_w);
    if (dark_outline) {
        float r01 = lp_rand01();
        pt->variant = (r01 < 0.42f) ? 6u : ((r01 < 0.86f) ? 4u : 0u);
    } else {
        float r01 = lp_rand01();
        if (r01 < 0.36f) {
            pt->variant = 5u;
        } else if (r01 < 0.66f) {
            pt->variant = 3u;
        } else {
            pt->variant = (uint8_t)(lp_rand01() * 3.0f);
        }
    }
    pt->phase = lp_rand_range(0.0f, 6.2831853f);
    pt->x = x;
    pt->y = y;
    pt->spawn_x = x;
    pt->spawn_y = y;
    pt->alpha = 0.99f;
    pt->size = (lp_rand01() < 0.52f) ? 1.8f : 1.0f;

    if (ethereal) {
        pt->vx = cosf(ang) * spd * 0.78f;
        pt->vy = sinf(ang) * spd * 0.42f - lp_rand_range(26.0f, 54.0f);
        pt->life = lp_rand_range(0.32f, 0.58f) * lm;
        pt->u.battle.ax = 0.0f;
        pt->u.battle.ay = 18.0f;
        pt->u.battle.drag = 1.6f;
        pt->u.battle.swirl_amp = 0.0f;
        pt->u.battle.swirl_omega = 0.0f;
    } else if (upward_snap) {
        pt->vx = cosf(ang) * spd * 0.62f;
        pt->vy = -lp_rand_range(58.0f, 108.0f);
        pt->life = lp_rand_range(0.28f, 0.52f) * lm;
        pt->u.battle.ax = 0.0f;
        pt->u.battle.ay = 210.0f;
        pt->u.battle.drag = 1.05f;
        pt->u.battle.swirl_amp = 0.0f;
        pt->u.battle.swirl_omega = 0.0f;
    } else {
        pt->vx = cosf(ang) * spd;
        pt->vy = sinf(ang) * spd * 0.34f - lp_rand_range(34.0f, 76.0f);
        pt->life = lp_rand_range(0.24f, 0.48f) * lm;
        pt->u.battle.ax = 0.0f;
        pt->u.battle.ay = 195.0f;
        pt->u.battle.drag = 1.15f;
        pt->u.battle.swirl_amp = 0.0f;
        pt->u.battle.swirl_omega = 0.0f;
    }
}

static void spawn_lightning_ember_particle(float x, float y, float tier, uint8_t surface,
                                           bool back_layer)
{
    SimParticle *pt = bfx_alloc_pixel(BATTLE_FX_LIGHTNING, BFX_SUB_LIGHTNING_EMBER,
                                      back_layer ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL);
    float t_w = ls_clampf(tier, 0.0f, 1.0f);
    if (surface == BATTLE_SURFACE_ICE_SNOW) {
        pt->variant = (lp_rand01() < 0.48f) ? 5u : 3u;
    } else if (surface == BATTLE_SURFACE_ETHEREAL) {
        pt->variant = (lp_rand01() < 0.56f) ? 4u : 2u;
    } else {
        float r01 = lp_rand01();
        if (r01 < 0.44f) {
            pt->variant = 4u;
        } else if (r01 < 0.56f) {
            pt->variant = 2u;
        } else {
            pt->variant = (lp_rand01() < 0.5f) ? 0u : 1u;
        }
    }
    pt->phase = lp_rand_range(0.0f, 6.2831853f);
    pt->x = x;
    pt->y = y;
    pt->spawn_x = x;
    pt->spawn_y = y;
    pt->vx = lp_rand_range(-11.0f, 13.0f);
    pt->vy = -lp_rand_range(11.0f, 22.0f + 4.0f * t_w);
    pt->life = lp_rand_range(1.10f, 1.95f);
    pt->alpha = 0.96f;
    pt->size = (lp_rand01() < 0.36f) ? 1.8f : 1.0f;
    pt->u.battle.ax = lp_rand_range(-2.0f, 3.0f);
    pt->u.battle.ay = -lp_rand_range(3.5f, 6.5f);
    pt->u.battle.drag = lp_rand_range(1.35f, 1.95f);
    pt->u.battle.swirl_amp = lp_rand_range(6.5f, 12.5f);
    pt->u.battle.swirl_omega = lp_rand_range(1.8f, 3.4f);
}

void lighting_particles_battle_lightning_sparks(float x, float y, float rx, float ry,
                                                int count, float tier, uint8_t surface)
{
    if (count <= 0) {
        return;
    }
    if (count > 32) {
        count = 32;
    }
    const LightningSurfaceProfile *lp = lightning_surface_profile(surface);
    bool ethereal = (surface == BATTLE_SURFACE_ETHEREAL);

    for (int i = 0; i < count; i++) {
        float ang = lp_rand_range(0.0f, 6.2831853f);
        float rad = sqrtf(lp_rand01()) * 0.45f;
        float ox = cosf(ang) * (rx * rad);
        float oy = sinf(ang) * (ry * rad);
        float lift = lp_rand_range(1.0f, 9.0f);
        bool back_l = (oy < -1.5f) && (lp_rand01() < 0.20f);
        spawn_lightning_spark_particle(x + ox, y + oy - lift, tier, lp->spark_life_mul,
                                       lp->upward_snap, ethereal, lp->dark_outline, back_l);
    }

    int embers = (count >= 12) ? 7 : 5;
    for (int e = 0; e < embers; e++) {
        float ang = lp_rand_range(0.0f, 6.2831853f);
        float rad = sqrtf(lp_rand01()) * 0.95f * lp->reach_mul;
        float ox = cosf(ang) * (rx * rad);
        float oy = sinf(ang) * (ry * rad);
        float lift = lp_rand_range(2.0f, 15.0f);
        bool back_l = (oy < -1.5f) && (lp_rand01() < 0.22f);
        spawn_lightning_ember_particle(x + ox, y + oy - lift, tier, surface, back_l);
    }

    if (lp->ozone_mode != 255u) {
        int wisps = (count >= 10) ? 2 : 1;
        for (int w = 0; w < wisps; w++) {
            float ang = lp_rand_range(0.0f, 6.2831853f);
            float rad = sqrtf(lp_rand01()) * 0.40f;
            bfx_fire_spawn_smoke(x + cosf(ang) * (rx * rad),
                                 y + sinf(ang) * (ry * rad) - lp_rand_range(2.0f, 6.0f),
                                 lp->ozone_mode, 0.38f, false);
        }
    }
}

void bfx_lightning_step_residue(const ParticleStepCtx *ctx, BattleGroundResidue *res)
{
    const LightningSurfaceProfile *lp = lightning_surface_profile(res->surface);
    float eff_age = res->age - res->delay;
    float wave_end = lp->conductive ? 0.30f : 0.22f;
    if (eff_age >= 0.0f && eff_age < wave_end && lp->spark_rate > 0.1f) {
        float u_w = ls_clampf(eff_age / wave_end, 0.0f, 1.0f);
        float rate = (lp->spark_rate + 3.0f * res->tier) * (1.0f - u_w * 0.65f);
        res->ember_accum += rate * ctx->dt;
        int n_emit = (int)res->ember_accum;
        if (n_emit > 2) n_emit = 2;
        if (n_emit > 0) {
            res->ember_accum -= (float)n_emit;
            float full_rx = ls_clampf(res->rx * 1.40f, 15.0f, 28.0f) * lp->reach_mul;
            float full_ry = ls_clampf(res->ry * 1.32f, 6.8f, 12.6f) * lp->reach_mul;
            bool ethereal = (res->surface == BATTLE_SURFACE_ETHEREAL);
            float front = 0.35f + 0.85f * u_w;
            for (int e = 0; e < n_emit; e++) {
                float ang = lp_rand_range(0.0f, 6.2831853f);
                float rad = front * lp_rand_range(0.55f, 1.00f);
                float sx = res->x + cosf(ang) * (full_rx * rad);
                float sy = res->y + sinf(ang) * (full_ry * rad) - lp_rand_range(0.0f, 4.0f);
                bool back_l = (sinf(ang) < -0.30f) && (lp_rand01() < 0.22f);
                if (lp_rand01() < 0.32f) {
                    spawn_lightning_ember_particle(sx, sy, res->tier, res->surface, back_l);
                } else {
                    spawn_lightning_spark_particle(sx, sy, res->tier, lp->spark_life_mul,
                                                   lp->upward_snap, ethereal,
                                                   lp->dark_outline, back_l);
                }
            }
        }
    }
}

void bfx_lightning_step_overlays(const ParticleStepCtx *ctx)
{
    for (int f = 0; f < FIGHTERS; f++) {
        BattleSpriteStatic *ss = &g_sprite_static[f];
        if (ss->active) {
            ss->age += ctx->dt;
            if (ss->age >= ss->life) {
                ss->active = false;
            }
        }
    }
}

bool bfx_lightning_render_particle(const SimParticle *pt, float px, float py,
                                   float u, int tick, bool big, nshvc_particle *out)
{
    float r = 1.0f, g = 1.0f, b = 1.0f;
    float a = pt->alpha;
    float pw = 1.0f, ph = 1.0f;

    if (pt->u.battle.sub_type == BFX_SUB_LIGHTNING_SPARK) {
        if (u > 0.72f && ((tick + pt->variant) & 1) != 0) {
            return false;
        }
        bool snow_blue = (pt->variant == 4u);
        bool nitrogen  = (pt->variant == 5u);
        bool snow_n2   = (pt->variant == 6u);
        bool gold      = (pt->variant == 3u);
        bool white_core = (u < 0.28f) || (((tick + pt->variant * 2) % 3) == 0);
        float add = 0.84f;
        float avx = fabsf(pt->vx);
        float avy = fabsf(pt->vy);
        if (u < 0.72f && (avx > 18.0f || avy > 18.0f)) {
            if (avx >= avy * 1.15f) {
                pw = big ? 3.0f : 2.0f;
                ph = 1.0f;
            } else if (avy >= avx * 1.15f) {
                pw = 1.0f;
                ph = big ? 3.0f : 2.0f;
            } else {
                pw = 2.0f;
                ph = 1.0f;
            }
        }
        if (snow_n2) {
            if (white_core && u < 0.22f) {
                r = 0.76f; g = 0.48f; b = 1.00f;
                add = 0.20f;
            } else {
                r = 0.42f; g = 0.10f; b = 0.88f;
                add = 0.04f;
            }
            a *= 0.96f;
        } else if (snow_blue) {
            if (white_core && u < 0.24f) {
                r = 0.62f; g = 0.88f; b = 1.00f;
                add = 0.22f;
            } else {
                r = 0.05f; g = 0.28f; b = 0.94f;
                add = 0.04f;
            }
            a *= 0.96f;
        } else if (nitrogen) {
            if (u < 0.22f) {
                r = 1.00f; g = 0.86f; b = 1.00f;
                add = 0.95f;
            } else if (u < 0.64f) {
                r = white_core ? 0.94f : 0.76f;
                g = white_core ? 0.54f : 0.30f;
                b = 1.00f;
                add = 0.88f;
            } else {
                r = 0.52f; g = 0.18f; b = 0.96f;
                add = 0.74f;
            }
            a *= 0.98f;
        } else if (white_core) {
            r = 1.00f; g = 1.00f; b = gold ? 0.78f : 1.00f;
            a *= 1.00f;
            add = 0.95f;
        } else if (gold) {
            r = 1.00f; g = 0.88f; b = 0.32f;
            a *= 0.95f;
            add = 0.84f;
        } else {
            r = 0.42f; g = 0.82f; b = 1.00f;
            a *= 0.92f;
            add = 0.80f;
        }
        float fade = 1.0f - ls_clampf((u - 0.58f) / 0.42f, 0.0f, 1.0f);
        bfx_fill_pixel_particle(out, px, py, pw, ph, r, g, b, a * fade, add, pt->layer_mask, 0.0f);
        return true;
    }

    /* BFX_SUB_LIGHTNING_EMBER: warm gold-amber or burning-nitrogen violet plasma mote. */
    float fade_in = ls_clampf(u / 0.06f, 0.0f, 1.0f);
    bool glint = ((tick + pt->variant * 3) % 4) == 0;
    float fade = (u < 0.70f) ? 1.0f : (1.0f - (u - 0.70f) / 0.30f);
    if (u > 0.82f && ((tick + pt->variant) & 1) != 0) {
        return false;
    }
    float add = 0.82f;
    if (pt->variant == 5u) {
        r = glint ? 0.68f : 0.42f;
        g = glint ? 0.32f : 0.12f;
        b = 0.92f;
        add = glint ? 0.22f : 0.05f;
    } else if (pt->variant == 4u) {
        if (u < 0.42f) {
            r = glint ? 0.98f : 0.80f;
            g = glint ? 0.66f : 0.34f;
            b = 1.00f;
            add = 0.92f;
        } else {
            r = glint ? 0.74f : 0.54f;
            g = glint ? 0.36f : 0.20f;
            b = 0.98f;
            add = 0.80f;
        }
    } else if (pt->variant == 3u) {
        r = glint ? 0.42f : 0.08f;
        g = glint ? 0.78f : 0.38f;
        b = 0.98f;
        add = glint ? 0.25f : 0.06f;
    } else if (pt->variant == 2u) {
        r = glint ? 0.92f : 0.56f;
        g = glint ? 0.96f : 0.76f;
        b = 1.00f;
        add = 0.88f;
    } else {
        if (u < 0.32f) {
            r = 1.00f; g = glint ? 0.96f : 0.82f; b = glint ? 0.68f : 0.34f;
            add = 0.92f;
        } else {
            r = 1.00f; g = glint ? 0.68f : 0.44f; b = glint ? 0.22f : 0.08f;
            add = 0.76f;
        }
    }
    if (big && glint && u < 0.55f) {
        pw = 2.0f;
        ph = 1.0f;
    }
    bfx_fill_pixel_particle(out, px, py, pw, ph, r, g, b, a * fade_in * fade, add, pt->layer_mask, 0.0f);
    return true;
}

static void emit_lightning_bolt_span(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                                     float x0, float y0, float x1, float y1,
                                     int segs, float jitter, u32 seed, int tick,
                                     float t_start, float t_end, int level, int max_steps,
                                     bool gold_tint, bool violet_tint, bool dark_outline,
                                     float alpha, uint8_t layer_mask,
                                     float *out_vx, float *out_vy)
{
    if (*out_count >= max_count || alpha <= 0.05f || segs < 1) {
        return;
    }
    if (segs > 6) segs = 6;

    float dx = x1 - x0;
    float dy = y1 - y0;
    float len = hypotf(dx, dy);
    if (len < 2.2f) {
        return;
    }
    float nx = -dy / len;
    float ny =  dx / len;

    float vx[7], vy[7];
    vx[0] = x0; vy[0] = y0;
    vx[segs] = x1; vy[segs] = y1;
    for (int i = 1; i < segs; i++) {
        float t = (float)i / (float)segs;
        float env = sinf(t * 3.1415926f);
        float base_j = (bfx_hash01(seed, 710u + (u32)i) * 2.0f - 1.0f) * jitter * env;
        float trem = (bfx_hash01(seed ^ ((u32)(tick + 1) * 0x9E3779B9u), 720u + (u32)i) * 2.0f - 1.0f) * 0.65f;
        vx[i] = x0 + dx * t + nx * (base_j + trem);
        vy[i] = y0 + dy * t + ny * (base_j + trem);
    }

    if (out_vx != NULL && out_vy != NULL) {
        for (int i = 0; i <= segs; i++) {
            out_vx[i] = vx[i];
            out_vy[i] = vy[i];
        }
    }

    t_start = ls_clampf(t_start, 0.0f, 1.0f);
    t_end   = ls_clampf(t_end,   0.0f, 1.0f);
    if (t_end <= t_start + 0.02f) {
        return;
    }

    float tip_x = x1, tip_y = y1;
    bool drew_any = false;

    for (int i = 0; i < segs; i++) {
        float s0 = (float)i / (float)segs;
        float s1 = (float)(i + 1) / (float)segs;
        if (s1 <= t_start || s0 >= t_end) {
            continue;
        }
        float c0 = fmaxf(s0, t_start);
        float c1 = fminf(s1, t_end);
        float f0 = (c0 - s0) / (s1 - s0);
        float f1 = (c1 - s0) / (s1 - s0);

        float ax = vx[i] + (vx[i + 1] - vx[i]) * f0;
        float ay = vy[i] + (vy[i + 1] - vy[i]) * f0;
        float bx = vx[i] + (vx[i + 1] - vx[i]) * f1;
        float by = vy[i] + (vy[i + 1] - vy[i]) * f1;

        tip_x = bx;
        tip_y = by;
        drew_any = true;

        float ix0 = floorf(ax + 0.5f);
        float iy0 = floorf(ay + 0.5f);
        float ix1 = floorf(bx + 0.5f);
        float iy1 = floorf(by + 0.5f);
        float sdx = ix1 - ix0;
        float sdy = iy1 - iy0;
        float adx = fabsf(sdx);
        float ady = fabsf(sdy);

        float wave_pos = ls_clampf(((0.5f * (c0 + c1)) - t_start) / fmaxf(t_end - t_start, 0.05f), 0.0f, 1.0f);
        float seg_alpha = alpha * ((level == 2) ? (0.48f + 0.44f * wave_pos) : (0.52f + 0.48f * wave_pos));
        bool hot_core = (level == 0) || (level == 1 && wave_pos > 0.50f);

        float cr, cg, cb, add;
        if (dark_outline) {
            if (level == 0) {
                cr = 0.96f; cg = 0.99f; cb = 1.00f; add = 0.55f;
            } else if (level == 1) {
                cr = hot_core ? 0.84f : 0.16f;
                cg = hot_core ? 0.94f : 0.58f;
                cb = 1.00f;
                add = hot_core ? 0.40f : 0.14f;
            } else {
                cr = 0.14f; cg = 0.36f; cb = 0.98f; add = 0.08f;
            }
        } else if (level == 2) {
            cr = violet_tint ? 0.78f : (gold_tint ? 0.86f : 0.68f);
            cg = violet_tint ? 0.42f : (gold_tint ? 0.78f : 0.46f);
            cb = 1.00f;
            add = 0.84f;
        } else if (violet_tint) {
            cr = hot_core ? 1.00f : 0.76f;
            cg = hot_core ? 0.94f : 0.48f;
            cb = 1.00f;
            add = hot_core ? 0.95f : 0.86f;
        } else if (gold_tint) {
            cr = 1.00f;
            cg = hot_core ? 1.00f : 0.90f;
            cb = hot_core ? 0.86f : 0.44f;
            add = hot_core ? 0.95f : 0.82f;
        } else {
            cr = hot_core ? 1.00f : 0.62f;
            cg = hot_core ? 0.97f : 0.74f;
            cb = 1.00f;
            add = hot_core ? 0.96f : 0.85f;
        }

        if (adx >= ady) {
            int steps = (int)ady + 1;
            if (steps > max_steps) steps = max_steps;
            for (int s = 0; s < steps; s++) {
                float u0 = (float)s / (float)steps;
                float u1 = (float)(s + 1) / (float)steps;
                float xa = floorf(ix0 + sdx * u0 + 0.5f);
                float xb = floorf(ix0 + sdx * u1 + 0.5f);
                float py = floorf(iy0 + sdy * (0.5f * (u0 + u1)) + 0.5f);
                float px = fminf(xa, xb);
                float pw = fmaxf(1.0f, fabsf(xb - xa) + 1.0f);
                if (dark_outline && level < 2) {
                    bfx_emit_px(out, out_count, max_count,
                                px, py + 1.0f, pw, 1.0f,
                                0.04f, 0.16f, 0.80f, 0.86f * seg_alpha, 0.0f, layer_mask, false);
                } else if (level == 0 && i < 2 && !dark_outline) {
                    bfx_emit_px(out, out_count, max_count,
                                px, py + 1.0f, pw, 1.0f,
                                0.66f, 0.34f, 1.00f, 0.58f * seg_alpha, 0.78f, layer_mask, false);
                }
                bfx_emit_px(out, out_count, max_count,
                            px, py, pw, 1.0f,
                            cr, cg, cb, seg_alpha, add, layer_mask, false);
            }
        } else {
            int steps = (int)adx + 1;
            if (steps > max_steps) steps = max_steps;
            for (int s = 0; s < steps; s++) {
                float u0 = (float)s / (float)steps;
                float u1 = (float)(s + 1) / (float)steps;
                float ya = floorf(iy0 + sdy * u0 + 0.5f);
                float yb = floorf(iy0 + sdy * u1 + 0.5f);
                float px = floorf(ix0 + sdx * (0.5f * (u0 + u1)) + 0.5f);
                float py = fminf(ya, yb);
                float ph = fmaxf(1.0f, fabsf(yb - ya) + 1.0f);
                if (dark_outline && level < 2) {
                    bfx_emit_px(out, out_count, max_count,
                                px + 1.0f, py, 1.0f, ph,
                                0.04f, 0.16f, 0.80f, 0.86f * seg_alpha, 0.0f, layer_mask, false);
                } else if (level == 0 && i < 2 && !dark_outline) {
                    bfx_emit_px(out, out_count, max_count,
                                px + 1.0f, py, 1.0f, ph,
                                0.66f, 0.34f, 1.00f, 0.58f * seg_alpha, 0.78f, layer_mask, false);
                }
                bfx_emit_px(out, out_count, max_count,
                            px, py, 1.0f, ph,
                            cr, cg, cb, seg_alpha, add, layer_mask, false);
            }
        }
    }

    if (drew_any && t_end < 0.96f && level < 2) {
        bfx_emit_px(out, out_count, max_count,
                    floorf(tip_x + 0.5f), floorf(tip_y + 0.5f), 2.0f, 1.0f,
                    1.00f, 1.00f, 1.00f,
                    alpha, dark_outline ? 0.45f : 0.96f, layer_mask, false);
    }
}

void bfx_lightning_emit_residue(const BattleGroundResidue *residues, int res_idx,
                                int primary_count, nshvc_particle *out,
                                uint32_t *out_count, uint32_t max_count,
                                int shake_x, int shake_y)
{
    const BattleGroundResidue *res = &residues[res_idx];
    float eff_age = res->age - res->delay;
    if (eff_age < 0.0f || eff_age >= res->life) {
        return;
    }

    int tick = (int)floorf(eff_age * 20.0f);
    float u_life = ls_clampf(eff_age / fmaxf(res->life, 0.05f), 0.0f, 1.0f);

    const LightningSurfaceProfile *lp = lightning_surface_profile(res->surface);
    float cx = floorf(res->x - (float)shake_x + 0.5f);
    float cy = floorf(res->y - (float)shake_y + 0.5f);
    bool is_snow = (res->surface == BATTLE_SURFACE_ICE_SNOW);
    bool is_eth = (res->surface == BATTLE_SURFACE_ETHEREAL);
    bool is_metal = (res->surface == BATTLE_SURFACE_METAL);

    float full_rx = ls_clampf(res->rx * 1.95f, 24.0f, 44.0f) * lp->reach_mul;
    float full_ry = ls_clampf(res->ry * 1.85f, 11.5f, 21.0f) * lp->reach_mul;

    if (*out_count < max_count) {
        float ag_dur = fminf(res->life, 0.96f);
        if (eff_age < ag_dur) {
            float agu = ls_clampf(eff_age / ag_dur, 0.0f, 1.0f);
            float surge = 1.0f - ls_clampf(eff_age / 0.22f, 0.0f, 1.0f);
            float calm  = (1.0f - agu) * (1.0f - agu);
            float ga = is_snow ? (0.18f * calm + 0.14f * surge)
                               : (0.20f * calm + 0.34f * surge);
            float gsz = (12.0f + 6.0f * agu) * (is_metal ? 1.18f : 1.0f);
            out[(*out_count)++] = (nshvc_particle){
                .x = cx,
                .y = cy,
                .size = gsz,
                .r = is_snow ? 0.24f : (is_eth ? 0.68f : (0.58f + 0.42f * surge)),
                .g = is_snow ? 0.32f : (is_eth ? 0.54f : (0.64f + 0.36f * surge)),
                .b = 1.00f,
                .alpha = ls_clampf(ga, 0.0f, 0.72f),
                .additivity = is_snow ? 0.10f : (0.66f + 0.30f * surge),
                .vx = 0.0f, .vy = 0.0f,
                .shape = NSHVC_PARTICLE_SOFT,
                .layer_mask = BFX_FLOOR_MASK,
                .softness = 0.90f
            };
        }
    }

    if (lp->scorch_alpha > 0.02f) {
        float sc_fade = 1.0f - ls_clampf((u_life - 0.42f) / 0.58f, 0.0f, 1.0f);
        float sc_grow = ls_clampf(eff_age / 0.14f, 0.25f, 1.0f);
        if (sc_fade > 0.05f) {
            bool is_stone = (res->surface == BATTLE_SURFACE_STONE);
            float srx = fmaxf(3.0f, full_rx * (is_stone ? 0.18f : 0.24f));
            float sry = fmaxf(1.8f, full_ry * (is_stone ? 0.18f : 0.24f));
            for (int b = 0; b < 3; b++) {
                float v = (float)(b - 1) * 0.68f;
                float prof = sqrtf(fmaxf(0.20f, 1.0f - v * v));
                float rw = floorf(2.0f * srx * prof * (0.78f + 0.30f * bfx_hash01(res->seed, 730u + (u32)b)) + 0.5f);
                float offx = (bfx_hash01(res->seed, 735u + (u32)b) - 0.5f) * 2.0f;
                float ry0 = floorf(cy + v * sry + 0.5f);
                bfx_emit_floor_px(out, out_count, max_count,
                                  cx - floorf(rw * 0.5f) + floorf(offx), ry0, fmaxf(3.0f, rw), 1.0f,
                                  lp->scorch_r, lp->scorch_g, lp->scorch_b,
                                  lp->scorch_alpha * sc_fade * (b == 1 ? 0.90f : 0.56f), 0.0f, (b != 1));
            }
            if (!is_stone) {
                int roots = (res->surface == BATTLE_SURFACE_GRASS) ? 4 : 3;
                for (int r_i = 0; r_i < roots; r_i++) {
                    float base_a = ((float)r_i / (float)roots) * 6.2831853f
                                 + (bfx_hash01(res->seed, 740u + (u32)r_i) - 0.5f) * 0.58f;
                    float mid_r = 0.34f * sc_grow;
                    float tip_r = 0.56f * sc_grow;
                    float kink_a = base_a + (bfx_hash01(res->seed, 758u + (u32)r_i) - 0.5f) * 0.68f;

                    float x_a = floorf(cx + cosf(base_a) * (srx * 0.35f) + 0.5f);
                    float y_a = floorf(cy + sinf(base_a) * (sry * 0.35f) + 0.5f);
                    float x_b = floorf(cx + cosf(base_a) * (full_rx * mid_r) + 0.5f);
                    float y_b = floorf(cy + sinf(base_a) * (full_ry * mid_r) + 0.5f);
                    float x_c = floorf(cx + cosf(kink_a) * (full_rx * tip_r) + 0.5f);
                    float y_c = floorf(cy + sinf(kink_a) * (full_ry * tip_r) + 0.5f);

                    float segs_x[3] = { x_a, x_b, x_c };
                    float segs_y[3] = { y_a, y_b, y_c };
                    for (int sg = 0; sg < 2; sg++) {
                        float ax = segs_x[sg], ay = segs_y[sg];
                        float bx = segs_x[sg + 1], by = segs_y[sg + 1];
                        float sdx = bx - ax, sdy = by - ay;
                        float sa = lp->scorch_alpha * ((sg == 0) ? 0.70f : 0.44f) * sc_fade;
                        int steps = (int)fmaxf(1.0f, fminf(2.0f, fminf(fabsf(sdx), fabsf(sdy)) + 1.0f));
                        for (int st = 0; st < steps; st++) {
                            float t0 = (float)st / (float)steps;
                            float t1 = (float)(st + 1) / (float)steps;
                            if (fabsf(sdx) >= fabsf(sdy)) {
                                float xa = floorf(ax + sdx * t0 + 0.5f);
                                float xb = floorf(ax + sdx * t1 + 0.5f);
                                float py = floorf(ay + sdy * (0.5f * (t0 + t1)) + 0.5f);
                                bfx_emit_floor_px(out, out_count, max_count,
                                                  fminf(xa, xb), py, fmaxf(1.0f, fabsf(xb - xa) + 1.0f), 1.0f,
                                                  lp->scorch_r, lp->scorch_g, lp->scorch_b,
                                                  sa, 0.0f, false);
                            } else {
                                float ya = floorf(ay + sdy * t0 + 0.5f);
                                float yb = floorf(ay + sdy * t1 + 0.5f);
                                float px = floorf(ax + sdx * (0.5f * (t0 + t1)) + 0.5f);
                                bfx_emit_floor_px(out, out_count, max_count,
                                                  px, fminf(ya, yb), 1.0f, fmaxf(1.0f, fabsf(yb - ya) + 1.0f),
                                                  lp->scorch_r, lp->scorch_g, lp->scorch_b,
                                                  sa, 0.0f, false);
                            }
                        }
                    }
                }
            }
        }
    }

    float prop_dur = is_metal ? 0.16f : (is_eth ? 0.15f : 0.13f);
    float hold_dur = prop_dur + (is_metal ? 0.055f : 0.045f);
    float diss_dur = is_metal ? 0.19f : (is_eth ? 0.17f : 0.15f);
    float wave_total = hold_dur + diss_dur;
    if (eff_age >= wave_total + 0.14f) {
        return;
    }

    if (eff_age < hold_dur + 0.03f) {
        float cf = 1.0f - ls_clampf(eff_age / (hold_dur + 0.03f), 0.0f, 1.0f);
        if (lp->dark_outline) {
            bfx_emit_floor_px(out, out_count, max_count,
                              cx - 3.0f, cy + 1.0f, 7.0f, 1.0f,
                              0.04f, 0.16f, 0.80f, 0.88f * cf, 0.0f, false);
        }
        bfx_emit_floor_px(out, out_count, max_count,
                          cx - 2.0f, cy, 5.0f, 1.0f,
                          1.00f, 1.00f, 1.00f,
                          0.99f * cf, lp->dark_outline ? 0.50f : 0.98f, false);
        bfx_emit_floor_px(out, out_count, max_count,
                          cx - 1.0f, cy - 1.0f, 3.0f, 3.0f,
                          0.82f, 0.92f, 1.00f,
                          0.86f * cf, lp->dark_outline ? 0.35f : 0.92f, false);
    }

    int arms = (primary_count >= 3) ? 3 : 4;
    for (int b = 0; b < arms; b++) {
        u32 bseed = res->seed ^ ((u32)(b + 1) * 0x85EBCA6Bu);
        float b_delay = (float)b * 0.012f;
        float b_age = eff_age - b_delay;
        if (b_age < 0.0f) {
            continue;
        }

        float t_end   = ls_clampf(b_age / prop_dur, 0.0f, 1.0f);
        float t_start = ls_clampf((b_age - hold_dur) / diss_dur, 0.0f, 1.0f);
        float b_alpha = 1.0f - ls_clampf((b_age - hold_dur) / diss_dur, 0.0f, 1.0f);
        if (t_end <= t_start + 0.02f || b_alpha <= 0.04f) {
            continue;
        }

        float base_a = ((float)b / (float)arms) * 6.2831853f
                     + (bfx_hash01(res->seed, 740u + (u32)b) - 0.5f) * 0.65f;
        float span = 0.85f + bfx_hash01(bseed, 704u) * 0.38f;
        float ex = cx + cosf(base_a) * (full_rx * span);
        float ey = cy + sinf(base_a) * (full_ry * span);
        uint8_t lmask = BFX_FLOOR_MASK;

        if (lp->upward_snap) {
            float spread_ang = -1.5707963f + ((float)b - 0.5f * (float)(arms - 1)) * 0.72f
                             + (bfx_hash01(bseed, 705u) - 0.5f) * 0.34f;
            float slen = (18.0f + bfx_hash01(bseed, 706u) * 16.0f) * lp->reach_mul;
            ex = cx + cosf(spread_ang) * slen * 1.15f;
            ey = cy + sinf(spread_ang) * slen;
            lmask = NSHVC_LIGHT_ALL;
        }

        bool bgold = !is_snow && !is_eth && (bfx_hash01(bseed, 707u) < 0.20f);
        bool bvio  = is_eth && ((b & 1) != 0);
        float tvx[7], tvy[7];
        emit_lightning_bolt_span(out, out_count, max_count,
                                 cx, cy, ex, ey,
                                 4, 4.4f, bseed, tick,
                                 t_start, t_end, 0, 3,
                                 bgold, bvio, lp->dark_outline, 0.99f * b_alpha, lmask,
                                 tvx, tvy);

        float tdx = ex - cx;
        float tdy = ey - cy;
        float tlen = hypotf(tdx, tdy);
        float parent_ang = atan2f(tdy, tdx);
        float first_sign = (bfx_hash01(bseed, 711u) < 0.5f) ? -1.0f : 1.0f;

        for (int f_i = 0; f_i < 2; f_i++) {
            int v_idx = (f_i == 0) ? 1 : 2;
            float trig_frac = (float)v_idx / 4.0f;
            float f_delay = b_delay + prop_dur * trig_frac;
            float f_age = eff_age - f_delay;
            if (f_age <= 0.0f) {
                continue;
            }
            float f_prop = prop_dur * (f_i == 0 ? 0.78f : 0.65f);
            float f_hold = f_prop + 0.045f;
            float f_diss = diss_dur * 0.86f;
            float fte = ls_clampf(f_age / f_prop, 0.0f, 1.0f);
            float fts = ls_clampf((f_age - f_hold) / f_diss, 0.0f, 1.0f);
            float fal = 1.0f - ls_clampf((f_age - f_hold) / f_diss, 0.0f, 1.0f);
            if (fte <= fts + 0.02f || fal <= 0.05f) {
                continue;
            }

            u32 fseed = bseed ^ ((f_i == 0) ? 0x517CC1B7u : 0x9E3779B1u);
            float sgn = (f_i == 0) ? first_sign : -first_sign;
            float fang = parent_ang + sgn * (0.50f + bfx_hash01(fseed, 712u) * 0.40f);
            float flen = tlen * ((f_i == 0) ? 0.56f : 0.44f) * (0.85f + bfx_hash01(fseed, 713u) * 0.30f);
            float fx0 = tvx[v_idx];
            float fy0 = tvy[v_idx];
            float fx1 = fx0 + cosf(fang) * flen;
            float fy1 = fy0 + sinf(fang) * flen * ((lmask == NSHVC_LIGHT_ALL) ? 1.0f : 0.64f);

            float fvx[7], fvy[7];
            emit_lightning_bolt_span(out, out_count, max_count,
                                     fx0, fy0, fx1, fy1,
                                     2, 2.4f, fseed, tick,
                                     fts, fte, 1, 2,
                                     bgold, bvio, lp->dark_outline, 0.94f * fal, lmask,
                                     fvx, fvy);

            float tw_delay = f_delay + f_prop * 0.48f;
            float tw_age = eff_age - tw_delay;
            if (tw_age > 0.0f && (f_i == 0 || primary_count <= 2 || is_metal)) {
                float tw_prop = f_prop * 0.68f;
                float tw_hold = tw_prop + 0.04f;
                float tw_diss = f_diss * 0.80f;
                float twte = ls_clampf(tw_age / tw_prop, 0.0f, 1.0f);
                float twts = ls_clampf((tw_age - tw_hold) / tw_diss, 0.0f, 1.0f);
                float twal = 1.0f - ls_clampf((tw_age - tw_hold) / tw_diss, 0.0f, 1.0f);
                if (twte > twts + 0.02f && twal > 0.05f) {
                    u32 twseed = fseed ^ 0x27D4EB2Du;
                    float tw_sgn = (bfx_hash01(twseed, 718u) < 0.5f) ? -1.0f : 1.0f;
                    float twang = fang + tw_sgn * (0.48f + bfx_hash01(twseed, 719u) * 0.42f);
                    float twlen = flen * (0.50f + bfx_hash01(twseed, 720u) * 0.24f);
                    float tx0 = fvx[1];
                    float ty0 = fvy[1];
                    float tx1 = tx0 + cosf(twang) * twlen;
                    float ty1 = ty0 + sinf(twang) * twlen * ((lmask == NSHVC_LIGHT_ALL) ? 1.0f : 0.64f);
                    emit_lightning_bolt_span(out, out_count, max_count,
                                             tx0, ty0, tx1, ty1,
                                             2, 1.7f, twseed, tick,
                                             twts, twte, 2, 2,
                                             bgold, bvio, lp->dark_outline, 0.84f * twal, lmask,
                                             NULL, NULL);
                }
            }
        }
    }

    if (lp->conductive) {
        int bridges = 0;
        for (int j = res_idx + 1; j < BATTLE_RESIDUES_MAX && bridges < 2; j++) {
            if (!residues[j].active || residues[j].kind != BATTLE_RESIDUE_LIGHTNING) {
                continue;
            }
            float ox = floorf(residues[j].x - (float)shake_x + 0.5f);
            float oy = floorf(residues[j].y - (float)shake_y + 0.5f);
            float dist = hypotf(ox - cx, (oy - cy) / 0.48f);
            if (dist < 14.0f || dist > 110.0f) {
                continue;
            }

            float c_prop = ls_clampf(dist * 0.0018f, 0.06f, 0.14f);
            float c_hold = c_prop + 0.06f;
            float c_diss = 0.18f;
            if (eff_age >= c_hold + c_diss) {
                bridges++;
                continue;
            }
            float ct_end   = ls_clampf(eff_age / c_prop, 0.0f, 1.0f);
            float ct_start = ls_clampf((eff_age - c_hold) / c_diss, 0.0f, 1.0f);
            float c_alpha  = 1.0f - ls_clampf((eff_age - c_hold) / c_diss, 0.0f, 1.0f);
            if (ct_end > ct_start + 0.02f && c_alpha > 0.04f) {
                u32 jseed = res->seed ^ ((u32)(j + 7) * 0xC2B2AE35u);
                float cvx[7], cvy[7];
                emit_lightning_bolt_span(out, out_count, max_count,
                                         cx, cy, ox, oy,
                                         4, 5.2f, jseed, tick,
                                         ct_start, ct_end, 0, 3,
                                         false, is_eth, false, 0.99f * c_alpha, BFX_FLOOR_MASK,
                                         cvx, cvy);

                float cf_age = eff_age - c_prop * 0.45f;
                if (cf_age > 0.0f) {
                    float cf_prop = 0.09f;
                    float cf_hold = cf_prop + 0.045f;
                    float cf_diss = 0.15f;
                    float fte = ls_clampf(cf_age / cf_prop, 0.0f, 1.0f);
                    float fts = ls_clampf((cf_age - cf_hold) / cf_diss, 0.0f, 1.0f);
                    float fa  = 1.0f - ls_clampf((cf_age - cf_hold) / cf_diss, 0.0f, 1.0f);
                    if (fte > fts + 0.02f && fa > 0.05f) {
                        u32 cfseed = jseed ^ 0x27D4EB2Du;
                        float sgn = (bfx_hash01(cfseed, 714u) < 0.5f) ? -1.0f : 1.0f;
                        float cang = atan2f(oy - cy, ox - cx) + sgn * 0.68f;
                        float clen = ls_clampf(dist * 0.36f, 12.0f, 26.0f);
                        emit_lightning_bolt_span(out, out_count, max_count,
                                                 cvx[2], cvy[2],
                                                 cvx[2] + cosf(cang) * clen,
                                                 cvy[2] + sinf(cang) * clen * 0.54f,
                                                 2, 2.5f, cfseed, tick,
                                                 fts, fte, 1, 2,
                                                 false, is_eth, false, 0.90f * fa, BFX_FLOOR_MASK,
                                                 NULL, NULL);
                    }
                }
            }
            bridges++;
        }
    }
}

void bfx_lightning_emit_sprites(nshvc_particle *out, uint32_t *out_count, uint32_t max_count)
{
    for (int f = 0; f < FIGHTERS; f++) {
        const BattleSpriteStatic *ss = &g_sprite_static[f];
        if (!ss->active) {
            continue;
        }
        float x0 = 0.0f, y0 = 0.0f, w = 0.0f, h = 0.0f;
        if (!bfx_fighter_pic_bounds((uint8_t)f, &x0, &y0, &w, &h) || w < 4.0f || h < 4.0f) {
            continue;
        }
        float u = ls_clampf(ss->age / fmaxf(ss->life, 0.10f), 0.0f, 1.0f);
        if (u >= 0.99f) {
            continue;
        }
        int tick = (int)floorf(ss->age * 24.0f);
        bool dark_outline = (ss->surface == BATTLE_SURFACE_ICE_SNOW);
        bool violet = (ss->surface == BATTLE_SURFACE_ETHEREAL);

        for (int a = 0; a < 2; a++) {
            float a_start = (a == 0) ? 0.00f : 0.06f;
            float a_prop  = 0.10f;
            float a_hold  = a_prop + 0.08f;
            float a_diss  = 0.18f;
            float la = ss->age - a_start;
            if (la <= 0.0f || la >= a_hold + a_diss) {
                continue;
            }
            float te = ls_clampf(la / a_prop, 0.0f, 1.0f);
            float ts = ls_clampf((la - a_hold) / a_diss, 0.0f, 1.0f);
            float al = ss->strength * (1.0f - ls_clampf((la - a_hold) / a_diss, 0.0f, 1.0f));
            if (te <= ts + 0.02f || al <= 0.05f) {
                continue;
            }

            u32 aseed = ss->seed ^ ((u32)(a + 1) * 0x85EBCA6Bu);
            float sx0 = x0 + (0.10f + bfx_hash01(aseed, 761u) * 0.80f) * w;
            float sy0 = y0 + (0.04f + bfx_hash01(aseed, 762u) * 0.30f) * h;
            float sx1 = x0 + (0.06f + bfx_hash01(aseed, 763u) * 0.88f) * w;
            float sy1 = y0 + (0.62f + bfx_hash01(aseed, 764u) * 0.34f) * h;
            emit_lightning_bolt_span(out, out_count, max_count,
                                     sx0, sy0, sx1, sy1,
                                     3, 2.8f, aseed, tick,
                                     ts, te, 1, 2,
                                     false, violet, dark_outline,
                                     0.98f * al, NSHVC_LIGHT_ALL, NULL, NULL);
        }
    }
}
