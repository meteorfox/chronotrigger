/*
 * particles_battle_ice.c: battle Ice frost residues, background scenery frost,
 * OBJ-masked sprite frost coatings, enemy micro-shake, 2.5D falling ice debris,
 * and drifting frost flake particles.
 *
 * Keeps no gameplay state (excluded from state/run-ahead in CMakeLists.txt).
 */
#include <math.h>
#include <stddef.h>
#include <string.h>

#include "battle/fighters.h"
#include "lighting/particles_battle_internal.h"
#include "video/picture.h"
#include "video/view.h"

enum {
    BATTLE_ICE_DEBRIS_MAX = 40,
    ICE_CHUNKS_BASE       = 6
};

typedef struct BattleBgFrost {
    bool  active;
    bool  wide;
    float cx, cy;
    float rx, ry;
    float age;
    float life;
    float tier;
    u32   seed;
} BattleBgFrost;

typedef struct BattleSpriteFrost {
    bool  active;
    bool  encased;    /* true: directly struck target (micro-shakes then shatters ice off) */
    bool  shattered;  /* true: clinging ice chunks have broken off into falling debris */
    float age;
    float life;
    float strength;
    u32   seed;
} BattleSpriteFrost;

typedef struct BattleIceDebris {
    bool    active;
    bool    landed;
    uint8_t bounces;
    uint8_t variant;
    bool    flip;
    float   origin_x;   /* Enemy's base center X on ground plane */
    float   max_r;      /* Isometric ground-plane max radius from (origin_x, 0) (E/W px) */
    float   gx;         /* East/West ground-plane X (1.0 screen scale, zero shortening) */
    float   gz;         /* North/South ground-plane offset from enemy feet (foreshortened) */
    float   foot_y;     /* Enemy's base ground-plane screen Y (gz == 0) */
    float   h;          /* Height above ground plane (>= 0; screen_y = foot_y + gz*ns - h) */
    float   vx;         /* East/West ground-plane velocity (px/s, zero shortening) */
    float   vz;         /* North/South ground-plane velocity (world units/s, scaled by ns) */
    float   vh;         /* Vertical velocity along height axis (+up, -down) */
    float   scale;
    float   delay;
    float   age;
    float   melt_age;
    float   melt_life;
    u32     seed;
} BattleIceDebris;

static BattleBgFrost     g_bg_frost;
static BattleSpriteFrost g_sprite_frost[FIGHTERS];
static BattleIceDebris   g_ice_debris[BATTLE_ICE_DEBRIS_MAX];

/* Tuned 2.5D ground-plane break-off & frost parameters (E/W 1.0, N/S foreshortened). */
static const float ICE_OUT_VX      = 10.0f;
static const float ICE_POP_VY      = 4.0f;
static const float ICE_GRAVITY     = 285.0f;
static const float ICE_DRAG        = 2.4f;
static const float ICE_BOUNCE      = 0.14f;
static const float ICE_NS_PROJ     = 0.48f;
static const float ICE_MAX_RAD     = 9.0f;
static const float ICE_SHAKE_SEC   = 0.22f;
static const float ICE_FROST_ALPHA = 0.34f;

void bfx_ice_reset(void)
{
    memset(&g_bg_frost, 0, sizeof g_bg_frost);
    memset(g_sprite_frost, 0, sizeof g_sprite_frost);
    memset(g_ice_debris, 0, sizeof g_ice_debris);
}

bool bfx_ice_has_active(void)
{
    if (g_bg_frost.active) {
        return true;
    }
    for (int f = 0; f < FIGHTERS; f++) {
        if (g_sprite_frost[f].active) {
            return true;
        }
    }
    for (int i = 0; i < BATTLE_ICE_DEBRIS_MAX; i++) {
        if (g_ice_debris[i].active) {
            return true;
        }
    }
    return false;
}

void lighting_particles_battle_bg_frost(float cx, float cy, float rx, float ry,
                                        float tier, bool wide)
{
    u32 seed = ((u32)(int)floorf(cx * 17.0f) * 2654435761u)
             ^ ((u32)(int)floorf(cy * 29.0f) * 2246822519u)
             ^ ((u32)(lp_rand01() * 65535.0f) * 3266489917u)
             ^ 0xF2057B60u;
    if (seed == 0) seed = 0xF2057B60u;
    g_bg_frost = (BattleBgFrost){
        .active = true,
        .wide = wide,
        .cx = cx, .cy = cy,
        .rx = (rx > 20.0f) ? rx : (wide ? 96.0f : 52.0f),
        .ry = (ry > 16.0f) ? ry : (wide ? 56.0f : 38.0f),
        .age = 0.0f,
        .life = wide ? 2.25f : 1.95f,
        .tier = ls_clampf(tier, 0.0f, 1.0f),
        .seed = seed
    };
}

void lighting_particles_battle_sprite_frost(uint8_t fighter, float strength, float life, bool encased)
{
    if (fighter >= FIGHTERS || strength <= 0.01f) {
        return;
    }
    BattleSpriteFrost *sf = &g_sprite_frost[fighter];
    float eff_life = (life > 0.2f) ? life : 1.95f;
    /* Never downgrade an actively encased target into a light nearby chill. */
    if (sf->active && sf->encased && !encased) {
        return;
    }
    if (sf->active && sf->strength > strength && sf->age < sf->life * 0.5f && !encased) {
        return;
    }
    u32 seed = ((u32)(fighter + 1u) * 2654435761u)
             ^ ((u32)(lp_rand01() * 65535.0f) * 2246822519u)
             ^ 0x59217EF0u;
    if (seed == 0) seed = 0x59217EF0u;
    *sf = (BattleSpriteFrost){
        .active = true,
        .encased = encased,
        .shattered = false,
        .age = 0.0f,
        .life = eff_life,
        .strength = ls_clampf(strength, 0.0f, 1.0f),
        .seed = seed
    };
}

