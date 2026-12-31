/*
 * particles_battle_shadow.c: surface-aware battle Shadow multi-drain void rifts,
 * swirling rim flecks, retracting tendrils, cosmic starlight pinpricks, rising
 * dark miasma wisps, inward-pulling gravity motes, and OBJ-masked enemy shroud.
 *
 * Keeps no gameplay state (excluded from state/run-ahead in CMakeLists.txt).
 */
#include <math.h>
#include <stddef.h>
#include <string.h>

#include "battle/fighters.h"
#include "lighting/particles_battle_internal.h"

/* Physical surface-adaptation profile for battle Shadow void rifts and umbral blight. */
typedef struct ShadowSurfaceProfile {
    float   reach_mul;       /* void rift & blight footprint multiplier */
    float   patch_life;      /* total duration before dimensional stain seals shut (s) */
    float   blight_r, blight_g, blight_b;
    float   blight_alpha;    /* outer dithered umbral stain opacity */
    float   core_r, core_g, core_b;
    float   core_alpha;      /* inner abyssal ink-void core opacity */
    float   rim_r, rim_g, rim_b;
    float   rim_alpha;       /* glowing amethyst/violet dimensional rim glint opacity */
    float   wisp_rate;       /* ongoing rising dark miasma wisp rate (/s) */
    float   mote_rate;       /* ongoing twinkling gravity starlight mote rate (/s) */
    int     fissures;        /* radial dark tendrils / stone fractures creeping from core */
    int     stars;           /* twinkling Dark-Matter-like void star pinpricks inside core */
    bool    lifts_grit;      /* true on Dirt/Stone: levitates dark grit specks upward */
    bool    ethereal;        /* true on Ethereal: starry cosmic rift with luminous edge */
} ShadowSurfaceProfile;

static const ShadowSurfaceProfile k_shadow_surface[7] = {
    [BATTLE_SURFACE_GRASS] = {
        .reach_mul = 1.08f, .patch_life = 3.25f,
        .blight_r = 0.06f, .blight_g = 0.03f, .blight_b = 0.14f, .blight_alpha = 0.56f,
        .core_r = 0.02f, .core_g = 0.01f, .core_b = 0.07f, .core_alpha = 0.80f,
        .rim_r = 0.68f, .rim_g = 0.30f, .rim_b = 1.00f, .rim_alpha = 0.74f,
        .wisp_rate = 5.4f, .mote_rate = 4.2f, .fissures = 4, .stars = 4,
        .lifts_grit = false, .ethereal = false
    },
    [BATTLE_SURFACE_WOOD] = {
        .reach_mul = 1.00f, .patch_life = 3.15f,
        .blight_r = 0.06f, .blight_g = 0.02f, .blight_b = 0.11f, .blight_alpha = 0.62f,
        .core_r = 0.02f, .core_g = 0.01f, .core_b = 0.05f, .core_alpha = 0.82f,
        .rim_r = 0.74f, .rim_g = 0.32f, .rim_b = 0.98f, .rim_alpha = 0.72f,
        .wisp_rate = 4.8f, .mote_rate = 3.8f, .fissures = 3, .stars = 3,
        .lifts_grit = false, .ethereal = false
    },
    [BATTLE_SURFACE_DIRT] = {
        .reach_mul = 1.10f, .patch_life = 3.25f,
        .blight_r = 0.08f, .blight_g = 0.04f, .blight_b = 0.15f, .blight_alpha = 0.60f,
        .core_r = 0.03f, .core_g = 0.01f, .core_b = 0.07f, .core_alpha = 0.84f,
        .rim_r = 0.70f, .rim_g = 0.32f, .rim_b = 1.00f, .rim_alpha = 0.70f,
        .wisp_rate = 5.6f, .mote_rate = 4.0f, .fissures = 5, .stars = 3,
        .lifts_grit = true, .ethereal = false
    },
    [BATTLE_SURFACE_STONE] = {
        .reach_mul = 1.08f, .patch_life = 3.30f,
        .blight_r = 0.07f, .blight_g = 0.03f, .blight_b = 0.16f, .blight_alpha = 0.56f,
        .core_r = 0.02f, .core_g = 0.01f, .core_b = 0.08f, .core_alpha = 0.84f,
        .rim_r = 0.80f, .rim_g = 0.46f, .rim_b = 1.00f, .rim_alpha = 0.82f,
        .wisp_rate = 4.6f, .mote_rate = 4.5f, .fissures = 5, .stars = 4,
        .lifts_grit = true, .ethereal = false
    },
    [BATTLE_SURFACE_METAL] = {
        .reach_mul = 1.04f, .patch_life = 3.15f,
        .blight_r = 0.05f, .blight_g = 0.02f, .blight_b = 0.12f, .blight_alpha = 0.64f,
        .core_r = 0.01f, .core_g = 0.01f, .core_b = 0.04f, .core_alpha = 0.88f,
        .rim_r = 0.88f, .rim_g = 0.68f, .rim_b = 1.00f, .rim_alpha = 0.84f,
        .wisp_rate = 4.4f, .mote_rate = 4.6f, .fissures = 3, .stars = 4,
        .lifts_grit = false, .ethereal = false
    },
    [BATTLE_SURFACE_ICE_SNOW] = {
        .reach_mul = 1.06f, .patch_life = 3.30f,
        .blight_r = 0.11f, .blight_g = 0.06f, .blight_b = 0.25f, .blight_alpha = 0.54f,
        .core_r = 0.02f, .core_g = 0.01f, .core_b = 0.09f, .core_alpha = 0.86f,
        .rim_r = 0.66f, .rim_g = 0.36f, .rim_b = 0.98f, .rim_alpha = 0.78f,
        .wisp_rate = 5.2f, .mote_rate = 4.0f, .fissures = 4, .stars = 5,
        .lifts_grit = false, .ethereal = false
    },
    [BATTLE_SURFACE_ETHEREAL] = {
        .reach_mul = 1.14f, .patch_life = 3.35f,
        .blight_r = 0.16f, .blight_g = 0.05f, .blight_b = 0.34f, .blight_alpha = 0.50f,
        .core_r = 0.02f, .core_g = 0.00f, .core_b = 0.08f, .core_alpha = 0.86f,
        .rim_r = 0.90f, .rim_g = 0.58f, .rim_b = 1.00f, .rim_alpha = 0.88f,
        .wisp_rate = 4.2f, .mote_rate = 6.4f, .fissures = 4, .stars = 7,
        .lifts_grit = false, .ethereal = true
    }
};

