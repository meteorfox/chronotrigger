/*
 * particles_battle_fire.c: surface-aware battle Fire ground reactions
 * (uneven-rate consuming burn on grass/wood, ash deposits on dirt/stone,
 * superheated steel glow on metal, blotchy meltwater pools + steam on snow/ice,
 * and radiant heat ripples on ethereal floors) plus rising smoke & floating embers.
 *
 * Keeps no gameplay state (excluded from state/run-ahead in CMakeLists.txt).
 */
#include <math.h>
#include <stddef.h>

#include "lighting/particles_battle_internal.h"

/* Surface-adapted physical Fire reaction profile across all 7 battleground materials. */
typedef struct FireSurfaceProfile {
    float   reach_mul;       /* footprint reach relative to grass baseline */
    float   burn_dur;        /* primary outward spread / deposit settle seconds */
    bool    propagates;      /* true: organic uneven-rate burning front eats outward */
    float   soot_r, soot_g, soot_b;
    float   soot_alpha;      /* 0.0 = no soot (ethereal) */
    float   rim_strength;    /* 0..1 active burning rim visibility */
    float   core_heat_dur;   /* seconds for core thermal glow to cool */
    float   core_heat_alpha; /* peak core glow alpha (high on superheated metal) */
    float   coal_life;       /* lingering ground coal seconds (longest on wood) */
    int     coal_count;      /* primary embedded coal embers */
    uint8_t smoke_mode;      /* 0=dark, 1=dust_ash, 2=white_steam, 3=thin_oil, 255=none */
    float   smoke_rate;      /* primary smoke/steam puffs per second */
    float   smoke_alpha;     /* base puff opacity */
    float   ember_rate;      /* primary continuous floating embers per second */
    float   ember_life_mul;  /* floating air ember duration multiplier */
    float   spark_ratio;     /* fraction of fast bright sparks on impact */
    float   patch_life;      /* primary ground residue duration */
} FireSurfaceProfile;

static const FireSurfaceProfile k_fire_surface[7] = {
    /* BATTLE_SURFACE_GRASS: wide uneven consuming burn, pitch-black char, dark smoke, rich embers */
    [BATTLE_SURFACE_GRASS] = {
        .reach_mul = 1.00f, .burn_dur = 0.96f, .propagates = true,
        .soot_r = 0.025f, .soot_g = 0.012f, .soot_b = 0.008f, .soot_alpha = 0.82f,
        .rim_strength = 1.00f, .core_heat_dur = 0.72f, .core_heat_alpha = 0.34f,
        .coal_life = 2.30f, .coal_count = 4,
        .smoke_mode = 0u, .smoke_rate = 5.8f, .smoke_alpha = 0.58f,
        .ember_rate = 15.5f, .ember_life_mul = 1.00f, .spark_ratio = 0.25f,
        .patch_life = 2.90f
    },
    /* BATTLE_SURFACE_WOOD: tighter slower timber char, stubborn long-smoldering red-orange coals */
    [BATTLE_SURFACE_WOOD] = {
        .reach_mul = 0.68f, .burn_dur = 1.18f, .propagates = true,
        .soot_r = 0.035f, .soot_g = 0.018f, .soot_b = 0.010f, .soot_alpha = 0.76f,
        .rim_strength = 0.72f, .core_heat_dur = 0.90f, .core_heat_alpha = 0.44f,
        .coal_life = 2.75f, .coal_count = 5,
        .smoke_mode = 0u, .smoke_rate = 5.0f, .smoke_alpha = 0.54f,
        .ember_rate = 13.0f, .ember_life_mul = 0.98f, .spark_ratio = 0.24f,
        .patch_life = 3.05f
    },
    /* BATTLE_SURFACE_DIRT: compact non-propagating dusty ash deposit + dusty ash smoke */
    [BATTLE_SURFACE_DIRT] = {
        .reach_mul = 0.64f, .burn_dur = 0.22f, .propagates = false,
        .soot_r = 0.062f, .soot_g = 0.048f, .soot_b = 0.036f, .soot_alpha = 0.64f,
        .rim_strength = 0.24f, .core_heat_dur = 0.44f, .core_heat_alpha = 0.36f,
        .coal_life = 1.15f, .coal_count = 2,
        .smoke_mode = 1u, .smoke_rate = 5.4f, .smoke_alpha = 0.58f,
        .ember_rate = 9.0f, .ember_life_mul = 0.84f, .spark_ratio = 0.28f,
        .patch_life = 2.35f
    },
    /* BATTLE_SURFACE_STONE: tight contained gray-black ash/soot smudge, zero burn spread */
    [BATTLE_SURFACE_STONE] = {
        .reach_mul = 0.58f, .burn_dur = 0.16f, .propagates = false,
        .soot_r = 0.044f, .soot_g = 0.044f, .soot_b = 0.052f, .soot_alpha = 0.64f,
        .rim_strength = 0.00f, .core_heat_dur = 0.42f, .core_heat_alpha = 0.34f,
        .coal_life = 0.90f, .coal_count = 2,
        .smoke_mode = 0u, .smoke_rate = 4.6f, .smoke_alpha = 0.54f,
        .ember_rate = 10.5f, .ember_life_mul = 0.90f, .spark_ratio = 0.32f,
        .patch_life = 2.30f
    },
    /* BATTLE_SURFACE_METAL: superheated glowing orange-red steel core cooling into heat-blued tarnish + sparks */
    [BATTLE_SURFACE_METAL] = {
        .reach_mul = 0.58f, .burn_dur = 0.14f, .propagates = false,
        .soot_r = 0.036f, .soot_g = 0.042f, .soot_b = 0.075f, .soot_alpha = 0.56f,
        .rim_strength = 0.00f, .core_heat_dur = 1.65f, .core_heat_alpha = 0.94f,
        .coal_life = 0.85f, .coal_count = 2,
        .smoke_mode = 3u, .smoke_rate = 3.4f, .smoke_alpha = 0.46f,
        .ember_rate = 8.5f, .ember_life_mul = 0.84f, .spark_ratio = 0.66f,
        .patch_life = 2.35f
    },
    /* BATTLE_SURFACE_ICE_SNOW: NO soot/charring! Organic recessed melted thaw pool + soft billowing STEAM */
    [BATTLE_SURFACE_ICE_SNOW] = {
        .reach_mul = 0.70f, .burn_dur = 0.26f, .propagates = false,
        .soot_r = 0.160f, .soot_g = 0.300f, .soot_b = 0.480f, .soot_alpha = 0.46f,
        .rim_strength = 0.00f, .core_heat_dur = 0.00f, .core_heat_alpha = 0.00f,
        .coal_life = 0.00f, .coal_count = 0,
        .smoke_mode = 2u, .smoke_rate = 15.0f, .smoke_alpha = 0.90f,
        .ember_rate = 1.2f, .ember_life_mul = 0.26f, .spark_ratio = 0.65f,
        .patch_life = 2.45f
    },
    /* BATTLE_SURFACE_ETHEREAL: NO soot or dark smoke! Luminous amber heat-ripple + abundant buoyant floating embers */
    [BATTLE_SURFACE_ETHEREAL] = {
        .reach_mul = 0.78f, .burn_dur = 0.58f, .propagates = false,
        .soot_r = 0.00f, .soot_g = 0.00f, .soot_b = 0.00f, .soot_alpha = 0.00f,
        .rim_strength = 0.00f, .core_heat_dur = 1.55f, .core_heat_alpha = 0.84f,
        .coal_life = 0.00f, .coal_count = 0,
        .smoke_mode = 255u, .smoke_rate = 0.0f, .smoke_alpha = 0.0f,
        .ember_rate = 21.0f, .ember_life_mul = 1.28f, .spark_ratio = 0.18f,
        .patch_life = 1.85f
    }
};