/* Visual-only horizontal micro-shake (-1 / +1 dot) while an encased enemy shivers
   right before the clinging ice crust breaks off them (zero gameplay state mutated). */
int bfx_ice_sprite_shake_dx(uint8_t fighter)
{
    if (fighter >= FIGHTERS) {
        return 0;
    }
    const BattleSpriteFrost *sf = &g_sprite_frost[fighter];
    if (!sf->active || !sf->encased) {
        return 0;
    }
    float shake_end = ICE_SHAKE_SEC + 0.03f;
    if (sf->age < 0.035f || sf->age >= shake_end) {
        return 0;
    }
    int step = (int)floorf((sf->age - 0.035f) * 30.0f);
    return (step & 1) ? 1 : -1;
}

static void spawn_ice_debris_from_sprite(uint8_t fighter, u32 seed)
{
    float x0 = 0.0f, y0 = 0.0f, w = 0.0f, h = 0.0f;
    if (!bfx_fighter_pic_bounds(fighter, &x0, &y0, &w, &h) || w < 4.0f || h < 4.0f) {
        return;
    }
    float cx = x0 + 0.5f * w;
    float foot_y = y0 + h - 1.0f;
    float ns = ICE_NS_PROJ;

    int count = ICE_CHUNKS_BASE + ((w >= 34.0f) ? 2 : 0);
    for (int i = 0; i < count; i++) {
        /* Pick a free debris slot, or evict the oldest melted slot. */
        int slot = -1;
        for (int s = 0; s < BATTLE_ICE_DEBRIS_MAX; s++) {
            if (!g_ice_debris[s].active) {
                slot = s;
                break;
            }
        }
        if (slot < 0) {
            float best = -1.0f;
            slot = 0;
            for (int s = 0; s < BATTLE_ICE_DEBRIS_MAX; s++) {
                float score = g_ice_debris[s].landed ? (1.0f + g_ice_debris[s].melt_age) : g_ice_debris[s].age;
                if (score > best) {
                    best = score;
                    slot = s;
                }
            }
        }

        /* Distribute break-off azimuths around the enemy's 3D body on the oblique ground
           plane: East/West (cos) has 1.0 screen scale, North/South (sin) foreshortens by ns. */
        float theta = (6.2831853f * ((float)i + 0.35f) / (float)count)
                    + (bfx_hash01(seed, 390u + (u32)i) - 0.5f) * 0.55f;
        float ct = cosf(theta);
        float st = sinf(theta);
        float base_r = w * 0.34f;
        float limit_r = base_r + ICE_MAX_RAD;
        float body_r = w * (0.14f + bfx_hash01(seed, 400u + (u32)i) * 0.20f);
        float gx = cx + ct * body_r;
        float gz = st * (body_r * 0.65f);
        float u_y = 0.16f + bfx_hash01(seed, 420u + (u32)i) * 0.64f;
        float py = y0 + u_y * h;
        float ground_y = foot_y + gz * ns;
        float h0 = fmaxf(2.0f, ground_y - py);

        /* Shake-off velocity in 3D ground-plane space (gx, gz) + vertical height h,
           ballistically capped so chunks from any height land smoothly within limit_r
           on the isometric ground plane (E/W = limit_r, N/S screen = limit_r * ns). */
        float vh = lp_rand_range(-4.0f, ICE_POP_VY);
        float t_fall = (vh + sqrtf(fmaxf(0.0f, vh * vh + 2.0f * ICE_GRAVITY * h0))) / ICE_GRAVITY;
        float eff_t = ((1.0f - expf(-ICE_DRAG * t_fall)) / ICE_DRAG) * (1.0f + 0.35f * ICE_BOUNCE);
        float r0 = hypotf(gx - cx, gz);
        float room = fmaxf(0.0f, limit_r - r0);
        float spd_cap = (eff_t > 0.01f) ? (room / eff_t) : 0.0f;
        float spd_max = fminf(ICE_OUT_VX, spd_cap);
        float spd = lp_rand_range(spd_max * 0.30f, spd_max);
        float vx = ct * spd;
        float vz = st * spd;
        float delay = (float)(i % 4) * 0.022f;

        g_ice_debris[slot] = (BattleIceDebris){
            .active = true,
            .landed = false,
            .bounces = 0,
            .variant = (uint8_t)((i + (int)(seed & 3u)) & 3),
            .flip = ((seed >> (i & 7)) & 1u) != 0,
            .origin_x = cx,
            .max_r = limit_r,
            .gx = gx,
            .gz = gz,
            .foot_y = foot_y,
            .h = h0,
            .vx = vx,
            .vz = vz,
            .vh = vh,
            .scale = (i < 3) ? lp_rand_range(0.86f, 1.04f) : lp_rand_range(0.66f, 0.88f),
            .delay = delay,
            .age = 0.0f,
            .melt_age = 0.0f,
            .melt_life = lp_rand_range(1.25f, 1.78f),
            .seed = seed ^ ((u32)(i + 1) * 0x9E3779B9u)
        };
    }

    /* Soft local puff of tiny snow-white frost dust flaking down off the shivering sprite. */
    for (int k = 0; k < 5; k++) {
        SimParticle *pt = bfx_alloc_pixel(BATTLE_FX_ICE, BFX_SUB_FROST_FLAKE, NSHVC_LIGHT_ALL);
        float ang = (6.2831853f * ((float)k + 0.5f) / 5.0f) + lp_rand_range(-0.3f, 0.3f);
        float dust_spd = ICE_OUT_VX * 0.70f;
        pt->variant = (uint8_t)(k & 3);
        pt->phase = lp_rand_range(0.0f, 6.2831853f);
        pt->x = cx + cosf(ang) * lp_rand_range(w * 0.10f, w * 0.34f);
        pt->y = y0 + lp_rand_range(h * 0.18f, h * 0.72f);
        pt->spawn_x = pt->x;
        pt->spawn_y = pt->y;
        pt->vx = cosf(ang) * lp_rand_range(dust_spd * 0.25f, dust_spd);
        pt->vy = sinf(ang) * lp_rand_range(dust_spd * 0.25f, dust_spd) * ns
               + lp_rand_range(-fminf(3.0f, ICE_POP_VY), 5.0f);
        pt->life = lp_rand_range(0.32f, 0.56f);
        pt->size = 1.0f;
        pt->alpha = 0.94f;
        pt->u.battle.ax = 0.0f;
        pt->u.battle.ay = 64.0f;
        pt->u.battle.drag = 2.2f;
        pt->u.battle.swirl_amp = 2.0f;
        pt->u.battle.swirl_omega = 3.2f;
    }
}

