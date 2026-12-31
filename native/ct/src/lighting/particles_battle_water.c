/*
 * particles_battle_water.c: surface-aware battle Water puddles, damp soak collars,
 * expanding splashdown ripples, glistening specular sheen, parabolic splash droplets
 * with floor landing clamps, and dripping wet enemy sprite glints.
 *
 * Keeps no gameplay state (excluded from state/run-ahead in CMakeLists.txt).
 */
#include <math.h>
#include <stddef.h>
#include <string.h>

#include "battle/fighters.h"
#include "lighting/particles_battle_internal.h"

/* Physical surface-adaptation profile for battle Water puddles, wetness, and sheen. */
typedef struct WaterSurfaceProfile {
    float   reach_mul;       /* puddle / wetness footprint multiplier */
    float   patch_life;      /* total drying time of ground wetness (s) */
    float   puddle_end;      /* fraction of life when standing puddle finishes evaporating */
    float   wet_r, wet_g, wet_b;
    float   wet_alpha;       /* darkened ground-wetness soak stain opacity (0 = ethereal) */
    float   pool_r, pool_g, pool_b;
    float   pool_alpha;      /* translucent standing puddle body opacity */
    float   pool_add;        /* 0 on physical surfaces; > 0 for luminous ethereal pools */
    float   rim_r, rim_g, rim_b;
    float   rim_alpha;       /* subtle darker recessed top-edge bank shadow */
    float   spec_boost;      /* glistening specular sheen intensity multiplier */
    bool    high_contrast;   /* true on snow/ice: deeper azure droplets + icy refreeze glint */
    bool    ethereal;        /* true on ethereal: radiant aqua ripples + floating mist pearls */
} WaterSurfaceProfile;