typedef struct BattleSpriteShadow {
    bool    active;
    uint8_t surface;
    float   age;
    float   life;
    float   strength;
    float   wisp_accum;
    u32     seed;
} BattleSpriteShadow;

static BattleSpriteShadow g_sprite_shadow[FIGHTERS];

static const ShadowSurfaceProfile *shadow_surface_profile(uint8_t surface)
{
    return &k_shadow_surface[(surface < 7u) ? surface : BATTLE_SURFACE_STONE];
}

void bfx_shadow_reset(void)
{
    memset(g_sprite_shadow, 0, sizeof g_sprite_shadow);
}

bool bfx_shadow_has_active(void)
{
    for (int f = 0; f < FIGHTERS; f++) {
        if (g_sprite_shadow[f].active) {
            return true;
        }
    }
    return false;
}

float bfx_shadow_patch_life(uint8_t surface)
{
    return shadow_surface_profile(surface)->patch_life;
}

void lighting_particles_battle_sprite_shadow(uint8_t fighter, float strength, float life,
                                             uint8_t surface)
{
    if (fighter >= FIGHTERS) {
        return;
    }
    BattleSpriteShadow *sh = &g_sprite_shadow[fighter];
    float eff_life = (life > 0.30f) ? life : 1.55f;
    u32 seed = (u32)(fighter + 5u) * 0x85EBCA6Bu ^ ((u32)(lp_rand01() * 16777215.0f) + 0xC2B2AE35u);
    if (seed == 0) seed = 0xC2B2AE35u;
    *sh = (BattleSpriteShadow){
        .active = true,
        .surface = (surface < 7u) ? surface : BATTLE_SURFACE_STONE,
        .age = 0.0f,
        .life = eff_life,
        .strength = ls_clampf(strength, 0.0f, 1.0f),
        .wisp_accum = 0.0f,
        .seed = seed
    };
}