void lighting_particles_battle_frost_mist(float x, float y, float rx, float ry, int count)
{
    if (count <= 0) {
        return;
    }
    if (count > 20) {
        count = 20;
    }
    for (int i = 0; i < count; i++) {
        /* Keep most flakes on the environment/floor plane, with a few airy front specks. */
        uint8_t mask = (i % 3 == 0) ? NSHVC_LIGHT_ALL : BFX_FLOOR_MASK;
        SimParticle *pt = bfx_alloc_pixel(BATTLE_FX_ICE, BFX_SUB_FROST_FLAKE, mask);
        float ang = lp_rand_range(0.0f, 6.2831853f);
        float rad = sqrtf(lp_rand01());
        pt->variant = (uint8_t)(i & 3);
        pt->phase = lp_rand_range(0.0f, 6.2831853f);
        pt->x = x + cosf(ang) * (rx * rad);
        pt->y = y + sinf(ang) * (ry * rad) - lp_rand_range(4.0f, 16.0f);
        pt->spawn_x = pt->x;
        pt->spawn_y = pt->y;
        pt->vx = lp_rand_range(-4.5f, 4.5f);
        pt->vy = lp_rand_range(4.5f, 10.5f);
        pt->life = lp_rand_range(1.10f, 1.95f);
        pt->size = (lp_rand01() < 0.35f) ? 2.0f : 1.0f;
        pt->alpha = lp_rand_range(0.75f, 0.96f);
        pt->u.battle.ax = 0.0f;
        pt->u.battle.ay = 0.8f;
        pt->u.battle.drag = 0.65f;
        pt->u.battle.swirl_amp = lp_rand_range(5.5f, 10.5f);
        pt->u.battle.swirl_omega = lp_rand_range(2.4f, 4.6f);
    }
}

void bfx_ice_step_overlays(const ParticleStepCtx *ctx)
{
    if (g_bg_frost.active) {
        g_bg_frost.age += ctx->dt;
        if (g_bg_frost.age >= g_bg_frost.life) {
            g_bg_frost.active = false;
        }
    }
    for (int f = 0; f < FIGHTERS; f++) {
        BattleSpriteFrost *sf = &g_sprite_frost[f];
        if (!sf->active) {
            continue;
        }
        sf->age += ctx->dt;
        /* Begin shedding ice chunks as the enemy finishes shaking them loose. */
        float drop_t = ICE_SHAKE_SEC - 0.03f;
        if (sf->encased && !sf->shattered && sf->age >= drop_t) {
            sf->shattered = true;
            spawn_ice_debris_from_sprite((uint8_t)f, sf->seed);
        }
        if (sf->age >= sf->life) {
            sf->active = false;
        }
    }

    float floor_x0 = (float)view.margin + 6.0f;
    float floor_x1 = (float)view.margin + (float)SCREEN_WIDTH - 6.0f;
    for (int i = 0; i < BATTLE_ICE_DEBRIS_MAX; i++) {
        BattleIceDebris *d = &g_ice_debris[i];
        if (!d->active) {
            continue;
        }
        d->age += ctx->dt;
        if (d->age < d->delay) {
            continue;
        }
        if (!d->landed) {
            d->gx = ls_clampf(d->gx + d->vx * ctx->dt, floor_x0, floor_x1);
            d->gz += d->vz * ctx->dt;
            /* Hard safety bound in isometric ground-plane space (E/W = max_r, N/S projects by ns). */
            float rdx = d->gx - d->origin_x;
            float rdz = d->gz;
            float rdist = hypotf(rdx, rdz);
            if (d->max_r > 0.5f && rdist > d->max_r) {
                float s = d->max_r / rdist;
                d->gx = d->origin_x + rdx * s;
                d->gz = rdz * s;
                d->vx = 0.0f;
                d->vz = 0.0f;
            }
            float damp = expf(-ICE_DRAG * ctx->dt);
            d->vx *= damp;
            d->vz *= damp;

            /* Gravity operates strictly along the vertical height axis h above ground. */
            d->h  += d->vh * ctx->dt;
            d->vh -= ICE_GRAVITY * ctx->dt;

            if (d->h <= 0.0f && d->vh < 0.0f) {
                d->h = 0.0f;
                if (d->bounces == 0) {
                    d->bounces = 1;
                    /* Tiny grounded tumble clink right at the enemy's feet. */
                    d->vh = ls_clampf(-d->vh * ICE_BOUNCE, 4.0f, 20.0f);
                    d->vx *= 0.32f;
                    d->vz *= 0.32f;
                } else {
                    d->vx = 0.0f;
                    d->vz = 0.0f;
                    d->vh = 0.0f;
                    d->landed = true;
                    d->melt_age = 0.0f;
                }
            }
            if (d->age - d->delay > 1.00f) {
                d->h = 0.0f;
                d->landed = true;
                d->melt_age = 0.0f;
            }
        } else {
            d->melt_age += ctx->dt;
            if (d->melt_age >= d->melt_life) {
                d->active = false;
            }
        }
    }
}