static const WaterSurfaceProfile k_water_surface[7] = {
    [BATTLE_SURFACE_GRASS] = {
        .reach_mul = 1.06f, .patch_life = 3.55f, .puddle_end = 0.84f,
        .wet_r = 0.04f, .wet_g = 0.16f, .wet_b = 0.08f, .wet_alpha = 0.46f,
        .pool_r = 0.12f, .pool_g = 0.42f, .pool_b = 0.64f, .pool_alpha = 0.46f, .pool_add = 0.04f,
        .rim_r = 0.03f, .rim_g = 0.14f, .rim_b = 0.24f, .rim_alpha = 0.36f,
        .spec_boost = 1.28f, .high_contrast = false, .ethereal = false
    },
    [BATTLE_SURFACE_WOOD] = {
        .reach_mul = 0.98f, .patch_life = 3.50f, .puddle_end = 0.80f,
        .wet_r = 0.09f, .wet_g = 0.05f, .wet_b = 0.03f, .wet_alpha = 0.56f,
        .pool_r = 0.13f, .pool_g = 0.38f, .pool_b = 0.58f, .pool_alpha = 0.45f, .pool_add = 0.04f,
        .rim_r = 0.04f, .rim_g = 0.10f, .rim_b = 0.18f, .rim_alpha = 0.34f,
        .spec_boost = 1.32f, .high_contrast = false, .ethereal = false
    },
    [BATTLE_SURFACE_DIRT] = {
        .reach_mul = 1.02f, .patch_life = 3.45f, .puddle_end = 0.74f,
        .wet_r = 0.12f, .wet_g = 0.07f, .wet_b = 0.04f, .wet_alpha = 0.60f,
        .pool_r = 0.16f, .pool_g = 0.36f, .pool_b = 0.48f, .pool_alpha = 0.44f, .pool_add = 0.02f,
        .rim_r = 0.06f, .rim_g = 0.09f, .rim_b = 0.12f, .rim_alpha = 0.38f,
        .spec_boost = 1.20f, .high_contrast = false, .ethereal = false
    },
    [BATTLE_SURFACE_STONE] = {
        .reach_mul = 1.15f, .patch_life = 3.65f, .puddle_end = 0.90f,
        .wet_r = 0.06f, .wet_g = 0.12f, .wet_b = 0.22f, .wet_alpha = 0.50f,
        .pool_r = 0.14f, .pool_g = 0.46f, .pool_b = 0.72f, .pool_alpha = 0.48f, .pool_add = 0.06f,
        .rim_r = 0.03f, .rim_g = 0.14f, .rim_b = 0.30f, .rim_alpha = 0.36f,
        .spec_boost = 1.44f, .high_contrast = false, .ethereal = false
    },
    [BATTLE_SURFACE_METAL] = {
        .reach_mul = 1.08f, .patch_life = 3.45f, .puddle_end = 0.86f,
        .wet_r = 0.04f, .wet_g = 0.10f, .wet_b = 0.18f, .wet_alpha = 0.52f,
        .pool_r = 0.14f, .pool_g = 0.48f, .pool_b = 0.76f, .pool_alpha = 0.46f, .pool_add = 0.08f,
        .rim_r = 0.03f, .rim_g = 0.14f, .rim_b = 0.32f, .rim_alpha = 0.36f,
        .spec_boost = 1.52f, .high_contrast = false, .ethereal = false
    },
    [BATTLE_SURFACE_ICE_SNOW] = {
        .reach_mul = 1.04f, .patch_life = 3.50f, .puddle_end = 0.88f,
        .wet_r = 0.24f, .wet_g = 0.42f, .wet_b = 0.68f, .wet_alpha = 0.38f,
        .pool_r = 0.10f, .pool_g = 0.34f, .pool_b = 0.66f, .pool_alpha = 0.50f, .pool_add = 0.00f,
        .rim_r = 0.05f, .rim_g = 0.16f, .rim_b = 0.44f, .rim_alpha = 0.40f,
        .spec_boost = 1.32f, .high_contrast = true, .ethereal = false
    },
    [BATTLE_SURFACE_ETHEREAL] = {
        .reach_mul = 1.06f, .patch_life = 3.15f, .puddle_end = 0.92f,
        .wet_r = 0.16f, .wet_g = 0.56f, .wet_b = 0.88f, .wet_alpha = 0.22f,
        .pool_r = 0.22f, .pool_g = 0.78f, .pool_b = 1.00f, .pool_alpha = 0.44f, .pool_add = 0.58f,
        .rim_r = 0.50f, .rim_g = 0.94f, .rim_b = 1.00f, .rim_alpha = 0.30f,
        .spec_boost = 1.46f, .high_contrast = false, .ethereal = true
    }
};

typedef struct BattleSpriteWet {
    bool    active;
    uint8_t surface;
    float   age;
    float   life;
    float   strength;
    float   drip_accum;
    u32     seed;
} BattleSpriteWet;

static BattleSpriteWet g_sprite_wet[FIGHTERS];

static const WaterSurfaceProfile *water_surface_profile(uint8_t surface)
{
    return &k_water_surface[(surface < 7u) ? surface : BATTLE_SURFACE_STONE];
}

void bfx_water_reset(void)
{
    memset(g_sprite_wet, 0, sizeof g_sprite_wet);
}

bool bfx_water_has_active(void)
{
    for (int f = 0; f < FIGHTERS; f++) {
        if (g_sprite_wet[f].active) {
            return true;
        }
    }
    return false;
}

float bfx_water_patch_life(uint8_t surface)
{
    return water_surface_profile(surface)->patch_life;
}

void lighting_particles_battle_sprite_wet(uint8_t fighter, float strength, float life,
                                          uint8_t surface)
{
    if (fighter >= FIGHTERS) {
        return;
    }
    BattleSpriteWet *sw = &g_sprite_wet[fighter];
    float eff_life = (life > 0.30f) ? life : 1.45f;
    u32 seed = (u32)(fighter + 3u) * 0x9E3779B1u ^ ((u32)(lp_rand01() * 16777215.0f) + 0x517CC1B7u);
    if (seed == 0) seed = 0x517CC1B7u;
    *sw = (BattleSpriteWet){
        .active = true,
        .surface = (surface < 7u) ? surface : BATTLE_SURFACE_STONE,
        .age = 0.0f,
        .life = eff_life,
        .strength = ls_clampf(strength, 0.0f, 1.0f),
        .drip_accum = 0.0f,
        .seed = seed
    };
}