static void spawn_shadow_wisp_particle(float x, float y, float tier, bool grit, bool back_layer)
{
    SimParticle *pt = bfx_alloc_pixel(BATTLE_FX_SHADOW, BFX_SUB_SHADOW_WISP,
                                      back_layer ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL);
    float t_w = ls_clampf(tier, 0.0f, 1.0f);
    pt->variant = grit ? 2u : (uint8_t)(lp_rand01() < 0.52f ? 0u : 1u);
    pt->phase = lp_rand_range(0.0f, 6.2831853f);
    pt->x = x;
    pt->y = y;
    pt->spawn_x = x;
    pt->spawn_y = y;

    if (grit) {
        pt->vx = lp_rand_range(-6.0f, 6.0f);
        pt->vy = -lp_rand_range(16.0f, 30.0f);
        pt->life = lp_rand_range(0.58f, 0.96f);
        pt->size = (lp_rand01() < 0.40f) ? 1.8f : 1.0f;
        pt->alpha = 0.88f;
        pt->u.battle.ax = 0.0f;
        pt->u.battle.ay = 34.0f;
        pt->u.battle.drag = 1.6f;
        pt->u.battle.swirl_amp = 2.5f;
        pt->u.battle.swirl_omega = 3.0f;
    } else {
        pt->vx = lp_rand_range(-4.5f, 4.5f);
        pt->vy = -lp_rand_range(12.0f, 24.0f + 5.0f * t_w);
        pt->life = lp_rand_range(0.85f, 1.48f);
        pt->size = (lp_rand01() < 0.54f) ? 1.8f : 1.0f;
        pt->alpha = lp_rand_range(0.68f, 0.86f);
        pt->u.battle.ax = 0.0f;
        pt->u.battle.ay = -5.5f;
        pt->u.battle.drag = lp_rand_range(1.1f, 1.5f);
        pt->u.battle.swirl_amp = lp_rand_range(5.5f, 10.5f);
        pt->u.battle.swirl_omega = lp_rand_range(2.2f, 3.8f);
    }
}

static void spawn_shadow_mote_particle(float x, float y, float cx, float cy,
                                       float tier, bool ethereal, bool back_layer)
{
    SimParticle *pt = bfx_alloc_pixel(BATTLE_FX_SHADOW, BFX_SUB_SHADOW_MOTE,
                                      back_layer ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL);
    float t_w = ls_clampf(tier, 0.0f, 1.0f);
    float r01 = lp_rand01();
    pt->variant = (r01 < (ethereal ? 0.44f : 0.30f)) ? 0u : ((r01 < 0.78f) ? 1u : 2u);
    pt->phase = lp_rand_range(0.0f, 6.2831853f);
    pt->x = x;
    pt->y = y;
    pt->spawn_x = x;
    pt->spawn_y = y;
    float dx = cx - x;
    float dy = cy - y;
    float d = hypotf(dx, dy);
    float pull = (d > 2.0f) ? lp_rand_range(6.0f, 16.0f) : 0.0f;
    pt->vx = (d > 2.0f ? (dx / d) * pull : 0.0f) + lp_rand_range(-5.0f, 5.0f);
    pt->vy = (d > 2.0f ? (dy / d) * (pull * 0.35f) : 0.0f) - lp_rand_range(14.0f, 28.0f + 6.0f * t_w);
    pt->life = lp_rand_range(0.95f, 1.65f);
    pt->size = 1.0f;
    pt->alpha = 0.96f;
    pt->u.battle.ax = 0.0f;
    pt->u.battle.ay = -6.0f;
    pt->u.battle.drag = lp_rand_range(1.25f, 1.75f);
    pt->u.battle.swirl_amp = lp_rand_range(6.5f, 12.5f);
    pt->u.battle.swirl_omega = lp_rand_range(3.0f, 5.2f);
}

void lighting_particles_battle_shadow_wisps(float x, float y, float rx, float ry,
                                            int count, float tier, uint8_t surface)
{
    if (count <= 0) {
        return;
    }
    if (count > 26) {
        count = 26;
    }
    const ShadowSurfaceProfile *sp = shadow_surface_profile(surface);
    for (int i = 0; i < count; i++) {
        float ang = lp_rand_range(0.0f, 6.2831853f);
        float rad = (0.35f + 0.65f * sqrtf(lp_rand01()));
        float ox = cosf(ang) * (rx * rad * sp->reach_mul);
        float oy = sinf(ang) * (ry * rad * sp->reach_mul);
        float lift = lp_rand_range(0.0f, 5.0f);
        bool back_l = (oy < -1.5f) && (lp_rand01() < 0.25f);
        float r01 = lp_rand01();
        if (sp->lifts_grit && r01 < 0.26f) {
            spawn_shadow_wisp_particle(x + ox, y + oy - 1.0f, tier, true, back_l);
        } else if (r01 < (sp->ethereal ? 0.66f : 0.48f)) {
            spawn_shadow_mote_particle(x + ox, y + oy - lift, x, y, tier, sp->ethereal, back_l);
        } else {
            spawn_shadow_wisp_particle(x + ox, y + oy - lift, tier, false, back_l);
        }
    }
}