bool bfx_ice_render_particle(const SimParticle *pt, float px, float py,
                             float u, int tick, bool big, nshvc_particle *out)
{
    /* Slow-drifting 16-bit ice speck / snowflake fluttering across chilled arena terrain. */
    float r = 1.0f, g = 1.0f, b = 1.0f;
    float a = pt->alpha;
    float pw = 1.0f, ph = 1.0f;
    float fade_in = ls_clampf(u / 0.14f, 0.0f, 1.0f);
    bool glint = ((tick + pt->variant * 2) % 5) == 0;
    if (u < 0.72f) {
        if (glint) {
            r = 1.00f; g = 1.00f; b = 1.00f;
            a *= 0.92f * fade_in;
            if (big && u < 0.50f) { pw = 2.0f; ph = 1.0f; }
        } else {
            r = 0.74f; g = 0.95f; b = 1.00f;
            a *= 0.74f * fade_in;
        }
    } else {
        if ((tick & 1) != 0) return false;
        r = 0.44f; g = 0.80f; b = 0.98f;
        a *= 0.52f;
    }
    bfx_fill_pixel_particle(out, px, py, pw, ph, r, g, b, a,
                            glint ? 0.55f : 0.25f, pt->layer_mask, 0.0f);
    return true;
}

/* Draws one of four distinct 16-bit broken pieces of ice (airborne or settled on floor)
   with crisp solid pixels (zero heavy checkerboard dithering). Shrinks and melts cleanly. */
static void emit_ice_piece(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                           float x, float y, float scale, float fade,
                           float flash, int variant, bool flip,
                           uint8_t layer_mask, bool draw_shadow)
{
    if (fade <= 0.04f || scale < 0.28f) {
        return;
    }
    float px = floorf(x);
    float py = floorf(y);
    float dir = flip ? -1.0f : 1.0f;

    /* Late melt stage: shrinks cleanly down to a small translucent melting ice chip. */
    if (scale < 0.56f) {
        bfx_emit_px(out, out_count, max_count,
                    px, py, 2.0f, 1.0f,
                    0.78f, 0.92f, 1.00f, 0.78f * fade, 0.16f, layer_mask, false);
        bfx_emit_px(out, out_count, max_count,
                    px + (flip ? 1.0f : 0.0f), py - 1.0f, 1.0f, 1.0f,
                    0.98f, 0.99f, 1.00f, 0.86f * fade, 0.28f, layer_mask, false);
        return;
    }

    switch (variant & 3) {
    case 0: {
        /* Variant 0: Broken angled shard lying on its side (~5x3px). */
        float w = (scale >= 0.85f) ? 4.0f : 3.0f;
        if (draw_shadow) {
            bfx_emit_px(out, out_count, max_count,
                        px - 1.0f, py + 1.0f, w + 1.0f, 1.0f,
                        0.14f, 0.26f, 0.56f, 0.62f * fade, 0.0f, layer_mask, false);
        }
        bfx_emit_px(out, out_count, max_count,
                    px + (flip ? -1.0f : 0.0f), py, w, 1.0f,
                    0.48f + 0.20f * flash, 0.70f + 0.18f * flash, 0.98f,
                    0.92f * fade, 0.12f, layer_mask, false);
        bfx_emit_px(out, out_count, max_count,
                    px + (flip ? 0.0f : -1.0f), py - 1.0f, w - 1.0f, 1.0f,
                    0.84f + 0.12f * flash, 0.94f + 0.06f * flash, 1.00f,
                    0.95f * fade, 0.24f + 0.16f * flash, layer_mask, false);
        bfx_emit_px(out, out_count, max_count,
                    px + (flip ? 1.0f : -1.0f), py - 2.0f, 2.0f, 1.0f,
                    1.00f, 1.00f, 1.00f,
                    0.98f * fade, 0.42f + 0.18f * flash, layer_mask, false);
        break;
    }
    case 1: {
        /* Variant 1: Chunky broken ice cube/block (~4x3px). */
        float bw = (scale >= 0.80f) ? 4.0f : 3.0f;
        float bh = (scale >= 0.85f) ? 3.0f : 2.0f;
        if (draw_shadow) {
            bfx_emit_px(out, out_count, max_count,
                        px - 1.0f, py + 1.0f, bw + 1.0f, 1.0f,
                        0.14f, 0.26f, 0.56f, 0.64f * fade, 0.0f, layer_mask, false);
        }
        bfx_emit_px(out, out_count, max_count,
                    px - 1.0f, py - (bh - 1.0f), bw, bh,
                    0.50f + 0.20f * flash, 0.72f + 0.18f * flash, 0.98f,
                    0.92f * fade, 0.12f, layer_mask, false);
        bfx_emit_px(out, out_count, max_count,
                    px + (flip ? 0.0f : -1.0f), py - (bh - 1.0f), bw - 1.0f, bh - 1.0f,
                    0.84f + 0.12f * flash, 0.95f + 0.05f * flash, 1.00f,
                    0.95f * fade, 0.24f, layer_mask, false);
        bfx_emit_px(out, out_count, max_count,
                    px + (flip ? 0.0f : -1.0f), py - (bh - 1.0f), 2.0f, 1.0f,
                    1.00f, 1.00f, 1.00f,
                    0.98f * fade, 0.44f + 0.18f * flash, layer_mask, false);
        break;
    }
    case 2: {
        /* Variant 2: Small chipped ice splinter/pebble (~2x2 or 3x2px). */
        float sw = (scale >= 0.75f) ? 3.0f : 2.0f;
        bfx_emit_px(out, out_count, max_count,
                    px, py, sw, 1.0f,
                    0.48f + 0.20f * flash, 0.72f + 0.18f * flash, 0.98f,
                    0.88f * fade, 0.12f, layer_mask, false);
        bfx_emit_px(out, out_count, max_count,
                    px + (flip ? 1.0f : 0.0f), py - 1.0f, (sw > 2.0f ? 2.0f : 1.0f), 1.0f,
                    0.98f, 0.99f, 1.00f,
                    0.95f * fade, 0.36f + 0.18f * flash, layer_mask, false);
        break;
    }
    default: {
        /* Variant 3: Medium fractured crystal chunk (~5x4px, wide grounded base). */
        float h = (scale >= 0.85f) ? 4.0f : 3.0f;
        if (draw_shadow) {
            bfx_emit_px(out, out_count, max_count,
                        px - 2.0f, py + 1.0f, 5.0f, 1.0f,
                        0.14f, 0.26f, 0.56f, 0.64f * fade, 0.0f, layer_mask, false);
        }
        bfx_emit_px(out, out_count, max_count,
                    px + (flip ? -2.0f : 0.0f), py - (h - 2.0f), 3.0f, h - 1.0f,
                    0.48f + 0.20f * flash, 0.70f + 0.18f * flash, 0.98f,
                    0.92f * fade, 0.12f, layer_mask, false);
        bfx_emit_px(out, out_count, max_count,
                    px - 1.0f, py - (h - 1.0f), 2.0f, h,
                    0.86f + 0.10f * flash, 0.95f + 0.05f * flash, 1.00f,
                    0.95f * fade, 0.24f, layer_mask, false);
        bfx_emit_px(out, out_count, max_count,
                    px - dir, py - (h - 1.0f), 1.0f, h - 1.0f,
                    1.00f, 1.00f, 1.00f,
                    0.98f * fade, 0.42f + 0.20f * flash, layer_mask, false);
        break;
    }
    }
}