static void spawn_water_droplet_particle(float x, float y, float ground_y, float tier,
                                         uint8_t surface, bool micro_splash, bool drip,
                                         bool back_layer)
{
    SimParticle *pt = bfx_alloc_pixel(BATTLE_FX_ICE, BFX_SUB_WATER_DROPLET,
                                      back_layer ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL);
    const WaterSurfaceProfile *wp = water_surface_profile(surface);
    float t_w = ls_clampf(tier, 0.0f, 1.0f);
    if (wp->ethereal) {
        pt->variant = 3u;
    } else if (wp->high_contrast) {
        pt->variant = (lp_rand01() < 0.72f) ? 2u : 1u;
    } else {
        pt->variant = (lp_rand01() < 0.44f) ? 0u : 1u;
    }
    pt->phase = lp_rand_range(0.0f, 6.2831853f);
    pt->x = x;
    pt->y = y;
    pt->spawn_x = x;
    pt->spawn_y = wp->ethereal ? 0.0f : ground_y;
    pt->alpha = 0.98f;

    if (drip) {
        pt->vx = lp_rand_range(-4.0f, 4.0f);
        pt->vy = lp_rand_range(6.0f, 18.0f);
        pt->life = lp_rand_range(0.28f, 0.48f);
        pt->size = 1.0f;
        pt->u.battle.ax = 0.0f;
        pt->u.battle.ay = wp->ethereal ? -12.0f : 155.0f;
        pt->u.battle.drag = 0.6f;
        pt->u.battle.swirl_amp = wp->ethereal ? 4.5f : 0.0f;
        pt->u.battle.swirl_omega = 3.2f;
    } else if (wp->ethereal) {
        float ang = lp_rand_range(0.0f, 6.2831853f);
        float spd = lp_rand_range(18.0f, 46.0f + 10.0f * t_w);
        pt->vx = cosf(ang) * spd;
        pt->vy = sinf(ang) * spd * 0.40f - lp_rand_range(14.0f, 34.0f);
        pt->life = lp_rand_range(0.55f, 1.05f);
        pt->size = (lp_rand01() < 0.42f) ? 1.8f : 1.0f;
        pt->u.battle.ax = 0.0f;
        pt->u.battle.ay = -8.0f;
        pt->u.battle.drag = 1.8f;
        pt->u.battle.swirl_amp = lp_rand_range(4.0f, 8.5f);
        pt->u.battle.swirl_omega = lp_rand_range(2.2f, 3.8f);
    } else if (micro_splash) {
        float ang = lp_rand_range(0.0f, 6.2831853f);
        float spd = lp_rand_range(12.0f, 28.0f);
        pt->vx = cosf(ang) * spd;
        pt->vy = -lp_rand_range(24.0f, 48.0f);
        pt->life = lp_rand_range(0.26f, 0.42f);
        pt->size = (lp_rand01() < 0.35f) ? 1.8f : 1.0f;
        pt->u.battle.ax = 0.0f;
        pt->u.battle.ay = 225.0f;
        pt->u.battle.drag = 1.15f;
        pt->u.battle.swirl_amp = 0.0f;
        pt->u.battle.swirl_omega = 0.0f;
    } else {
        float ang = lp_rand_range(0.0f, 6.2831853f);
        float spd = lp_rand_range(20.0f, 52.0f + 12.0f * t_w);
        bool high_arc = (lp_rand01() < 0.56f);
        pt->vx = cosf(ang) * spd;
        pt->vy = sinf(ang) * spd * 0.22f - (high_arc ? lp_rand_range(56.0f, 96.0f)
                                                     : lp_rand_range(30.0f, 58.0f));
        pt->life = lp_rand_range(0.42f, 0.74f);
        pt->size = (lp_rand01() < 0.52f) ? 1.8f : 1.0f;
        pt->u.battle.ax = 0.0f;
        pt->u.battle.ay = (surface == BATTLE_SURFACE_METAL) ? 240.0f : 220.0f;
        pt->u.battle.drag = 0.95f;
        pt->u.battle.swirl_amp = 0.0f;
        pt->u.battle.swirl_omega = 0.0f;
    }
}