static const FireSurfaceProfile *fire_surface_profile(uint8_t surface)
{
    return &k_fire_surface[(surface < 7u) ? surface : BATTLE_SURFACE_STONE];
}

float bfx_fire_patch_life(uint8_t surface)
{
    return fire_surface_profile(surface)->patch_life;
}

static float fire_burn_radius_mod(u32 seed, float ang)
{
    float p1 = bfx_hash01(seed, 301u) * 6.2831853f;
    float p2 = bfx_hash01(seed, 302u) * 6.2831853f;
    float m = 1.0f + 0.19f * sinf(2.0f * ang + p1) + 0.13f * cosf(3.0f * ang + p2);
    return ls_clampf(m, 0.72f, 1.30f);
}

/* Computes non-uniform directional burn progress along angle ang: different sides of a
   burn patch ignite at staggered times and propagate outward at distinct burn rates so
   one tongue surges ahead and cools while another side keeps creeping outward. */
static void fire_local_burn(u32 seed, float ang, float jitter_mul, float eff_age,
                            float base_dur, float *out_front, float *out_finish_t)
{
    float ph1 = bfx_hash01(seed, 311u) * 6.2831853f;
    float ph2 = bfx_hash01(seed, 312u) * 6.2831853f;
    float ph3 = bfx_hash01(seed, 313u) * 6.2831853f;
    float dur_mul = 1.0f
                  + 0.44f * sinf(ang + ph1)
                  + 0.26f * cosf(2.0f * ang + ph2)
                  + 0.15f * sinf(3.0f * ang + ph3);
    dur_mul = ls_clampf(dur_mul * jitter_mul, 0.48f, 1.72f);

    float lag = ls_clampf((dur_mul - 0.65f) * 0.18f, 0.0f, 0.22f);
    float local_dur = base_dur * dur_mul;
    float p = ls_clampf((eff_age - lag) / fmaxf(local_dur, 0.12f), 0.0f, 1.0f);
    float front = 0.16f + 0.84f * (1.0f - powf(1.0f - p, 1.95f));
    if (out_front != NULL) {
        *out_front = front;
    }
    if (out_finish_t != NULL) {
        *out_finish_t = lag + local_dur;
    }
}

void bfx_fire_spawn_smoke(float x, float y, uint8_t smoke_mode,
                          float base_alpha, bool back_layer)
{
    if (smoke_mode == 255u || base_alpha <= 0.02f) {
        return;
    }
    SimParticle *pt = bfx_alloc_pixel(BATTLE_FX_FIRE, BFX_SUB_FIRE_SMOKE,
                                      back_layer ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL);
    bool is_steam = (smoke_mode == 2u);
    pt->variant = smoke_mode;
    pt->phase = lp_rand_range(0.0f, 6.2831853f);
    pt->x = x;
    pt->y = y;
    pt->spawn_x = x;
    pt->spawn_y = y;
    pt->vx = lp_rand_range(-3.2f, 4.8f);
    pt->vy = -lp_rand_range(is_steam ? 16.0f : 9.5f, is_steam ? 26.0f : 16.5f);
    pt->life = lp_rand_range(is_steam ? 0.82f : 1.05f, is_steam ? 1.38f : 1.85f);
    pt->size = (lp_rand01() < (is_steam ? 0.72f : 0.55f)) ? 1.8f : 1.0f;
    pt->alpha = base_alpha * lp_rand_range(0.88f, 1.12f);
    pt->u.battle.ax = lp_rand_range(-1.5f, 2.8f);
    pt->u.battle.ay = is_steam ? -6.5f : -3.4f;
    pt->u.battle.drag = lp_rand_range(is_steam ? 1.15f : 0.90f, is_steam ? 1.55f : 1.30f);
    pt->u.battle.swirl_amp = lp_rand_range(is_steam ? 5.2f : 4.2f, is_steam ? 9.8f : 8.2f);
    pt->u.battle.swirl_omega = lp_rand_range(1.6f, 2.9f);
}

static void spawn_fire_ember_particle(float x, float y, float tier, float life_mul,
                                      bool burst_spark, bool back_layer)
{
    SimParticle *pt = bfx_alloc_pixel(BATTLE_FX_FIRE, BFX_SUB_FIRE_EMBER,
                                      back_layer ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL);
    float t_w = ls_clampf(tier, 0.0f, 1.0f);
    float lm = ls_clampf(life_mul, 0.30f, 1.40f);
    pt->variant = (uint8_t)(lp_rand01() * 4.0f);
    pt->phase = lp_rand_range(0.0f, 6.2831853f);
    pt->x = x;
    pt->y = y;
    pt->spawn_x = x;
    pt->spawn_y = y;
    pt->alpha = 0.99f;

    if (burst_spark) {
        pt->vx = lp_rand_range(-18.0f, 18.0f);
        pt->vy = -lp_rand_range(22.0f, 39.0f + 6.0f * t_w);
        pt->life = lp_rand_range(0.90f, 1.55f) * lm;
        pt->size = (lp_rand01() < 0.45f) ? 1.8f : 1.0f;
        pt->u.battle.ax = lp_rand_range(-3.0f, 5.0f);
        pt->u.battle.ay = -6.0f;
        pt->u.battle.drag = lp_rand_range(1.45f, 1.95f);
        pt->u.battle.swirl_amp = lp_rand_range(5.5f, 10.5f);
        pt->u.battle.swirl_omega = lp_rand_range(2.4f, 4.2f);
    } else {
        pt->vx = lp_rand_range(-10.0f, 13.5f);
        pt->vy = -lp_rand_range(13.0f, 25.0f + 5.0f * t_w);
        pt->life = lp_rand_range(2.15f, 3.75f) * lm;
        pt->size = (lp_rand01() < 0.40f) ? 1.8f : 1.0f;
        pt->u.battle.ax = lp_rand_range(-2.4f, 4.2f);
        pt->u.battle.ay = -lp_rand_range(4.2f, 7.2f);
        pt->u.battle.drag = lp_rand_range(1.40f, 2.00f);
        pt->u.battle.swirl_amp = lp_rand_range(7.5f, 14.5f);
        pt->u.battle.swirl_omega = lp_rand_range(1.5f, 3.0f);
    }
}