/* Draws an organic, bumpy, asymmetric oval white frost patch built from seamless
   contiguous low-dither pixel bands (clean powdery snow-white alpha, zero heavy
   checkerboard screen-door grid, zero watery cyan sheen). */
static void emit_asymmetric_frost_oval(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                                       float cx, float cy, float rx, float ry, u32 seed,
                                       float core_fade, float rim_fade, float flash,
                                       int rows)
{
    if (core_fade <= 0.04f || rx < 3.0f || ry < 1.5f) {
        return;
    }
    if (rows < 3) rows = 3;
    if (rows > 8) rows = 8;

    /* Shrink slightly inward as the frost patch melts away. */
    float melt_shrink = 0.72f + 0.28f * ls_clampf(core_fade, 0.0f, 1.0f);
    rx *= melt_shrink;
    ry *= (0.78f + 0.22f * ls_clampf(core_fade, 0.0f, 1.0f));

    float skew_x = (bfx_hash01(seed, 201u) - 0.5f) * 0.62f;
    float lobe_l = 0.80f + bfx_hash01(seed, 202u) * 0.42f;
    float lobe_r = 0.80f + bfx_hash01(seed, 203u) * 0.42f;

    int y_top = (int)floorf(cy - ry + 0.5f);
    int y_bot = (int)floorf(cy + ry + 0.5f);
    if (y_bot < y_top + rows) {
        y_bot = y_top + rows;
    }

    for (int r = 0; r < rows; r++) {
        int ry0 = y_top + (r * (y_bot - y_top)) / rows;
        int ry1 = y_top + ((r + 1) * (y_bot - y_top)) / rows;
        if (ry1 <= ry0) {
            continue;
        }
        float row_h = (float)(ry1 - ry0);
        float t = ((float)r + 0.5f) / (float)rows * 2.0f - 1.0f;
        bool is_edge = (r == 0 || r == rows - 1);
        float row_fade = is_edge ? rim_fade : core_fade;
        if (row_fade <= 0.04f) {
            continue;
        }

        float oval_k = sqrtf(fmaxf(0.14f, 1.0f - t * t * 0.90f));
        float jit_l = (bfx_hash01(seed, 210u + (u32)r) - 0.5f) * 0.26f;
        float jit_r = (bfx_hash01(seed, 230u + (u32)r) - 0.5f) * 0.26f;
        float x_shift = t * skew_x * rx;
        float left_ext  = rx * oval_k * fmaxf(0.40f, lobe_l + jit_l);
        float right_ext = rx * oval_k * fmaxf(0.40f, lobe_r + jit_r);

        float x0 = floorf(cx + x_shift - left_ext + 0.5f);
        float x1 = floorf(cx + x_shift + right_ext + 0.5f);
        float w  = x1 - x0;
        if (w < 3.0f) w = 3.0f;
        float py = (float)ry0;

        /* Subtle cool ice-periwinkle rim along the very bottom edge (clean alpha, no dither). */
        if (r == rows - 1) {
            bfx_emit_floor_px(out, out_count, max_count,
                              x0 + 1.0f, (float)ry1, fmaxf(2.0f, w - 2.0f), 1.0f,
                              0.58f + 0.16f * flash, 0.78f + 0.14f * flash, 1.00f,
                              0.28f * row_fade, 0.12f, false);
        }

        /* Crisp chilly snow-white frost blanket (smooth non-dithered alpha). */
        float alpha = (is_edge ? (ICE_FROST_ALPHA * 0.60f) : ICE_FROST_ALPHA) * row_fade;
        bfx_emit_floor_px(out, out_count, max_count,
                          x0, py, w, row_h,
                          0.88f + 0.12f * flash, 0.96f + 0.04f * flash, 1.00f,
                          alpha, 0.28f + 0.18f * flash, false);
    }

    /* Inner asymmetric bright snow-white frost core off-center inside the oval patch. */
    if (core_fade > 0.10f && rx >= 5.5f) {
        float icx = cx + (bfx_hash01(seed, 250u) - 0.5f) * (rx * 0.36f);
        float icy = cy + (bfx_hash01(seed, 251u) - 0.5f) * (ry * 0.30f);
        float iw1 = floorf(rx * (0.64f + bfx_hash01(seed, 252u) * 0.24f));
        float iw2 = floorf(iw1 * 0.62f);
        if (iw1 < 3.0f) iw1 = 3.0f;
        if (iw2 < 2.0f) iw2 = 2.0f;
        float off2 = floorf((bfx_hash01(seed, 253u) - 0.5f) * 3.0f);
        float ih = (ry >= 4.5f) ? 2.0f : 1.0f;

        bfx_emit_floor_px(out, out_count, max_count,
                          floorf(icx - 0.5f * iw1), floorf(icy), iw1, ih,
                          0.94f, 0.98f, 1.00f,
                          0.42f * core_fade, 0.32f + 0.18f * flash, false);
        bfx_emit_floor_px(out, out_count, max_count,
                          floorf(icx - 0.5f * iw2) + off2, floorf(icy) - 1.0f, iw2, 1.0f,
                          1.00f, 1.00f, 1.00f,
                          0.56f * core_fade, 0.36f + 0.16f * flash, false);
    }
}