void lighting_particles_battle_water_splashes(float x, float y, float rx, float ry,
                                              int count, float tier, uint8_t surface)
{
    if (count <= 0) {
        return;
    }
    if (count > 28) {
        count = 28;
    }
    for (int i = 0; i < count; i++) {
        float ang = lp_rand_range(0.0f, 6.2831853f);
        float rad = sqrtf(lp_rand01()) * 0.65f;
        float ox = cosf(ang) * (rx * rad);
        float oy = sinf(ang) * (ry * rad);
        float lift = lp_rand_range(1.0f, 11.0f);
        float floor_y = y + oy + lp_rand_range(-1.5f, 3.0f);
        bool back_l = (oy < -1.5f) && (lp_rand01() < 0.22f);
        spawn_water_droplet_particle(x + ox, y + oy - lift, floor_y, tier, surface,
                                     false, false, back_l);
    }
}

void bfx_water_step_particle(SimParticle *pt)
{
    /* Clamp ballistic water droplets onto their floor landing Y with a brief 2-frame splash pop. */
    if (pt->spawn_y > 1.0f && pt->vy > 0.0f && pt->y >= pt->spawn_y) {
        pt->y = pt->spawn_y;
        pt->vx *= 0.18f;
        pt->vy = 0.0f;
        pt->u.battle.ay = 0.0f;
        pt->u.battle.drag = 14.0f;
        pt->spawn_y = 0.0f; /* landed marker */
        pt->layer_mask = BFX_FLOOR_MASK;
        if (pt->life > pt->age + 0.07f) {
            pt->life = pt->age + 0.07f;
        }
    }
}

void bfx_water_step_residue(const ParticleStepCtx *ctx, BattleGroundResidue *res)
{
    (void)ctx;
    float eff_age = res->age - res->delay;
    if (eff_age >= 0.0f && res->smoke_accum < 0.5f) {
        res->smoke_accum = 1.0f;
        int n_sp = res->satellite ? 3 : 4;
        for (int d = 0; d < n_sp; d++) {
            float ox = lp_rand_range(-res->rx * 0.35f, res->rx * 0.35f);
            float oy = lp_rand_range(-res->ry * 0.30f, res->ry * 0.30f);
            spawn_water_droplet_particle(res->x + ox, res->y + oy - 1.5f,
                                         res->y + oy + 1.0f, res->tier, res->surface,
                                         true, false, false);
        }
    }
}

void bfx_water_step_overlays(const ParticleStepCtx *ctx)
{
    for (int f = 0; f < FIGHTERS; f++) {
        BattleSpriteWet *sw = &g_sprite_wet[f];
        if (!sw->active) {
            continue;
        }
        sw->age += ctx->dt;
        if (sw->age >= sw->life) {
            sw->active = false;
            continue;
        }
        float u = ls_clampf(sw->age / fmaxf(sw->life, 0.2f), 0.0f, 1.0f);
        sw->drip_accum += (4.8f * (1.0f - u * 0.65f)) * ctx->dt;
        if (sw->drip_accum >= 1.0f) {
            sw->drip_accum -= 1.0f;
            float x0 = 0.0f, y0 = 0.0f, w = 0.0f, h = 0.0f;
            if (bfx_fighter_pic_bounds((uint8_t)f, &x0, &y0, &w, &h)) {
                float sx = x0 + lp_rand_range(0.18f, 0.82f) * w;
                float sy = y0 + lp_rand_range(0.28f, 0.72f) * h;
                float fy = (y0 + h) + lp_rand_range(-1.0f, 2.0f);
                spawn_water_droplet_particle(sx, sy, fy, 0.5f, sw->surface, false, true, false);
            }
        }
    }
}