void lighting_particles_battle_fire_embers(float x, float y, float rx, float ry,
                                           int count, float tier, uint8_t surface)
{
    if (count <= 0) {
        return;
    }
    if (count > 36) {
        count = 36;
    }
    const FireSurfaceProfile *sp = fire_surface_profile(surface);
    float reach = ls_clampf(0.55f + 0.45f * sp->reach_mul, 0.55f, 1.05f);

    int ember_n = (surface == BATTLE_SURFACE_ICE_SNOW) ? ((count >= 8) ? 3 : 2) : count;
    for (int i = 0; i < ember_n; i++) {
        float ang = lp_rand_range(0.0f, 6.2831853f);
        float rad = sqrtf(lp_rand01());
        bool burst_spark = (lp_rand01() < sp->spark_ratio);
        float spread = (burst_spark ? 0.78f : 1.22f) * reach;
        float ox = cosf(ang) * (rx * rad * spread);
        float oy = sinf(ang) * (ry * rad * spread);
        float lift = burst_spark ? lp_rand_range(1.0f, 7.0f) : lp_rand_range(3.0f, 26.0f);
        bool back_layer = (oy < -1.5f) && (lp_rand01() < 0.22f);
        spawn_fire_ember_particle(x + ox, y + oy - lift, tier, sp->ember_life_mul,
                                  burst_spark, back_layer);
    }

    if (sp->smoke_mode != 255u) {
        int smoke_n = (sp->smoke_mode == 2u) ? ((count >= 10) ? 14 : 9)
                    : ((count >= 10) ? 6 : 4);
        for (int s = 0; s < smoke_n; s++) {
            float ang = lp_rand_range(0.0f, 6.2831853f);
            float rad = sqrtf(lp_rand01()) * 0.72f * reach;
            bool back_l = (sinf(ang) < -0.20f) && (lp_rand01() < 0.35f);
            bfx_fire_spawn_smoke(x + cosf(ang) * (rx * rad),
                                 y + sinf(ang) * (ry * rad) - lp_rand_range(2.0f, 8.0f),
                                 sp->smoke_mode, sp->smoke_alpha, back_l);
        }
    }
}

void bfx_fire_step_residue(const ParticleStepCtx *ctx, BattleGroundResidue *res)
{
    const FireSurfaceProfile *sp = fire_surface_profile(res->surface);
    float eff_age = res->age - res->delay;
    float burn_dur = res->satellite ? (sp->burn_dur * 0.72f) : sp->burn_dur;
    float shed_end = res->life * (res->satellite ? 0.68f : 0.80f);
    float full_rx = (res->satellite ? ls_clampf(res->rx * 1.05f, 7.0f, 13.0f)
                                    : ls_clampf(res->rx * 1.24f, 12.0f, 24.5f)) * sp->reach_mul;
    float full_ry = (res->satellite ? ls_clampf(res->ry * 1.02f, 3.2f, 5.8f)
                                    : ls_clampf(res->ry * 1.16f, 5.2f, 10.2f)) * sp->reach_mul;

    if (eff_age >= 0.0f && eff_age < shed_end && sp->ember_rate > 0.1f) {
        float cool = 1.0f - ls_clampf(eff_age / shed_end, 0.0f, 1.0f);
        float base_rate = res->satellite ? (sp->ember_rate * 0.36f)
                                         : (sp->ember_rate + 4.5f * res->tier);
        float rate = base_rate * (0.36f + 0.64f * cool);
        res->ember_accum += rate * ctx->dt;
        int n_emit = (int)res->ember_accum;
        if (n_emit > 4) n_emit = 4;
        if (n_emit > 0) {
            res->ember_accum -= (float)n_emit;
            for (int e = 0; e < n_emit; e++) {
                float ang = lp_rand_range(0.0f, 6.2831853f);
                float lfront = 1.0f, lfin = burn_dur;
                if (sp->propagates) {
                    fire_local_burn(res->seed, ang, 1.0f, eff_age, burn_dur, &lfront, &lfin);
                } else {
                    lfront = ls_clampf(0.42f + 0.58f * (eff_age / fmaxf(burn_dur, 0.10f)), 0.42f, 1.0f);
                }
                float rm = fire_burn_radius_mod(res->seed, ang);
                float rf = (sp->propagates && lp_rand01() < 0.74f)
                         ? lp_rand_range(0.88f, 1.05f)
                         : sqrtf(lp_rand01()) * 0.85f;
                float ex = res->x + cosf(ang) * (full_rx * lfront * rm * rf);
                float ey = res->y + sinf(ang) * (full_ry * lfront * rm * rf);
                bool spark = (eff_age < lfin) && (lp_rand01() < sp->spark_ratio);
                bool back_l = (sinf(ang) < -0.35f) && (lp_rand01() < 0.20f);
                spawn_fire_ember_particle(ex, ey - lp_rand_range(0.0f, 3.5f),
                                          res->tier, sp->ember_life_mul, spark, back_l);
            }
        }
    }

    float smoke_end = res->life * ((sp->smoke_mode == 2u)
                                   ? (res->satellite ? 0.44f : 0.54f)
                                   : (res->satellite ? 0.74f : 0.86f));
    float smoke_start = (sp->smoke_mode == 2u) ? 0.02f : 0.12f;
    if (sp->smoke_mode != 255u && sp->smoke_rate > 0.1f
        && eff_age >= smoke_start && eff_age < smoke_end) {
        float scool = 1.0f - ls_clampf((eff_age - smoke_start) / fmaxf(smoke_end - smoke_start, 0.1f),
                                       0.0f, 1.0f);
        float srate = (res->satellite ? (sp->smoke_rate * 0.36f)
                                      : (sp->smoke_rate + 1.6f * res->tier))
                    * (0.35f + 0.65f * scool);
        res->smoke_accum += srate * ctx->dt;
        int n_smk = (int)res->smoke_accum;
        if (n_smk > 3) n_smk = 3;
        if (n_smk > 0) {
            res->smoke_accum -= (float)n_smk;
            for (int s = 0; s < n_smk; s++) {
                float ang = lp_rand_range(0.0f, 6.2831853f);
                float lfront = 1.0f;
                if (sp->propagates) {
                    fire_local_burn(res->seed, ang, 1.0f, eff_age, burn_dur, &lfront, NULL);
                }
                float rad = sqrtf(lp_rand01()) * 0.75f;
                float sx = res->x + cosf(ang) * (full_rx * lfront * rad);
                float sy = res->y + sinf(ang) * (full_ry * lfront * rad) - lp_rand_range(1.0f, 4.0f);
                bool back_l = (sinf(ang) < -0.20f) && (lp_rand01() < 0.35f);
                bfx_fire_spawn_smoke(sx, sy, sp->smoke_mode, sp->smoke_alpha, back_l);
            }
        }
    }
}