void bfx_ice_emit_residue(const BattleGroundResidue *res, int primary_count,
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

    float cx = floorf(res->x - (float)shake_x + 0.5f);
    float cy = floorf(res->y - (float)shake_y + 0.5f);
    float grow = ls_clampf(eff_age / 0.16f, 0.38f, 1.0f);
    float rx = res->rx * grow;
    float ry = res->ry * grow;
    bool sat = res->satellite;
    bool crowded = (primary_count >= 4);

    float flash = ls_clampf(1.0f - eff_age / 0.18f, 0.0f, 1.0f);
    float core_fade = 1.0f - ls_clampf((u15 - (sat ? 0.48f : 0.58f)) / 0.42f, 0.0f, 1.0f);
    float rim_fade  = 1.0f - ls_clampf((u15 - (sat ? 0.32f : 0.40f)) / 0.44f, 0.0f, 1.0f);

    if (sat) {
        emit_asymmetric_frost_oval(out, out_count, max_count,
                                   cx, cy, ls_clampf(rx * 0.98f, 6.0f, 12.0f),
                                   ls_clampf(ry * 0.92f, 2.8f, 5.0f),
                                   res->seed, core_fade, rim_fade, flash, 5);

        if (eff_age >= 0.04f && u15 < 0.88f) {
            float p_grow = ls_clampf((eff_age - 0.04f) / 0.07f, 0.45f, 1.0f);
            float melt_u = ls_clampf((u15 - 0.46f) / 0.42f, 0.0f, 1.0f);
            float p_fade = 1.0f - melt_u;
            float p_scale = (0.80f + bfx_hash01(res->seed, 22u) * 0.24f) * p_grow * (1.0f - 0.55f * melt_u);
            int base_var = (int)(res->seed % 4u);

            float ox0 = (bfx_hash01(res->seed, 20u) - 0.5f) * (rx * 0.85f);
            float oy0 = (bfx_hash01(res->seed, 21u) - 0.5f) * (ry * 0.70f);
            emit_ice_piece(out, out_count, max_count,
                           cx + ox0, cy + oy0, p_scale, p_fade, flash,
                           (base_var == 2) ? 0 : base_var, ((res->seed & 1u) != 0),
                           BFX_FLOOR_MASK, true);
        }
        return;
    }

    /* Primary under-target asymmetric oval frost blanket + secondary offset lobe. */
    emit_asymmetric_frost_oval(out, out_count, max_count,
                               cx, cy, ls_clampf(rx * 1.15f, 10.0f, 22.0f),
                               ls_clampf(ry * 1.05f, 4.5f, 8.5f),
                               res->seed, core_fade, rim_fade, flash, 7);

    if (!crowded && rim_fade > 0.06f) {
        float lx = cx + ((res->seed & 1u) ? 1.0f : -1.0f) * (rx * 0.52f);
        float ly = cy + (((res->seed & 2u) ? 1.0f : -1.0f) * (ry * 0.35f));
        emit_asymmetric_frost_oval(out, out_count, max_count,
                                   lx, ly, ls_clampf(rx * 0.62f, 5.5f, 12.0f),
                                   ls_clampf(ry * 0.56f, 2.5f, 4.8f),
                                   res->seed ^ 0x4A7C15E3u,
                                   core_fade * 0.85f, rim_fade * 0.85f, flash, 4);
    }

    /* Crisp 1x1 pure-white crystalline ice glint at 15 FPS. */
    if (!crowded && eff_age < 1.35f) {
        if (((tick + (int)(res->seed & 3u)) % 5) == 0) {
            float gx = (bfx_hash01(res->seed, 72u) - 0.5f) * (rx * 1.45f);
            float gy = (bfx_hash01(res->seed, 76u) - 0.5f) * (ry * 1.20f);
            bfx_emit_floor_px(out, out_count, max_count,
                              cx + gx, cy + gy, 1.0f, 1.0f,
                              1.00f, 1.00f, 1.00f, 0.96f, 0.65f, false);
        }
    }
}