bool bfx_water_render_particle(const SimParticle *pt, float px, float py,
                               float u, int tick, bool big, nshvc_particle *out)
{
    float r = 1.0f, g = 1.0f, b = 1.0f;
    float a = pt->alpha;
    float pw = 1.0f, ph = 1.0f;
    bool landed = (pt->spawn_y <= 1.0f && pt->u.battle.ay == 0.0f && pt->variant != 3u);
    float fade = 1.0f - ls_clampf((u - 0.64f) / 0.36f, 0.0f, 1.0f);
    if (fade <= 0.06f) {
        return false;
    }
    float add = 0.45f;
    if (landed) {
        pw = big ? 3.0f : 2.0f;
        ph = 1.0f;
        if (pt->variant == 2u) {
            r = 0.16f; g = 0.48f; b = 0.92f;
            add = 0.08f;
        } else {
            r = 0.84f; g = 0.97f; b = 1.00f;
            add = 0.56f;
        }
        a *= 0.88f;
    } else {
        float avx = fabsf(pt->vx);
        float avy = fabsf(pt->vy);
        if (big && (avx > 22.0f || avy > 22.0f)) {
            if (avx >= avy * 1.15f) {
                pw = 2.0f; ph = 1.0f;
            } else if (avy >= avx * 1.15f) {
                pw = 1.0f; ph = 2.0f;
            }
        }
        bool glint = ((tick + pt->variant * 2) % 3) == 0;
        if (pt->variant == 2u) {
            r = glint ? 0.32f : 0.08f;
            g = glint ? 0.68f : 0.38f;
            b = 0.96f;
            add = glint ? 0.16f : 0.02f;
            a *= 0.96f;
        } else if (pt->variant == 3u) {
            r = glint ? 0.88f : 0.46f;
            g = glint ? 1.00f : 0.92f;
            b = 1.00f;
            add = 0.82f;
            a *= 0.92f;
        } else if (pt->variant == 0u || glint) {
            r = 0.86f; g = 0.98f; b = 1.00f;
            add = 0.68f;
            a *= 0.96f;
        } else {
            r = 0.30f; g = 0.78f; b = 1.00f;
            add = 0.34f;
            a *= 0.92f;
        }
    }
    bfx_fill_pixel_particle(out, px, py, pw, ph, r, g, b, a * fade, add, pt->layer_mask, 0.0f);
    return true;
}