void bfx_shadow_step_residue(const ParticleStepCtx *ctx, BattleGroundResidue *res)
{
    const ShadowSurfaceProfile *sp = shadow_surface_profile(res->surface);
    float eff_age = res->age - res->delay;
    float shed_end = res->life * (res->satellite ? 0.64f : 0.82f);
    if (eff_age >= 0.0f && eff_age < shed_end) {
        float u_s = ls_clampf(eff_age / fmaxf(shed_end, 0.1f), 0.0f, 1.0f);
        float scale_sat = res->satellite ? 0.36f : 1.0f;
        float full_rx = res->rx * sp->reach_mul;
        float full_ry = res->ry * sp->reach_mul;

        /* Pick one of the off-center sub-drain focal points so wisps & motes track
           where the split drains actually live instead of one dead-center point. */
        int n_dr = res->satellite ? 2 : 3;
        float base_a = bfx_hash01(res->seed, 912u) * 6.2831853f;
        int dk = (int)(lp_rand01() * (float)n_dr);
        if (dk >= n_dr) dk = n_dr - 1;
        float da = base_a + ((float)dk / (float)n_dr) * 6.2831853f
                 + (bfx_hash01(res->seed, 915u + (u32)dk) - 0.5f) * 0.55f;
        float dr = 0.48f + bfx_hash01(res->seed, 920u + (u32)dk) * 0.24f;
        float dcx = res->x + cosf(da) * (full_rx * dr);
        float dcy = res->y + sinf(da) * (full_ry * dr);

        res->smoke_accum += (sp->wisp_rate * scale_sat * (1.0f - u_s * 0.45f)) * ctx->dt;
        if (res->smoke_accum >= 1.0f) {
            res->smoke_accum -= 1.0f;
            float ang = lp_rand_range(0.0f, 6.2831853f);
            float rad = sqrtf(lp_rand01()) * 0.55f * (1.0f - 0.45f * u_s);
            float wx = dcx + cosf(ang) * (full_rx * rad);
            float wy = dcy + sinf(ang) * (full_ry * rad) - 1.0f;
            bool grit = sp->lifts_grit && (lp_rand01() < 0.24f);
            spawn_shadow_wisp_particle(wx, wy, res->tier, grit,
                                       (sinf(ang) < -0.25f) && (lp_rand01() < 0.25f));
        }

        res->ember_accum += (sp->mote_rate * scale_sat * (1.0f - u_s * 0.40f)) * ctx->dt;
        if (res->ember_accum >= 1.0f) {
            res->ember_accum -= 1.0f;
            float ang = lp_rand_range(0.0f, 6.2831853f);
            float rad = (0.20f + sqrtf(lp_rand01()) * 0.50f) * (1.0f - 0.35f * u_s);
            float mx = dcx + cosf(ang) * (full_rx * rad);
            float my = dcy + sinf(ang) * (full_ry * rad) - lp_rand_range(0.5f, 3.5f);
            spawn_shadow_mote_particle(mx, my, dcx, dcy, res->tier, sp->ethereal,
                                       (sinf(ang) < -0.30f) && (lp_rand01() < 0.22f));
        }
    }
}

void bfx_shadow_step_overlays(const ParticleStepCtx *ctx)
{
    for (int f = 0; f < FIGHTERS; f++) {
        BattleSpriteShadow *sh = &g_sprite_shadow[f];
        if (!sh->active) {
            continue;
        }
        sh->age += ctx->dt;
        if (sh->age >= sh->life) {
            sh->active = false;
            continue;
        }
        float u = ls_clampf(sh->age / fmaxf(sh->life, 0.2f), 0.0f, 1.0f);
        sh->wisp_accum += (4.2f * (1.0f - u * 0.65f)) * ctx->dt;
        if (sh->wisp_accum >= 1.0f) {
            sh->wisp_accum -= 1.0f;
            float x0 = 0.0f, y0 = 0.0f, w = 0.0f, h = 0.0f;
            if (bfx_fighter_pic_bounds((uint8_t)f, &x0, &y0, &w, &h)) {
                float sx = x0 + lp_rand_range(0.16f, 0.84f) * w;
                float sy = y0 + lp_rand_range(0.18f, 0.76f) * h;
                spawn_shadow_wisp_particle(sx, sy, 0.5f, false, false);
            }
        }
    }
}