void bfx_ice_emit_bg_frost(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                           int shake_x, int shake_y)
{
    if (!g_bg_frost.active) {
        return;
    }
    const BattleBgFrost *bg = &g_bg_frost;
    int tick = 0;
    float u15 = lp_tick15_frac(bg->age, bg->life, &tick);
    if (u15 >= 0.99f) {
        return;
    }

    float grow = ls_clampf(bg->age / 0.16f, 0.45f, 1.0f);
    float flash = ls_clampf(1.0f - bg->age / 0.22f, 0.0f, 1.0f);
    float core_fade = 1.0f - ls_clampf((u15 - 0.46f) / 0.52f, 0.0f, 1.0f);
    float rim_fade  = 1.0f - ls_clampf((u15 - 0.34f) / 0.54f, 0.0f, 1.0f);
    if (core_fade <= 0.04f) {
        return;
    }

    float cx = floorf(bg->cx - (float)shake_x + 0.5f);
    float cy = floorf(bg->cy - (float)shake_y + 0.5f);
    float rx = bg->rx * grow;
    float ry = bg->ry * grow;

    float arena_x0 = (float)view.margin + 8.0f - (float)shake_x;
    float arena_x1 = (float)view.margin + (float)SCREEN_WIDTH - 10.0f - (float)shake_x;
    float arena_y0 = (float)picture_rows_above() + 20.0f - (float)shake_y;
    float arena_y1 = (float)picture_rows_above() + 132.0f - (float)shake_y;

    int patches = bg->wide ? 7 : 4;
    static const float cl_dx[7] = { -0.78f, -0.22f,  0.34f,  0.82f, -0.62f,  0.70f,  0.46f };
    static const float cl_dy[7] = { -0.82f, -0.86f, -0.74f, -0.60f, -0.20f, -0.18f,  0.56f };

    for (int i = 0; i < patches; i++) {
        float delay = 0.02f + (float)i * 0.016f;
        if (bg->age < delay) {
            continue;
        }
        float jx = (bfx_hash01(bg->seed, 10u + (u32)i) - 0.5f) * 14.0f;
        float jy = (bfx_hash01(bg->seed, 30u + (u32)i) - 0.5f) * 10.0f;
        float lx = floorf(ls_clampf(cx + cl_dx[i] * rx * 0.94f + jx, arena_x0 + 8.0f, arena_x1 - 12.0f));
        float ly = floorf(ls_clampf(cy + cl_dy[i] * ry * 0.92f + jy, arena_y0 + 2.0f, arena_y1 - 8.0f));

        u32 pseed = bg->seed ^ ((u32)(i + 1) * 0x9E3779B9u);
        float prx = 5.5f + bfx_hash01(pseed, 1u) * 4.2f;
        float pry = 1.8f + bfx_hash01(pseed, 2u) * 0.9f;

        emit_asymmetric_frost_oval(out, out_count, max_count,
                                   lx, ly, prx, pry, pseed,
                                   core_fade * 0.90f, rim_fade * 0.85f,
                                   flash, 4);

        if ((i & 1) == 0 && u15 < 0.80f) {
            float chip_x = lx + (bfx_hash01(pseed, 4u) - 0.5f) * (prx * 1.1f);
            float chip_y = ly + (bfx_hash01(pseed, 5u) - 0.5f) * (pry * 0.8f);
            emit_ice_piece(out, out_count, max_count,
                           chip_x, chip_y, 0.72f * (0.55f + 0.45f * core_fade),
                           core_fade * 0.90f, flash, 2, (i & 2) != 0,
                           BFX_FLOOR_MASK, false);
        }

        if (bg->age < 1.35f && ((tick + i * 2) % 5) == 0) {
            bfx_emit_floor_px(out, out_count, max_count,
                              lx, ly, 1.0f, 1.0f,
                              1.00f, 1.00f, 1.00f,
                              0.96f * core_fade, 0.65f, false);
        }
    }
}