void bfx_water_emit_residue(const BattleGroundResidue *res, int primary_count,
                            nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                            int shake_x, int shake_y)
{
    float eff_age = res->age - res->delay;
    if (eff_age < 0.0f || eff_age >= res->life) {
        return;
    }

    int tick = 0;
    float u15 = lp_tick15_frac(eff_age, res->life, &tick);
    if (u15 >= 0.99f) {
        return;
    }

    const WaterSurfaceProfile *wp = water_surface_profile(res->surface);
    float cx = floorf(res->x - (float)shake_x + 0.5f);
    float cy = floorf(res->y - (float)shake_y + 0.5f);
    bool sat = res->satellite;
    u32 seed = res->seed;

    float spread_in = ls_clampf(0.42f + 0.58f * (eff_age / 0.14f), 0.42f, 1.0f);
    float wet_fade = 1.0f - ls_clampf((u15 - 0.56f) / 0.44f, 0.0f, 1.0f);
    wet_fade = wet_fade * (0.60f + 0.40f * wet_fade);

    float p_u = ls_clampf(u15 / fmaxf(wp->puddle_end, 0.25f), 0.0f, 1.0f);
    float pool_fade = 1.0f - ls_clampf((p_u - 0.48f) / 0.52f, 0.0f, 1.0f);
    float pool_shrink = 1.0f - 0.44f * ls_clampf((p_u - 0.42f) / 0.58f, 0.0f, 1.0f);

    float size_var = sat ? (0.62f + bfx_hash01(seed, 840u) * 0.66f)
                         : (0.88f + bfx_hash01(seed, 840u) * 0.32f);
    float asp_var  = 0.84f + bfx_hash01(seed, 841u) * 0.32f;
    float base_rx = (sat ? ls_clampf(res->rx * 1.04f, 5.5f, 14.5f)
                         : ls_clampf(res->rx * 1.24f, 12.5f, 22.5f))
                  * wp->reach_mul * spread_in * size_var * asp_var;
    float base_ry = (sat ? ls_clampf(res->ry * 1.02f, 2.8f, 6.8f)
                         : ls_clampf(res->ry * 1.18f, 5.4f, 10.0f))
                  * wp->reach_mul * spread_in * size_var / sqrtf(asp_var);

    BattlePixelLobe lobes[3];
    bool very_crowded = (primary_count >= 4);
    int n_lobes = sat ? ((base_rx >= 8.2f) ? 2 : 1) : (very_crowded ? 2 : 3);

    float ox0 = (bfx_hash01(seed, 842u) - 0.5f) * base_rx * 0.22f;
    float oy0 = (bfx_hash01(seed, 843u) - 0.5f) * base_ry * 0.20f;
    lobes[0] = (BattlePixelLobe){
        .cx = cx + ox0,
        .cy = cy + oy0,
        .rx = base_rx * (sat ? 0.90f : 0.78f),
        .ry = base_ry * (sat ? 0.90f : 0.80f),
        .seed = seed ^ 0x13579BDFu
    };
    if (n_lobes >= 2) {
        float ang1 = bfx_hash01(seed, 844u) * 6.2831853f;
        float d1   = 0.44f + bfx_hash01(seed, 845u) * 0.28f;
        float sc1  = 0.50f + bfx_hash01(seed, 846u) * 0.30f;
        lobes[1] = (BattlePixelLobe){
            .cx = cx + cosf(ang1) * base_rx * d1,
            .cy = cy + sinf(ang1) * base_ry * d1,
            .rx = base_rx * sc1,
            .ry = base_ry * sc1 * (0.86f + bfx_hash01(seed, 847u) * 0.26f),
            .seed = seed ^ 0x2468ACE1u
        };
    }
    if (n_lobes >= 3) {
        float ang1 = bfx_hash01(seed, 844u) * 6.2831853f;
        float ang2 = ang1 + 2.10f + bfx_hash01(seed, 848u) * 1.90f;
        float d2   = 0.48f + bfx_hash01(seed, 849u) * 0.30f;
        float sc2  = 0.38f + bfx_hash01(seed, 850u) * 0.26f;
        lobes[2] = (BattlePixelLobe){
            .cx = cx + cosf(ang2) * base_rx * d2,
            .cy = cy + sinf(ang2) * base_ry * d2,
            .rx = base_rx * sc2,
            .ry = base_ry * sc2 * (0.86f + bfx_hash01(seed, 851u) * 0.26f),
            .seed = seed ^ 0x369CF258u
        };
    }

    if (wp->wet_alpha > 0.02f && wet_fade > 0.04f) {
        float pad_x = sat ? 3.2f : 5.0f;
        float pad_y = sat ? 1.6f : 2.5f;
        float wet_add = wp->ethereal ? 0.42f : 0.0f;
        bfx_emit_curved_lobe(out, out_count, max_count, &lobes[0],
                             pad_x, pad_y, sat ? 4 : 6,
                             wp->wet_r, wp->wet_g, wp->wet_b,
                             wp->wet_alpha * wet_fade, wet_add, true,
                             false, 0.0f, 0.0f, 0.0f, 0.0f);
        if (n_lobes >= 2) {
            bfx_emit_curved_lobe(out, out_count, max_count, &lobes[1],
                                 sat ? 2.0f : 3.0f, sat ? 1.0f : 1.5f, 4,
                                 wp->wet_r, wp->wet_g, wp->wet_b,
                                 wp->wet_alpha * 0.85f * wet_fade, wet_add, true,
                                 false, 0.0f, 0.0f, 0.0f, 0.0f);
        }
    }

    if (pool_fade > 0.04f) {
        for (int l = 0; l < n_lobes; l++) {
            BattlePixelLobe shrunk = lobes[l];
            shrunk.rx *= pool_shrink;
            shrunk.ry *= pool_shrink;
            float depth = (l == 0) ? 1.00f : (0.82f + 0.16f * bfx_hash01(seed, 855u + (u32)l));
            int pbands = (l == 0) ? (sat ? 4 : 6) : 4;
            bfx_emit_curved_lobe(out, out_count, max_count, &shrunk,
                                 0.0f, 0.0f, pbands,
                                 wp->pool_r, wp->pool_g, wp->pool_b,
                                 wp->pool_alpha * pool_fade * depth, wp->pool_add, false,
                                 (l == 0), wp->rim_r, wp->rim_g, wp->rim_b,
                                 wp->rim_alpha * pool_fade);
        }

        int splats = sat ? 1 : 2;
        for (int s = 0; s < splats; s++) {
            float sa = bfx_hash01(seed, 860u + (u32)s) * 6.2831853f;
            float sd = 1.08f + bfx_hash01(seed, 865u + (u32)s) * 0.42f;
            float sx = floorf(cx + cosf(sa) * base_rx * sd + 0.5f);
            float sy = floorf(cy + sinf(sa) * base_ry * sd + 0.5f);
            float sw = (bfx_hash01(seed, 870u + (u32)s) > 0.45f) ? 3.0f : 2.0f;
            float sh = (sw >= 3.0f && !sat) ? 2.0f : 1.0f;
            bfx_emit_floor_px(out, out_count, max_count,
                              sx - floorf(sw * 0.5f), sy, sw, sh,
                              wp->pool_r, wp->pool_g, wp->pool_b,
                              wp->pool_alpha * 0.85f * pool_fade, wp->pool_add, false);
        }
    }

    int n_rings = sat ? 1 : 2;
    for (int ring = 0; ring < n_rings; ring++) {
        float r_age = eff_age - (float)ring * 0.24f;
        float rip_dur = sat ? 0.54f : 0.68f;
        if (r_age < 0.0f || r_age >= rip_dur || pool_fade <= 0.12f) {
            continue;
        }
        float ru = ls_clampf(r_age / rip_dur, 0.0f, 1.0f);
        float ease = 1.0f - (1.0f - ru) * (1.0f - ru);
        float rrx = lobes[0].rx * (0.24f + 0.88f * ease);
        float rry = lobes[0].ry * (0.24f + 0.88f * ease);
        float rf = (1.0f - ru) * (1.0f - ru * 0.45f) * (ring == 0 ? 1.0f : 0.78f);
        int segs = sat ? 6 : 8;
        for (int k = 0; k < segs; k++) {
            float ang = ((float)k / (float)segs) * 6.2831853f + 0.22f * (float)(seed & 3u) + (float)ring * 0.35f;
            float ex = floorf(lobes[0].cx + cosf(ang) * rrx + 0.5f);
            float ey = floorf(lobes[0].cy + sinf(ang) * rry + 0.5f);
            bool horiz = (fabsf(sinf(ang)) >= 0.42f);
            float pw = horiz ? 2.0f : 1.0f;
            float ph = 1.0f;
            float ra = (wp->high_contrast ? 0.72f : 0.78f) * rf * ls_clampf(wp->spec_boost, 0.95f, 1.35f);
            bfx_emit_floor_px(out, out_count, max_count,
                              ex - floorf(pw * 0.5f), ey, pw, ph,
                              wp->high_contrast ? 0.92f : 0.86f,
                              wp->high_contrast ? 0.99f : 0.98f,
                              1.00f, ls_clampf(ra, 0.0f, 0.94f), wp->high_contrast ? 0.34f : 0.72f, false);
        }
    }

    float sheen_fade = fmaxf(pool_fade, wet_fade * 0.52f);
    if (lobes[0].rx >= 3.0f && sheen_fade > 0.12f) {
        float drift = sinf((float)tick * 0.55f + (float)(seed & 7u));
        float shimmer = (0.74f + 0.26f * sinf((float)tick * 0.95f + (float)(seed & 15u))) * wp->spec_boost;
        float gx = floorf(lobes[0].cx - lobes[0].rx * (0.36f * pool_shrink) + drift * 1.2f + 0.5f);
        float gy = floorf(lobes[0].cy - lobes[0].ry * (0.24f * pool_shrink) + 0.5f);
        float gw = ls_clampf(floorf(lobes[0].rx * 0.40f * pool_shrink + 0.5f), 2.0f, sat ? 4.0f : 5.0f);
        float add_s = wp->high_contrast ? 0.42f : 0.70f;

        bfx_emit_floor_px(out, out_count, max_count,
                          gx, gy, gw, 1.0f,
                          0.94f, 0.99f, 1.00f,
                          ls_clampf(0.64f * sheen_fade * shimmer, 0.0f, 0.96f), add_s, false);
        if (!sat && gw >= 3.0f) {
            bfx_emit_floor_px(out, out_count, max_count,
                              gx - 1.0f, gy + 1.0f, 2.0f, 1.0f,
                              0.82f, 0.97f, 1.00f,
                              ls_clampf(0.46f * sheen_fade * shimmer, 0.0f, 0.82f), add_s * 0.78f, false);
        }

        if (((tick + (int)(seed & 3u)) % 3) != 0) {
            float tx, ty;
            if (n_lobes >= 2) {
                tx = floorf(lobes[1].cx - lobes[1].rx * 0.18f + 0.5f);
                ty = floorf(lobes[1].cy - lobes[1].ry * 0.14f + 0.5f);
            } else {
                tx = floorf(lobes[0].cx + lobes[0].rx * 0.30f * pool_shrink + 0.5f);
                ty = floorf(lobes[0].cy + lobes[0].ry * 0.20f * pool_shrink + 0.5f);
            }
            bfx_emit_floor_px(out, out_count, max_count,
                              tx, ty, (!sat && lobes[0].rx >= 7.0f) ? 2.0f : 1.0f, 1.0f,
                              0.96f, 0.99f, 1.00f,
                              ls_clampf(0.58f * sheen_fade * shimmer, 0.0f, 0.92f), add_s, false);
        }
        if (!sat && wet_fade > 0.22f && ((tick + (int)(seed & 7u)) % 4) < 2) {
            float wx = floorf(lobes[0].cx + lobes[0].rx * 0.88f + 0.5f);
            float wy = floorf(lobes[0].cy - lobes[0].ry * 0.45f + 0.5f);
            bfx_emit_floor_px(out, out_count, max_count,
                              wx, wy, 2.0f, 1.0f,
                              0.88f, 0.97f, 1.00f,
                              ls_clampf(0.42f * wet_fade * wp->spec_boost, 0.0f, 0.72f), add_s * 0.75f, false);
        }
    }
}