bool bfx_shadow_render_particle(const SimParticle *pt, float px, float py,
                                float u, int tick, bool big, nshvc_particle *out)
{
    float r = 1.0f, g = 1.0f, b = 1.0f;
    float a = pt->alpha;
    float pw = 1.0f, ph = 1.0f;

    if (pt->u.battle.sub_type == BFX_SUB_SHADOW_WISP) {
        float fade_in = ls_clampf(u / 0.14f, 0.0f, 1.0f);
        float fade_out = 1.0f - ls_clampf((u - 0.56f) / 0.44f, 0.0f, 1.0f);
        if (fade_in * fade_out <= 0.05f) {
            return false;
        }
        float soft_flag = 0.0f;
        if (pt->variant == 2u) {
            r = 0.14f; g = 0.10f; b = 0.18f;
            pw = big ? 2.0f : 1.0f;
            ph = 1.0f;
        } else if (pt->variant == 1u) {
            if (u < 0.36f) {
                r = 0.10f; g = 0.04f; b = 0.18f;
                pw = big ? 2.0f : 1.0f; ph = 2.0f;
            } else if (u < 0.72f) {
                r = 0.18f; g = 0.07f; b = 0.30f;
                pw = 2.0f; ph = 2.0f;
                soft_flag = -1.0f;
            } else {
                if ((tick & 1) != 0) return false;
                r = 0.28f; g = 0.12f; b = 0.44f;
                pw = 1.0f; ph = 1.0f;
            }
        } else {
            if (u < 0.34f) {
                r = 0.04f; g = 0.02f; b = 0.08f;
                pw = 2.0f; ph = 2.0f;
            } else if (u < 0.70f) {
                r = 0.09f; g = 0.04f; b = 0.16f;
                pw = big ? 2.0f : 1.0f; ph = 2.0f;
                soft_flag = big ? -1.0f : 0.0f;
            } else {
                if ((tick & 1) != 0) return false;
                r = 0.16f; g = 0.08f; b = 0.26f;
                pw = 1.0f; ph = 1.0f;
            }
        }
        bfx_fill_pixel_particle(out, px, py, pw, ph, r, g, b,
                                a * fade_in * fade_out, 0.0f, pt->layer_mask, soft_flag);
        return true;
    }

    /* BFX_SUB_SHADOW_MOTE: twinkling starlight / amethyst gravity mote. */
    float fade_in = ls_clampf(u / 0.12f, 0.0f, 1.0f);
    float fade_out = 1.0f - ls_clampf((u - 0.58f) / 0.42f, 0.0f, 1.0f);
    if (fade_in * fade_out <= 0.05f) {
        return false;
    }
    bool twinkle = ((tick + pt->variant * 2) % 4) == 0;
    if (u > 0.76f && (tick & 1) != 0) {
        return false;
    }
    float add = 0.84f;
    if (pt->variant == 0u || twinkle) {
        r = 0.94f; g = 0.86f; b = 1.00f;
        add = 0.92f;
    } else if (pt->variant == 1u) {
        r = 0.68f; g = 0.30f; b = 1.00f;
        add = 0.82f;
    } else {
        r = 0.46f; g = 0.14f; b = 0.86f;
        add = 0.68f;
    }
    bfx_fill_pixel_particle(out, px, py, 1.0f, 1.0f, r, g, b,
                            a * fade_in * fade_out, add, pt->layer_mask, 0.0f);
    return true;
}