void bfx_ice_emit_debris_and_sprites(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                                     int shake_x, int shake_y)
{
    /* 1. Broken ice pieces (falling over sprites while airborne, melting on floor when landed). */
    float ns = ICE_NS_PROJ;
    float floor_y_min = (float)picture_rows_above() + 26.0f;
    float floor_y_max = (float)picture_rows_above() + 142.0f;

    for (int i = 0; i < BATTLE_ICE_DEBRIS_MAX; i++) {
        const BattleIceDebris *d = &g_ice_debris[i];
        if (!d->active || d->age < d->delay) {
            continue;
        }
        float eff_age = d->age - d->delay;
        float ground_y = ls_clampf(d->foot_y + d->gz * ns, floor_y_min, floor_y_max);
        float px = floorf(d->gx - (float)shake_x + 0.5f);
        float gy = floorf(ground_y - (float)shake_y + 0.5f);
        float py = floorf(ground_y - d->h - (float)shake_y + 0.5f);
        float flash = ls_clampf(1.0f - eff_age / 0.12f, 0.0f, 1.0f);

        if (!d->landed) {
            float sh_fade = ls_clampf(1.0f - d->h / 42.0f, 0.24f, 0.85f);
            float sh_w = (d->scale >= 0.85f && d->h < 14.0f) ? 3.0f : 2.0f;
            bfx_emit_floor_px(out, out_count, max_count,
                              px - 1.0f, gy + 1.0f, sh_w, 1.0f,
                              0.12f, 0.22f, 0.48f, 0.52f * sh_fade, 0.0f, false);

            uint8_t air_mask = (d->gz < -1.5f) ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL;
            emit_ice_piece(out, out_count, max_count,
                           px, py, d->scale, 1.0f, flash,
                           d->variant, d->flip, air_mask, false);
        } else {
            int tick = 0;
            float u = lp_tick15_frac(d->melt_age, d->melt_life, &tick);
            if (u >= 0.99f) {
                continue;
            }
            float melt_u = ls_clampf((u - 0.52f) / 0.48f, 0.0f, 1.0f);
            float fade = 1.0f - melt_u;
            float sc = d->scale * (1.0f - 0.60f * melt_u);
            emit_ice_piece(out, out_count, max_count,
                           px, gy, sc, fade, 0.0f,
                           d->variant, d->flip, BFX_FLOOR_MASK, (melt_u < 0.65f));
            if (u < 0.65f && ((tick + (int)(d->seed & 7u)) % 7) == 0) {
                bfx_emit_floor_px(out, out_count, max_count,
                                  px, gy - 1.0f, 1.0f, 1.0f,
                                  1.00f, 1.00f, 1.00f, 0.95f * fade, 0.60f, false);
            }
        }
    }

    /* 2. Silhouette-masked ice & frost coatings on struck sprites. */
    for (int f = 0; f < FIGHTERS; f++) {
        const BattleSpriteFrost *sf = &g_sprite_frost[f];
        if (!sf->active) {
            continue;
        }
        int tick = 0;
        float u15 = lp_tick15_frac(sf->age, sf->life, &tick);
        if (u15 >= 0.99f) {
            continue;
        }
        float bx = 0.0f, by = 0.0f, w = 0.0f, h = 0.0f;
        if (!bfx_fighter_pic_bounds((uint8_t)f, &bx, &by, &w, &h) || w < 2.0f || h < 2.0f) {
            continue;
        }

        int sdx = bfx_ice_sprite_shake_dx((uint8_t)f);
        float x0 = bx + (float)(sdx - shake_x);
        float y0 = by - (float)shake_y;

        if (sf->encased && !sf->shattered) {
            float flash = ls_clampf(1.0f - sf->age / 0.14f, 0.0f, 1.0f);
            float crack_flash = (sf->age >= 0.17f) ? ls_clampf((sf->age - 0.17f) / 0.07f, 0.0f, 1.0f) : 0.0f;

            bfx_emit_px(out, out_count, max_count,
                        x0, y0, w, h,
                        0.86f, 0.95f, 1.00f,
                        0.34f + 0.14f * flash + 0.12f * crack_flash,
                        0.24f + 0.22f * crack_flash,
                        NSHVC_LIGHT_SPRITES, false);

            float cap_h = ls_clampf(floorf(h * 0.34f + 0.5f), 3.0f, h);
            bfx_emit_px(out, out_count, max_count,
                        x0, y0, w, cap_h,
                        0.97f, 0.99f, 1.00f,
                        0.48f + 0.14f * flash,
                        0.30f + 0.20f * crack_flash,
                        NSHVC_LIGHT_SPRITES, false);

            int chunks = (w >= 34.0f) ? 5 : 3;
            for (int c = 0; c < chunks; c++) {
                float cx = x0 + (0.18f + bfx_hash01(sf->seed, 500u + (u32)c) * 0.64f) * w;
                float cy = y0 + (0.18f + bfx_hash01(sf->seed, 520u + (u32)c) * 0.58f) * h;
                emit_ice_piece(out, out_count, max_count,
                               cx, cy, (c == 0) ? 0.92f : 0.78f,
                               0.96f, flash + 0.5f * crack_flash,
                               c & 3, (c & 1) != 0,
                               NSHVC_LIGHT_SPRITES, false);
            }
        } else {
            float drop_t = ICE_SHAKE_SEC - 0.03f;
            float rem_age = sf->encased ? (sf->age - drop_t) : sf->age;
            float rem_life = sf->encased ? 0.65f : sf->life;
            float fade = 1.0f - ls_clampf(rem_age / rem_life, 0.0f, 1.0f);
            float s = sf->strength * fade;
            if (s <= 0.03f) {
                continue;
            }
            bfx_emit_px(out, out_count, max_count,
                        x0, y0, w, h,
                        0.90f, 0.97f, 1.00f,
                        (sf->encased ? 0.26f : 0.24f) * s,
                        0.20f,
                        NSHVC_LIGHT_SPRITES, false);
            float cap_h = ls_clampf(floorf(h * 0.30f + 0.5f), 2.0f, h);
            bfx_emit_px(out, out_count, max_count,
                        x0, y0, w, cap_h,
                        0.98f, 1.00f, 1.00f,
                        (sf->encased ? 0.34f : 0.30f) * s,
                        0.26f,
                        NSHVC_LIGHT_SPRITES, false);
        }
    }
}