bool bfx_fire_render_particle(const SimParticle *pt, float px, float py,
                              float u, int tick, bool big, nshvc_particle *out)
{
    float r = 1.0f, g = 1.0f, b = 1.0f;
    float a = pt->alpha;
    float pw = 1.0f, ph = 1.0f;

    if (pt->u.battle.sub_type == BFX_SUB_FIRE_EMBER) {
        float fade_in = ls_clampf(u / 0.05f, 0.0f, 1.0f);
        bool glint = ((tick + pt->variant * 3) % 4) == 0;
        float add = 0.86f;
        if (u < 0.24f) {
            r = 1.00f; g = glint ? 0.90f : 0.66f; b = glint ? 0.42f : 0.14f;
            a *= 1.00f * fade_in;
            add = 0.92f;
            if (big) { pw = 2.0f; ph = 1.0f; }
        } else if (u < 0.62f) {
            r = 1.00f; g = glint ? 0.64f : 0.36f; b = glint ? 0.16f : 0.05f;
            a *= 0.98f * fade_in;
            add = 0.78f;
            if (big && glint) { pw = 2.0f; ph = 1.0f; }
        } else if (u < 0.86f) {
            r = 0.96f; g = glint ? 0.32f : 0.18f; b = 0.04f;
            a *= 0.88f;
            add = 0.52f;
        } else {
            if ((tick & 1) != 0) return false;
            r = 0.74f; g = 0.12f; b = 0.03f;
            a *= 0.66f;
            add = 0.22f;
        }
        bfx_fill_pixel_particle(out, px, py, pw, ph, r, g, b, a, add, pt->layer_mask, 0.0f);
        return true;
    }

    /* BFX_SUB_FIRE_SMOKE: dark smoke, dusty ash, white steam, or thin metal wisp. */
    uint8_t mode = pt->variant;
    float fade_in = ls_clampf(u / 0.14f, 0.0f, 1.0f);
    float fade_out = 1.0f - ls_clampf((u - 0.36f) / 0.64f, 0.0f, 1.0f);
    if (fade_out <= 0.06f) {
        return false;
    }
    float add = 0.0f;
    if (mode == 2u) {
        bool mist_base = (pt->phase > 3.14159f);
        float expand = 0.55f + 0.95f * sqrtf(ls_clampf(u, 0.0f, 1.0f));
        float radius = (big ? 5.6f : 4.2f) * expand;
        float sf_in = ls_clampf(u / 0.10f, 0.0f, 1.0f);
        float sf_out = 1.0f - ls_clampf((u - 0.25f) / 0.75f, 0.0f, 1.0f);
        sf_out *= sf_out;
        if (mist_base) {
            r = 0.64f + 0.16f * u;
            g = 0.74f + 0.14f * u;
            b = 0.84f + 0.10f * u;
            a *= 0.46f * sf_in * sf_out;
            add = 0.00f;
        } else {
            r = 0.96f;
            g = 0.99f;
            b = 1.00f;
            a *= 0.54f * sf_in * sf_out;
            add = 0.16f;
        }
        *out = (nshvc_particle){
            .x = px, .y = py,
            .size = radius,
            .r = r, .g = g, .b = b,
            .alpha = a,
            .additivity = add,
            .vx = 0.0f, .vy = 0.0f,
            .shape = NSHVC_PARTICLE_SOFT,
            .layer_mask = pt->layer_mask,
            .softness = 0.86f
        };
        return true;
    } else if (mode == 1u) {
        if (u < 0.28f) {
            r = 0.34f; g = 0.29f; b = 0.24f;
            pw = 2.0f; ph = 2.0f;
        } else if (u < 0.64f) {
            r = 0.46f; g = 0.41f; b = 0.35f;
            pw = big ? 3.0f : 2.0f; ph = 2.0f;
        } else {
            r = 0.54f; g = 0.49f; b = 0.44f;
            pw = (u < 0.82f) ? 2.0f : 1.0f; ph = 1.0f;
        }
    } else if (mode == 3u) {
        r = 0.16f + 0.14f * u; g = 0.16f + 0.14f * u; b = 0.18f + 0.14f * u;
        pw = (u < 0.60f) ? 2.0f : 1.0f;
        ph = 1.0f;
    } else {
        if (u < 0.26f) {
            r = 0.14f; g = 0.12f; b = 0.11f;
            pw = 2.0f; ph = 2.0f;
        } else if (u < 0.64f) {
            r = 0.22f; g = 0.20f; b = 0.19f;
            pw = big ? 3.0f : 2.0f; ph = 2.0f;
        } else {
            r = 0.32f; g = 0.30f; b = 0.29f;
            pw = (u < 0.82f) ? 2.0f : 1.0f; ph = 1.0f;
        }
    }
    bfx_fill_pixel_particle(out, px - 0.5f * (pw - 1.0f), py, pw, ph,
                            r, g, b, a * fade_in * fade_out, add, pt->layer_mask, 0.0f);
    return true;
}

static void fire_rim_color(float heat, bool hot_flare, float *r, float *g, float *b,
                           float *alpha, float *add)
{
    if (hot_flare && heat > 0.68f) {
        *r = 1.00f; *g = 0.76f; *b = 0.22f;
        *alpha = 0.98f;
        *add = 0.90f;
    } else if (heat > 0.52f) {
        float m = (heat - 0.52f) / 0.48f;
        *r = 1.00f; *g = 0.34f + 0.26f * m; *b = 0.05f + 0.05f * m;
        *alpha = 0.96f;
        *add = 0.78f + 0.10f * m;
    } else if (heat > 0.24f) {
        float m = (heat - 0.24f) / 0.28f;
        *r = 0.90f + 0.10f * m; *g = 0.14f + 0.20f * m; *b = 0.03f;
        *alpha = 0.90f;
        *add = 0.36f + 0.34f * m;
    } else {
        *r = 0.72f; *g = 0.10f; *b = 0.02f;
        *alpha = 0.72f;
        *add = 0.18f;
    }
}