void bfx_water_emit_sprites(nshvc_particle *out, uint32_t *out_count, uint32_t max_count)
{
    for (int f = 0; f < FIGHTERS; f++) {
        const BattleSpriteWet *sw = &g_sprite_wet[f];
        if (!sw->active) {
            continue;
        }
        float x0 = 0.0f, y0 = 0.0f, w = 0.0f, h = 0.0f;
        if (!bfx_fighter_pic_bounds((uint8_t)f, &x0, &y0, &w, &h) || w < 4.0f || h < 4.0f) {
            continue;
        }
        int tick = 0;
        float u = lp_tick15_frac(sw->age, sw->life, &tick);
        if (u >= 0.98f) {
            continue;
        }
        float fade = (1.0f - u) * sw->strength;
        if (fade <= 0.08f) {
            continue;
        }
        for (int g = 0; g < 2; g++) {
            if (((tick + g * 2 + (int)(sw->seed & 3u)) % 4) == 3) {
                continue;
            }
            float gx = floorf(x0 + (0.20f + bfx_hash01(sw->seed, 880u + (u32)g) * 0.60f) * w + 0.5f);
            float gy = floorf(y0 + (0.18f + bfx_hash01(sw->seed, 885u + (u32)g) * 0.56f) * h + 0.5f);
            bfx_emit_px(out, out_count, max_count,
                        gx, gy, (g == 0) ? 2.0f : 1.0f, 1.0f,
                        0.86f, 0.98f, 1.00f,
                        0.64f * fade, 0.62f, NSHVC_LIGHT_SPRITES, false);
        }
    }
}