void bfx_shadow_emit_residue(const BattleGroundResidue *res, int primary_count,
                             nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                             int shake_x, int shake_y)
{
    (void)primary_count;
    float eff_age = res->age - res->delay;
    if (eff_age < 0.0f || eff_age >= res->life) {
        return;
    }

    int tick = 0;
    float u15 = lp_tick15_frac(eff_age, res->life, &tick);
    if (u15 >= 0.99f) {
        return;
    }

    const ShadowSurfaceProfile *sp = shadow_surface_profile(res->surface);
    float cx = floorf(res->x - (float)shake_x + 0.5f);
    float cy = floorf(res->y - (float)shake_y + 0.5f);
    bool sat = res->satellite;
    u32 seed = res->seed;

    float open_in = ls_clampf(0.40f + 0.60f * (eff_age / 0.14f), 0.40f, 1.0f);
    float size_var = sat ? (0.76f + bfx_hash01(seed, 910u) * 0.36f)
                         : (0.94f + bfx_hash01(seed, 910u) * 0.20f);
    float base_rx = (sat ? ls_clampf(res->rx * 1.06f, 6.0f, 12.5f)
                         : ls_clampf(res->rx * 1.32f, 14.5f, 23.5f))
                  * sp->reach_mul * open_in * size_var;
    float base_ry = (sat ? ls_clampf(res->ry * 1.04f, 3.0f, 6.0f)
                         : ls_clampf(res->ry * 1.26f, 6.4f, 10.6f))
                  * sp->reach_mul * open_in * size_var;

    int n_drains = sat ? 2 : 3;
    float base_a = bfx_hash01(seed, 912u) * 6.2831853f;

    typedef struct ShadowDrain {
        float x, y;
        float rx, ry;
        float du;
        float shrink;
        float fade;
        bool  alive;
        u32   dseed;
    } ShadowDrain;
    ShadowDrain dr[3];

    for (int k = 0; k < n_drains; k++) {
        u32 dseed = seed ^ ((u32)(k + 1) * 0x9E3779B9u);
        float ang = base_a + ((float)k / (float)n_drains) * 6.2831853f
                  + (bfx_hash01(seed, 915u + (u32)k) - 0.5f) * 0.52f;
        float dist_f = (sat ? 0.48f : 0.54f) + bfx_hash01(seed, 920u + (u32)k) * 0.22f;
        float sz_f   = (sat ? 0.66f : 0.58f) + bfx_hash01(seed, 925u + (u32)k) * 0.16f;

        float slot_order = (n_drains > 1) ? ((float)k / (float)(n_drains - 1)) : 0.5f;
        float perm = bfx_hash01(seed, 930u + (u32)k);
        float end_frac = ls_clampf(0.60f + 0.36f * (0.65f * slot_order + 0.35f * perm), 0.58f, 0.99f);
        float drain_begin = end_frac * 0.24f;
        float du = ls_clampf((u15 - drain_begin) / fmaxf(end_frac - drain_begin, 0.18f), 0.0f, 1.0f);

        float pull = du * du * (1.25f - 0.25f * du);
        float shrink = 1.0f - 0.88f * ls_clampf(pull, 0.0f, 1.0f);
        float fade = 1.0f - ls_clampf((du - 0.72f) / 0.28f, 0.0f, 1.0f);

        float sep = 0.68f + 0.32f * ls_clampf(du * 1.6f, 0.0f, 1.0f);
        float drx = base_rx * sz_f * shrink;
        float dry = fmaxf(base_ry * sz_f * 1.18f * shrink, drx * 0.52f);
        dr[k] = (ShadowDrain){
            .x = floorf(cx + cosf(ang) * (base_rx * dist_f * sep) + 0.5f),
            .y = floorf(cy + sinf(ang) * (base_ry * dist_f * sep) + 0.5f),
            .rx = drx,
            .ry = dry,
            .du = du,
            .shrink = shrink,
            .fade = fade,
            .alive = (u15 < end_frac && fade > 0.04f),
            .dseed = dseed
        };
    }

    if (!sat && u15 < 0.36f) {
        float bridge_u = ls_clampf(u15 / 0.36f, 0.0f, 1.0f);
        float bridge_f = (1.0f - bridge_u) * (1.0f - bridge_u);
        BattlePixelLobe mid = {
            .cx = cx, .cy = cy,
            .rx = base_rx * 0.54f * (1.0f - 0.45f * bridge_u),
            .ry = base_ry * 0.58f * (1.0f - 0.45f * bridge_u),
            .seed = seed ^ 0x51A0D00Fu
        };
        bfx_emit_curved_lobe(out, out_count, max_count, &mid,
                             0.0f, 0.0f, 5,
                             sp->core_r, sp->core_g, sp->core_b,
                             sp->core_alpha * 0.88f * bridge_f, 0.0f, (bridge_u > 0.48f),
                             false, 0.0f, 0.0f, 0.0f, 0.0f);
    }

    for (int k = 0; k < n_drains; k++) {
        if (!dr[k].alive || dr[k].rx < 1.8f) {
            continue;
        }
        BattlePixelLobe bl = {
            .cx = dr[k].x, .cy = dr[k].y,
            .rx = dr[k].rx, .ry = dr[k].ry,
            .seed = dr[k].dseed ^ 0x73B19E41u
        };
        float pad_x = (sat ? 2.2f : 3.2f) * (0.45f + 0.55f * dr[k].shrink);
        float pad_y = (sat ? 1.2f : 1.8f) * (0.45f + 0.55f * dr[k].shrink);
        bfx_emit_curved_lobe(out, out_count, max_count, &bl,
                             pad_x, pad_y, sat ? 4 : 5,
                             sp->blight_r, sp->blight_g, sp->blight_b,
                             sp->blight_alpha * 0.88f * dr[k].fade, 0.0f, true,
                             false, 0.0f, 0.0f, 0.0f, 0.0f);
    }

    for (int k = 0; k < n_drains; k++) {
        if (!dr[k].alive) {
            continue;
        }
        if (dr[k].rx >= 2.0f && dr[k].ry >= 1.2f) {
            BattlePixelLobe cl = {
                .cx = dr[k].x, .cy = dr[k].y,
                .rx = dr[k].rx, .ry = dr[k].ry,
                .seed = dr[k].dseed ^ 0x51A0D00Fu
            };
            int cbands = (dr[k].ry >= 3.2f) ? 6 : 4;
            bfx_emit_curved_lobe(out, out_count, max_count, &cl,
                                 0.0f, 0.0f, sat ? 4 : cbands,
                                 sp->core_r, sp->core_g, sp->core_b,
                                 sp->core_alpha * dr[k].fade, 0.0f, false,
                                 false, 0.0f, 0.0f, 0.0f, 0.0f);
        } else {
            float pw = (dr[k].du < 0.88f) ? 2.0f : 1.0f;
            float ph = (dr[k].du < 0.80f) ? 2.0f : 1.0f;
            bfx_emit_floor_px(out, out_count, max_count,
                              dr[k].x - floorf(pw * 0.5f), dr[k].y - floorf(ph * 0.5f), pw, ph,
                              sp->core_r, sp->core_g, sp->core_b,
                              sp->core_alpha * dr[k].fade, 0.0f, false);
        }

        if (!sat && k < sp->fissures && dr[k].du < 0.82f) {
            float tang = atan2f(dr[k].y - cy, dr[k].x - cx)
                       + (bfx_hash01(dr[k].dseed, 940u) - 0.5f) * 0.70f;
            float tlen = (7.5f + bfx_hash01(dr[k].dseed, 941u) * 4.0f)
                       * sp->reach_mul * (1.0f - dr[k].du * 0.85f);
            int segs = 3;
            float px = dr[k].x + cosf(tang) * (dr[k].rx * 0.65f);
            float py = dr[k].y + sinf(tang) * (dr[k].ry * 0.65f);
            for (int s = 0; s < segs; s++) {
                float kink = (bfx_hash01(dr[k].dseed, 945u + (u32)s) - 0.5f) * 0.62f;
                float a = tang + kink;
                float step = tlen / (float)segs;
                px += cosf(a) * step;
                py += sinf(a) * step * 0.52f;
                float gx = floorf(px + 0.5f);
                float gy = floorf(py + 0.5f);
                bfx_emit_floor_px(out, out_count, max_count,
                                  gx, gy, 1.0f, 1.0f,
                                  sp->core_r, sp->core_g, sp->core_b,
                                  sp->core_alpha * 0.82f * dr[k].fade, 0.0f, false);
                if (s == 1 && (res->surface == BATTLE_SURFACE_STONE
                               || res->surface == BATTLE_SURFACE_METAL
                               || sp->ethereal)) {
                    bfx_emit_floor_px(out, out_count, max_count,
                                      gx, gy - 1.0f, 1.0f, 1.0f,
                                      sp->rim_r, sp->rim_g, sp->rim_b,
                                      sp->rim_alpha * 0.72f * dr[k].fade, 0.80f, false);
                }
            }
        }

        if (dr[k].du >= 0.16f && dr[k].du <= 0.90f && dr[k].rx >= 1.6f) {
            float spin_dir = (k & 1) ? 1.0f : -1.0f;
            int n_v = sat ? 2 : 3;
            for (int v = 0; v < n_v; v++) {
                float va = ((float)v / (float)n_v) * 6.2831853f
                         + spin_dir * ((float)tick * 0.44f + dr[k].du * 4.8f)
                         + (float)k * 1.1f;
                float vx = floorf(dr[k].x + cosf(va) * (dr[k].rx * 1.04f) + 0.5f);
                float vy = floorf(dr[k].y + sinf(va) * (dr[k].ry * 1.04f) + 0.5f);
                bool violet = ((v + tick) & 1) == 0;
                bfx_emit_floor_px(out, out_count, max_count,
                                  vx, vy, 1.0f, 1.0f,
                                  violet ? sp->rim_r : sp->core_r,
                                  violet ? sp->rim_g : sp->core_g,
                                  violet ? sp->rim_b : sp->core_b,
                                  (violet ? sp->rim_alpha : 0.82f) * dr[k].fade,
                                  violet ? 0.84f : 0.0f, false);
            }
        }

        if (dr[k].du >= 0.84f && dr[k].du <= 0.97f) {
            bfx_emit_floor_px(out, out_count, max_count,
                              dr[k].x, dr[k].y, 1.0f, 1.0f,
                              0.95f, 0.86f, 1.00f,
                              0.92f * dr[k].fade, 0.92f, false);
        } else if (dr[k].rx >= 2.6f) {
            int st_per = (sp->stars >= 6 && !sat) ? 2 : 1;
            for (int st = 0; st < st_per; st++) {
                if (((tick + k * 2 + st * 3 + (int)(seed & 3u)) % 5) == 4) {
                    continue;
                }
                float sa = bfx_hash01(dr[k].dseed, 960u + (u32)st) * 6.2831853f;
                float sr = 0.22f + bfx_hash01(dr[k].dseed, 965u + (u32)st) * 0.52f;
                float sx = floorf(dr[k].x + cosf(sa) * (dr[k].rx * sr) + 0.5f);
                float sy = floorf(dr[k].y + sinf(sa) * (dr[k].ry * sr) + 0.5f);
                bool bright = ((k + st + tick) % 3) == 0;
                bfx_emit_floor_px(out, out_count, max_count,
                                  sx, sy, 1.0f, 1.0f,
                                  bright ? 0.96f : sp->rim_r,
                                  bright ? 0.90f : sp->rim_g,
                                  1.00f,
                                  (bright ? 0.92f : sp->rim_alpha) * dr[k].fade,
                                  0.88f, false);
            }
        }
    }
}