static void emit_consuming_scorch_oval(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                                       float cx, float cy, float full_rx, float full_ry, u32 seed,
                                       const FireSurfaceProfile *sp, uint8_t surface,
                                       float soot_fade, float core_heat, float eff_age,
                                       float burn_dur, int tick, int bands, bool sat)
{
    if (soot_fade <= 0.04f || full_rx < 2.2f || full_ry < 1.2f) {
        return;
    }
    if (bands < 3) bands = 3;
    if (bands > 6) bands = 6;

    float front_top = 1.0f, fin_top = burn_dur;
    float front_bot = 1.0f, fin_bot = burn_dur;
    if (sp->propagates) {
        fire_local_burn(seed, -1.5707963f, 1.0f, eff_age, burn_dur, &front_top, &fin_top);
        fire_local_burn(seed,  1.5707963f, 1.0f, eff_age, burn_dur, &front_bot, &fin_bot);
    } else {
        float settle = ls_clampf(0.48f + 0.52f * (eff_age / fmaxf(burn_dur, 0.10f)), 0.48f, 1.0f);
        front_top = settle;
        front_bot = settle;
    }

    float ry_top = full_ry * front_top;
    float ry_bot = full_ry * front_bot;
    int y_top = (int)floorf(cy - ry_top + 0.5f);
    int y_bot = (int)floorf(cy + ry_bot + 0.5f);
    if (y_bot <= y_top + 2) {
        y_bot = y_top + 3;
    }
    int total_h = y_bot - y_top;
    if (bands > total_h) {
        bands = total_h;
    }

    float tilt = (bfx_hash01(seed, 101u) - 0.5f) * 2.4f;
    float asym_l = 0.82f + bfx_hash01(seed, 102u) * 0.34f;
    float asym_r = 0.82f + bfx_hash01(seed, 103u) * 0.34f;
    bool is_metal = (surface == BATTLE_SURFACE_METAL);

    for (int i = 0; i < bands; i++) {
        int ry0 = y_top + (i * total_h) / bands;
        int ry1 = y_top + ((i + 1) * total_h) / bands;
        int bh = ry1 - ry0;
        if (bh <= 0) {
            continue;
        }
        float mid_y = (float)ry0 + 0.5f * (float)bh;
        float v = (mid_y < cy)
                ? ((mid_y - cy) / fmaxf(ry_top, 1.0f))
                : ((mid_y - cy) / fmaxf(ry_bot, 1.0f));
        v = ls_clampf(v, -0.96f, 0.96f);
        float profile = sqrtf(fmaxf(0.08f, 1.0f - v * v));

        bool is_top = (i == 0);
        bool is_bot = (i == bands - 1);
        bool is_edge = is_top || is_bot;
        float edge_taper = is_edge ? 0.78f : 1.0f;

        float front_l = front_top, fin_l = burn_dur;
        float front_r = front_top, fin_r = burn_dur;
        if (sp->propagates) {
            float ang_l = 3.1415926f - v * 0.95f;
            float ang_r = v * 0.95f;
            float jit_l = 0.84f + bfx_hash01(seed, 240u + (u32)i) * 0.34f;
            float jit_r = 0.84f + bfx_hash01(seed, 260u + (u32)i) * 0.34f;
            fire_local_burn(seed, ang_l, jit_l, eff_age, burn_dur, &front_l, &fin_l);
            fire_local_burn(seed, ang_r, jit_r, eff_age, burn_dur, &front_r, &fin_r);
        }

        float row_l = full_rx * front_l * profile * edge_taper * asym_l
                    * (0.84f + bfx_hash01(seed, 200u + (u32)i) * 0.32f);
        float row_r = full_rx * front_r * profile * edge_taper * asym_r
                    * (0.84f + bfx_hash01(seed, 220u + (u32)i) * 0.32f);
        float shift = v * tilt;
        float x0 = floorf(cx - row_l + shift + 0.5f);
        float x1 = floorf(cx + row_r + shift + 0.5f);
        float rw = x1 - x0;
        if (rw < 2.0f) {
            continue;
        }

        float base_a = sp->soot_alpha * (is_edge ? 0.62f : 1.00f) * soot_fade;
        bfx_emit_floor_px(out, out_count, max_count,
                          x0, (float)ry0, rw, (float)bh,
                          sp->soot_r, sp->soot_g, sp->soot_b, base_a, 0.0f, false);

        if (core_heat > 0.06f && !is_edge && rw >= 4.0f) {
            float w_frac = is_metal ? (0.54f + 0.36f * core_heat) : (0.36f + 0.20f * core_heat);
            float cw = floorf(rw * w_frac + 0.5f);
            float cx0 = floorf(x0 + 0.5f * (rw - cw) + 0.5f);
            float cr = is_metal ? (0.86f + 0.14f * core_heat) : 1.00f;
            float cg = is_metal ? (0.14f + 0.60f * core_heat) : (0.20f + 0.22f * core_heat);
            float cb = is_metal ? (0.03f + 0.22f * core_heat * core_heat) : 0.03f;
            float add = is_metal ? (0.90f * core_heat) : (0.42f * core_heat);
            bfx_emit_floor_px(out, out_count, max_count,
                              cx0, (float)ry0, cw, (float)bh,
                              cr, cg, cb, sp->core_heat_alpha * core_heat, add, false);
        }

        if (sp->rim_strength <= 0.02f) {
            continue;
        }
        if (is_edge) {
            int segs = (!sat && rw >= 9.0f) ? 2 : 1;
            float base_fin = is_top ? fin_top : fin_bot;
            for (int s = 0; s < segs; s++) {
                u32 hkey = (is_top ? 410u : 430u) + (u32)s;
                float seg_fin = (segs == 2) ? (0.5f * (base_fin + (s == 0 ? fin_l : fin_r))) : base_fin;
                float cool_d = (sat ? 0.52f : 0.78f) + bfx_hash01(seed, hkey) * (sat ? 0.38f : 0.58f);
                if (!sp->propagates) {
                    cool_d *= 0.35f;
                }
                float seg_h = (eff_age <= seg_fin)
                            ? (0.90f + 0.10f * (1.0f - ls_clampf(eff_age / fmaxf(seg_fin, 0.12f), 0.0f, 1.0f) * 0.30f))
                            : (1.0f - ls_clampf((eff_age - seg_fin) / cool_d, 0.0f, 1.0f));
                seg_h *= sp->rim_strength;
                if (seg_h <= 0.08f) {
                    continue;
                }
                if (seg_h <= 0.24f && ((tick + i + s) & 1) != 0) {
                    continue;
                }
                float flick = 0.84f + 0.16f * sinf((float)tick * 2.0f + (float)(hkey & 15u));
                float hh = ls_clampf(seg_h * flick, 0.0f, 1.0f);
                float sx0 = x0 + (segs == 2 ? (s == 0 ? 0.0f : floorf(rw * 0.5f)) : 0.0f);
                float sw = (segs == 2 ? (s == 0 ? floorf(rw * 0.5f) : (rw - floorf(rw * 0.5f))) : rw);
                float sy = is_top ? (float)ry0 : (float)(ry1 - 1);
                if (hh < 0.55f && sw > 3.0f) {
                    float trim = floorf((1.0f - hh / 0.55f) * (sw * 0.45f));
                    sx0 += floorf(trim * 0.5f);
                    sw -= trim;
                }
                float r, g, b, a, add;
                bool flare = (((tick + i * 2 + s + (int)(seed & 3u)) % 4) == 0);
                fire_rim_color(hh, flare, &r, &g, &b, &a, &add);
                bfx_emit_floor_px(out, out_count, max_count,
                                  sx0, sy, fmaxf(1.0f, sw), 1.0f,
                                  r, g, b, a, add, false);
            }
        } else {
            for (int side = 0; side < 2; side++) {
                u32 hkey = 450u + (u32)(i * 2 + side);
                float side_fin = (side == 0) ? fin_l : fin_r;
                float cool_d = (sat ? 0.50f : 0.76f) + bfx_hash01(seed, hkey) * (sat ? 0.40f : 0.62f);
                if (!sp->propagates) {
                    cool_d *= 0.35f;
                }
                float seg_h = (eff_age <= side_fin)
                            ? (0.92f + 0.08f * (1.0f - ls_clampf(eff_age / fmaxf(side_fin, 0.12f), 0.0f, 1.0f) * 0.25f))
                            : (1.0f - ls_clampf((eff_age - side_fin) / cool_d, 0.0f, 1.0f));
                seg_h *= sp->rim_strength;
                if (seg_h <= 0.08f) {
                    continue;
                }
                if (seg_h <= 0.24f && ((tick + i + side) & 1) != 0) {
                    continue;
                }
                float flick = 0.84f + 0.16f * sinf((float)tick * 2.2f + (float)(i * 3 + side));
                float hh = ls_clampf(seg_h * flick, 0.0f, 1.0f);
                float rim_w = (hh > 0.55f && !sat) ? 2.0f : 1.0f;
                float ex = (side == 0) ? (x0 - 1.0f) : (x1 - rim_w + 1.0f);
                float r, g, b, a, add;
                bool flare = (((tick + i * 3 + side + (int)(seed & 3u)) % 4) == 0);
                fire_rim_color(hh, flare, &r, &g, &b, &a, &add);
                bfx_emit_floor_px(out, out_count, max_count,
                                  ex, (float)ry0, rim_w, (float)bh,
                                  r, g, b, a, add, false);
            }
        }
    }
}

static void emit_snow_lobe_band(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                                const BattlePixelLobe *lb, float pad_x, float pad_y,
                                int bands, float r, float g, float b, float alpha,
                                bool dither, bool top_shadow, float fade)
{
    float rx = lb->rx + pad_x;
    float ry = lb->ry + pad_y;
    if (rx < 1.5f || ry < 0.8f) {
        return;
    }
    int y0 = (int)floorf(lb->cy - ry + 0.5f);
    int y1 = (int)floorf(lb->cy + ry + 0.5f);
    if (y1 <= y0 + 1) y1 = y0 + 2;
    int h = y1 - y0;
    if (bands > h) bands = h;
    float tilt = (bfx_hash01(lb->seed, 600u) - 0.5f) * 2.6f;

    for (int i = 0; i < bands; i++) {
        int ry0 = y0 + (i * h) / bands;
        int ry1 = y0 + ((i + 1) * h) / bands;
        int bh = ry1 - ry0;
        if (bh <= 0) continue;
        float v = ls_clampf(((float)ry0 + 0.5f * (float)bh - lb->cy) / fmaxf(ry, 1.0f), -0.95f, 0.95f);
        float prof = sqrtf(fmaxf(0.10f, 1.0f - v * v));
        float wob_l = 0.78f + bfx_hash01(lb->seed, 610u + (u32)i) * 0.44f;
        float wob_r = 0.78f + bfx_hash01(lb->seed, 620u + (u32)i) * 0.44f;
        float shift = v * tilt;
        float x0 = floorf(lb->cx - rx * prof * wob_l + shift + 0.5f);
        float x1 = floorf(lb->cx + rx * prof * wob_r + shift + 0.5f);
        float rw = x1 - x0;
        if (rw < 2.0f) continue;
        bool is_top = (i == 0);
        bool is_bot = (i == bands - 1);
        float ba = alpha * ((is_top || is_bot) ? 0.74f : 1.00f);
        bfx_emit_floor_px(out, out_count, max_count,
                          x0, (float)ry0, rw, (float)bh,
                          r, g, b, ba, 0.0f, dither);
        if (top_shadow && is_top && rw >= 4.0f) {
            bfx_emit_floor_px(out, out_count, max_count,
                              x0 + 1.0f, (float)ry0, rw - 2.0f, 1.0f,
                              0.10f, 0.20f, 0.36f, 0.28f * fade, 0.0f, false);
        }
    }
}