void bfx_shadow_emit_sprites(nshvc_particle *out, uint32_t *out_count, uint32_t max_count)
{
    for (int f = 0; f < FIGHTERS; f++) {
        const BattleSpriteShadow *sh = &g_sprite_shadow[f];
        if (!sh->active) {
            continue;
        }
        float x0 = 0.0f, y0 = 0.0f, w = 0.0f, h = 0.0f;
        if (!bfx_fighter_pic_bounds((uint8_t)f, &x0, &y0, &w, &h) || w < 4.0f || h < 4.0f) {
            continue;
        }
        int tick = 0;
        float u = lp_tick15_frac(sh->age, sh->life, &tick);
        if (u >= 0.98f) {
            continue;
        }
        float fade = (1.0f - u) * sh->strength;
        if (fade <= 0.08f) {
            continue;
        }
        for (int g = 0; g < 3; g++) {
            if (((tick + g * 2 + (int)(sh->seed & 3u)) % 4) == 3) {
                continue;
            }
            float drift_y = (float)((tick + g) % 5) * -0.6f;
            float gx = floorf(x0 + (0.18f + bfx_hash01(sh->seed, 980u + (u32)g) * 0.64f) * w + 0.5f);
            float gy = floorf(y0 + (0.20f + bfx_hash01(sh->seed, 985u + (u32)g) * 0.60f) * h + drift_y + 0.5f);
            bool glow = (g == 2);
            bfx_emit_px(out, out_count, max_count,
                        gx, gy, glow ? 1.0f : 2.0f, 1.0f,
                        glow ? 0.80f : 0.04f,
                        glow ? 0.44f : 0.01f,
                        glow ? 1.00f : 0.12f,
                        (glow ? 0.82f : 0.72f) * fade,
                        glow ? 0.82f : 0.0f, NSHVC_LIGHT_SPRITES, false);
        }
    }
}