static void emit_snow_melt_puddle(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                                  float cx, float cy, float full_rx, float full_ry, u32 seed,
                                  float fade, float eff_age, int tick, bool sat)
{
    if (fade <= 0.04f || full_rx < 2.5f || full_ry < 1.2f) {
        return;
    }
    float melt_in = ls_clampf(0.45f + 0.55f * (eff_age / 0.28f), 0.45f, 1.0f);

    float size_var = sat ? (0.62f + bfx_hash01(seed, 650u) * 0.68f)
                         : (0.76f + bfx_hash01(seed, 650u) * 0.48f);
    float asp_var  = 0.86f + bfx_hash01(seed, 651u) * 0.30f;
    float base_rx = full_rx * melt_in * size_var * asp_var;
    float base_ry = full_ry * melt_in * size_var / sqrtf(asp_var);

    BattlePixelLobe lobes[3];
    int n_lobes = sat ? ((size_var > 0.90f) ? 2 : 1) : 3;

    float main_ox = (bfx_hash01(seed, 652u) - 0.5f) * base_rx * 0.28f;
    float main_oy = (bfx_hash01(seed, 653u) - 0.5f) * base_ry * 0.24f;
    lobes[0] = (BattlePixelLobe){
        .cx = cx + main_ox,
        .cy = cy + main_oy,
        .rx = base_rx * (sat ? 0.92f : 0.78f),
        .ry = base_ry * (sat ? 0.92f : 0.80f),
        .seed = seed ^ 0x13579BDFu
    };

    if (n_lobes >= 2) {
        float ang1 = bfx_hash01(seed, 654u) * 6.2831853f;
        float dist1 = 0.44f + bfx_hash01(seed, 655u) * 0.30f;
        float sc1 = 0.52f + bfx_hash01(seed, 656u) * 0.34f;
        lobes[1] = (BattlePixelLobe){
            .cx = cx + cosf(ang1) * base_rx * dist1,
            .cy = cy + sinf(ang1) * base_ry * dist1,
            .rx = base_rx * sc1,
            .ry = base_ry * sc1 * (0.85f + bfx_hash01(seed, 657u) * 0.30f),
            .seed = seed ^ 0x2468ACE1u
        };
    }
    if (n_lobes >= 3) {
        float ang1 = bfx_hash01(seed, 654u) * 6.2831853f;
        float ang2 = ang1 + 2.05f + bfx_hash01(seed, 658u) * 1.95f;
        float dist2 = 0.48f + bfx_hash01(seed, 659u) * 0.34f;
        float sc2 = 0.36f + bfx_hash01(seed, 660u) * 0.30f;
        lobes[2] = (BattlePixelLobe){
            .cx = cx + cosf(ang2) * base_rx * dist2,
            .cy = cy + sinf(ang2) * base_ry * dist2,
            .rx = base_rx * sc2,
            .ry = base_ry * sc2 * (0.85f + bfx_hash01(seed, 661u) * 0.30f),
            .seed = seed ^ 0x369CF258u
        };
    }

    for (int l = 0; l < n_lobes; l++) {
        emit_snow_lobe_band(out, out_count, max_count, &lobes[l],
                            1.8f, 1.0f, (l == 0 && !sat) ? 4 : 3,
                            0.32f, 0.46f, 0.62f, 0.24f * fade, true, false, fade);
    }

    for (int l = 0; l < n_lobes; l++) {
        float depth_mul = (l == 0) ? 1.00f : (0.82f + 0.16f * bfx_hash01(seed, 665u + (u32)l));
        emit_snow_lobe_band(out, out_count, max_count, &lobes[l],
                            0.0f, 0.0f, (l == 0 && !sat) ? 4 : 3,
                            0.16f, 0.34f, 0.54f, 0.34f * fade * depth_mul, false, (l == 0), fade);
    }

    int splats = sat ? 1 : 2;
    for (int s = 0; s < splats; s++) {
        float sa = bfx_hash01(seed, 670u + (u32)s) * 6.2831853f;
        float sd = 1.08f + bfx_hash01(seed, 675u + (u32)s) * 0.44f;
        float sx = floorf(cx + cosf(sa) * base_rx * sd + 0.5f);
        float sy = floorf(cy + sinf(sa) * base_ry * sd + 0.5f);
        float sw = (bfx_hash01(seed, 680u + (u32)s) > 0.45f) ? 4.0f : 3.0f;
        float sh = (sw >= 4.0f) ? 2.0f : 1.0f;
        bfx_emit_floor_px(out, out_count, max_count,
                          sx - floorf(sw * 0.5f), sy, sw, sh,
                          0.18f, 0.36f, 0.56f, 0.30f * fade, 0.0f, false);
    }

    if (lobes[0].rx >= 4.0f && fade > 0.20f) {
        float shimmer = 0.78f + 0.22f * sinf((float)tick * 0.85f + (float)(seed & 7u));
        float gx = floorf(lobes[0].cx - lobes[0].rx * 0.40f + 0.5f);
        float gy = floorf(lobes[0].cy - lobes[0].ry * 0.26f + 0.5f);
        float gw = ls_clampf(floorf(lobes[0].rx * 0.34f + 0.5f), 2.0f, 4.0f);
        bfx_emit_floor_px(out, out_count, max_count,
                          gx, gy, gw, 1.0f,
                          0.92f, 0.99f, 1.00f, 0.56f * fade * shimmer, 0.32f, false);
        if (!sat && gw >= 3.0f) {
            bfx_emit_floor_px(out, out_count, max_count,
                              gx - 1.0f, gy + 1.0f, 2.0f, 1.0f,
                              0.84f, 0.96f, 1.00f, 0.38f * fade * shimmer, 0.20f, false);
        }
        if (n_lobes >= 2 && ((tick + (int)(seed & 3u)) % 3) != 0) {
            bfx_emit_floor_px(out, out_count, max_count,
                              floorf(lobes[1].cx - lobes[1].rx * 0.20f + 0.5f),
                              floorf(lobes[1].cy - lobes[1].ry * 0.15f + 0.5f),
                              (lobes[1].rx >= 5.0f) ? 2.0f : 1.0f, 1.0f,
                              0.94f, 0.99f, 1.00f, 0.50f * fade, 0.34f, false);
        }
    }
}

void bfx_fire_emit_residue(const BattleGroundResidue *res, int primary_count,
                           nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                           int shake_x, int shake_y)
{
    float eff_age = res->age - res->delay;
    if (eff_age < 0.0f) {
        return;
    }

    int tick = 0;
    float u15 = lp_tick15_frac(eff_age, res->life, &tick);
    if (u15 >= 0.99f) {
        return;
    }

    const FireSurfaceProfile *sp = fire_surface_profile(res->surface);
    float cx = floorf(res->x - (float)shake_x + 0.5f);
    float cy = floorf(res->y - (float)shake_y + 0.5f);
    bool sat = res->satellite;
    bool crowded = (primary_count >= 4);

    float burn_dur = sat ? (sp->burn_dur * 0.72f) : sp->burn_dur;
    float full_rx = (sat ? ls_clampf(res->rx * 1.05f, 7.0f, 13.0f)
                         : ls_clampf(res->rx * 1.24f, 12.0f, 24.5f)) * sp->reach_mul;
    float full_ry = (sat ? ls_clampf(res->ry * 1.02f, 3.2f, 5.8f)
                         : ls_clampf(res->ry * 1.16f, 5.2f, 10.2f)) * sp->reach_mul;

    if (res->surface == BATTLE_SURFACE_ETHEREAL) {
        float dur = fmaxf(sp->core_heat_dur, 0.35f);
        if (eff_age >= dur) {
            return;
        }
        float bloom_u = ls_clampf(eff_age / (dur * 0.72f), 0.0f, 1.0f);
        if (bloom_u < 0.96f) {
            float bf = (1.0f - bloom_u) * (1.0f - bloom_u);
            float bw = floorf(full_rx * (0.95f + 0.35f * bloom_u) + 0.5f);
            float bh = floorf(full_ry * (0.85f + 0.25f * bloom_u) + 0.5f);
            bfx_emit_floor_px(out, out_count, max_count,
                              cx - floorf(bw * 0.5f), cy - floorf(bh * 0.5f), fmaxf(4.0f, bw), fmaxf(2.0f, bh),
                              1.00f, 0.68f, 0.20f, 0.42f * bf, 0.92f * bf, false);
        }
        for (int ring = 0; ring < 2; ring++) {
            float r_age = eff_age - (float)ring * 0.26f;
            float r_dur = dur * (ring == 0 ? 0.78f : 0.82f);
            if (r_age < 0.0f || r_age >= r_dur) {
                continue;
            }
            float ru = ls_clampf(r_age / r_dur, 0.0f, 1.0f);
            float ease = 1.0f - (1.0f - ru) * (1.0f - ru);
            float rx = full_rx * (0.32f + 1.05f * ease);
            float ry = full_ry * (0.32f + 1.05f * ease);
            float fade = (1.0f - ru) * (1.0f - ru * 0.65f);
            int segs = (ring == 0) ? 14 : 12;
            for (int k = 0; k < segs; k++) {
                float ang = ((float)k / (float)segs) * 6.2831853f + ru * (ring == 0 ? 0.55f : -0.45f);
                float ex = floorf(cx + cosf(ang) * rx + 0.5f);
                float ey = floorf(cy + sinf(ang) * ry + 0.5f);
                bool horiz = (fabsf(sinf(ang)) >= 0.42f);
                bool glint = (((tick + k * 2 + ring) % 3) == 0);
                float pw = horiz ? (glint ? 3.0f : 2.0f) : 1.0f;
                float ph = horiz ? 1.0f : (glint ? 2.0f : 1.0f);
                bfx_emit_floor_px(out, out_count, max_count,
                                  ex - floorf(pw * 0.5f), ey, pw, ph,
                                  1.00f, glint ? 0.90f : 0.62f, glint ? 0.46f : 0.14f,
                                  0.94f * fade, 0.96f * fade, false);
            }
        }
        return;
    }

    float soot_fade = 1.0f - ls_clampf((u15 - (sat ? 0.54f : 0.62f)) / 0.38f, 0.0f, 1.0f);

    if (res->surface == BATTLE_SURFACE_ICE_SNOW) {
        emit_snow_melt_puddle(out, out_count, max_count,
                              cx, cy, full_rx, full_ry, res->seed,
                              soot_fade * (sat ? 0.85f : 1.00f), eff_age, tick, sat);
        return;
    }

    float core_heat = 0.0f;
    if (sp->core_heat_dur > 0.01f && sp->core_heat_alpha > 0.01f) {
        float cdur = sat ? (sp->core_heat_dur * 0.72f) : sp->core_heat_dur;
        float cool = 1.0f - ls_clampf(eff_age / cdur, 0.0f, 1.0f);
        float flick = (res->surface == BATTLE_SURFACE_METAL)
                    ? (0.92f + 0.08f * sinf((float)tick * 1.4f + (float)(res->seed & 7u)))
                    : 1.0f;
        core_heat = powf(cool, (res->surface == BATTLE_SURFACE_METAL) ? 1.10f : 1.85f) * flick;
    }

    emit_consuming_scorch_oval(out, out_count, max_count,
                               cx, cy, full_rx, full_ry, res->seed, sp, res->surface,
                               soot_fade * (sat ? 0.90f : 1.00f), core_heat,
                               eff_age, burn_dur, tick, sat ? 4 : (crowded ? 5 : 6), sat);

    if ((res->surface == BATTLE_SURFACE_DIRT || res->surface == BATTLE_SURFACE_STONE)
        && soot_fade > 0.14f) {
        int ash_n = sat ? 2 : 4;
        bool is_dirt = (res->surface == BATTLE_SURFACE_DIRT);
        for (int a = 0; a < ash_n; a++) {
            float aa = bfx_hash01(res->seed, 540u + (u32)a) * 6.2831853f;
            float ar = 0.22f + bfx_hash01(res->seed, 560u + (u32)a) * 0.56f;
            float ax = floorf(cx + cosf(aa) * (full_rx * ar) + 0.5f);
            float ay = floorf(cy + sinf(aa) * (full_ry * ar) + 0.5f);
            float aw = (a == 0 && !sat) ? 2.0f : 1.0f;
            bfx_emit_floor_px(out, out_count, max_count,
                              ax, ay, aw, 1.0f,
                              is_dirt ? 0.48f : 0.52f,
                              is_dirt ? 0.43f : 0.52f,
                              is_dirt ? 0.38f : 0.56f,
                              0.44f * soot_fade, 0.0f, false);
        }
    }

    if (sp->coal_life > 0.05f && sp->coal_count > 0) {
        float coal_life = sat ? (sp->coal_life * 0.72f) : sp->coal_life;
        float coal_cool = 1.0f - ls_clampf(eff_age / coal_life, 0.0f, 1.0f);
        if (coal_cool > 0.10f) {
            int coals = sat ? ((sp->coal_count >= 3) ? 2 : 1)
                            : (crowded ? ((sp->coal_count + 1) / 2) : sp->coal_count);
            for (int c = 0; c < coals; c++) {
                float ca = bfx_hash01(res->seed, 500u + (u32)c) * 6.2831853f;
                float lfront = 1.0f;
                if (sp->propagates) {
                    fire_local_burn(res->seed, ca, 1.0f, eff_age, burn_dur, &lfront, NULL);
                }
                float cr = (0.16f + bfx_hash01(res->seed, 520u + (u32)c) * 0.52f) * lfront;
                float ox = cosf(ca) * (full_rx * cr);
                float oy = sinf(ca) * (full_ry * cr);
                bool flare = (((tick + c * 3 + (int)(res->seed & 7u)) % 5) == 0) && coal_cool > 0.28f;
                if (coal_cool < 0.28f && ((tick + c) & 1) != 0) {
                    continue;
                }
                bfx_emit_floor_px(out, out_count, max_count,
                                  cx + ox, cy + oy, (flare && !sat && c == 0) ? 2.0f : 1.0f, 1.0f,
                                  1.00f, flare ? 0.68f : (0.20f + 0.28f * coal_cool),
                                  flare ? 0.16f : 0.04f,
                                  0.94f * coal_cool, flare ? 0.78f : 0.44f, false);
            }
        }
    }
}
