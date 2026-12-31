/*
 * particles_battle.c: 16-bit SNES-authentic pixel-art combat & tech particles.
 *
 * Emits crisp integer-snapped NSHVC_PARTICLE_PIXEL (1x1, 2x1, 1x2, 2x2) effects
 * with 15 FPS stepped palette ramps per element (Fire, Lightning, Ice, Shadow,
 * Heal, Physical Tech, Physical Hit). Scales density and flair smoothly by
 * action tier so low-MP starter techs stay subtle while high-MP and Dual/Triple
 * techs gain richer sparkle without cluttering sprites or damage numbers.
 *
 * Keeps no gameplay state (excluded from state/run-ahead in CMakeLists.txt).
 */
#include <math.h>
#include <stddef.h>
#include <string.h>

#include "battle/fighters.h"
#define EFFECT_NONE BTLGFX_EFFECT_NONE
#include "btlgfx/btlgfx_figures.h"
#include "btlgfx/btlgfx_screen.h"
#undef EFFECT_NONE
#include "lighting/lighting_particles.h"
#include "lighting/particles_internal.h"
#include "video/picture.h"
#include "video/view.h"

enum {
    BFX_SUB_SPARK            = 0,
    BFX_SUB_MOTE             = 1,
    BFX_SUB_AURA_TWINKLE     = 2,
    BFX_SUB_AURA_ORBIT       = 3,
    BFX_SUB_AURA_GROUND_MIST = 4,
    BFX_SUB_AURA_PULSE_RING  = 5,
    BFX_SUB_AURA_PULSE_RAY   = 6,
    BFX_SUB_DUST_PUFF        = 7,
    BFX_SUB_FROST_FLAKE      = 8,
    BFX_SUB_FIRE_EMBER       = 9,
    BFX_SUB_FIRE_SMOKE       = 10,
    BFX_SUB_LIGHTNING_SPARK  = 11,
    BFX_SUB_LIGHTNING_EMBER  = 12,
    BFX_SUB_WATER_DROPLET    = 13,
    BFX_SUB_SHADOW_WISP      = 14,
    BFX_SUB_SHADOW_MOTE      = 15
};

static const uint8_t BFX_FLOOR_MASK =
    (uint8_t)(NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP);

static void bfx_init_particle(SimParticle *pt, const BattleFxBurst *b,
                              uint8_t sub_type, float tier, float ang, float rad)
{
    pt->screen_space = true;
    pt->emitter_idx = -1;
    pt->kind = PARTICLE_KIND_BATTLE;
    pt->shape = NSHVC_PARTICLE_PIXEL;
    pt->variant = (uint8_t)(lp_rand01() < 0.5f ? 0 : 1);
    pt->phase = lp_rand_range(0.0f, 6.2831853f);
    pt->x = b->x + cosf(ang) * rad;
    pt->y = b->y + sinf(ang) * rad;
    pt->spawn_x = pt->x;
    pt->spawn_y = pt->y;
    pt->u.battle.elem = b->elem;
    pt->u.battle.sub_type = sub_type;

    /* On impact frames (when damage digits bounce over the target), keep trailing motes
       underneath sprites and push brief front sparks outward so digits stay 100% legible. */
    if (b->impact) {
        pt->layer_mask = (sub_type == BFX_SUB_MOTE) ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL;
    } else {
        pt->layer_mask = (sub_type == BFX_SUB_MOTE && lp_rand01() < 0.55f)
                       ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL;
    }

    float sp = 28.0f;
    float tier_sp = 0.85f + 0.35f * tier;

    switch (b->elem) {
    case BATTLE_FX_FIRE:
        if (sub_type == BFX_SUB_SPARK) {
            sp = lp_rand_range(26.0f, 62.0f) * tier_sp * (b->impact ? 1.18f : 0.82f);
            pt->vx = cosf(ang) * sp;
            pt->vy = sinf(ang) * sp - lp_rand_range(8.0f, 20.0f);
            pt->life = lp_rand_range(0.22f, 0.44f);
            pt->size = (tier >= 0.45f && lp_rand01() < (b->impact ? 0.45f : 0.25f)) ? 2.0f : 1.0f;
            pt->u.battle.ay = -26.0f;
            pt->u.battle.drag = 2.4f;
            pt->u.battle.swirl_amp = 7.0f;
            pt->u.battle.swirl_omega = lp_rand_range(5.0f, 8.5f);
        } else {
            sp = lp_rand_range(10.0f, 28.0f) * tier_sp;
            pt->vx = cosf(ang) * sp;
            pt->vy = -lp_rand_range(14.0f, 30.0f);
            pt->life = lp_rand_range(0.32f, 0.62f);
            pt->size = 1.0f;
            pt->u.battle.ay = -18.0f;
            pt->u.battle.drag = 1.6f;
            pt->u.battle.swirl_amp = 10.0f;
            pt->u.battle.swirl_omega = lp_rand_range(4.0f, 7.0f);
        }
        pt->alpha = 0.96f;
        break;

    case BATTLE_FX_LIGHTNING:
        /* Fast, razor-sharp 2x1 / 1x2 snap ticks with heavy drag so sparks freeze crisp. */
        sp = lp_rand_range(44.0f, 96.0f) * tier_sp * (b->impact ? 1.15f : 0.85f);
        pt->vx = cosf(ang) * sp;
        pt->vy = sinf(ang) * sp;
        pt->life = lp_rand_range(0.12f, 0.26f);
        pt->size = (sub_type == BFX_SUB_SPARK) ? 2.0f : 1.0f;
        pt->u.battle.ay = 6.0f;
        pt->u.battle.drag = 5.6f;
        pt->u.battle.swirl_amp = 0.0f;
        pt->alpha = 1.00f;
        break;

    case BATTLE_FX_ICE:
        /* Crisp frost crystal glints fluttering outward and gently settling downward. */
        sp = lp_rand_range(16.0f, 44.0f) * tier_sp * (b->impact ? 1.15f : 0.78f);
        pt->vx = cosf(ang) * sp;
        pt->vy = sinf(ang) * sp - lp_rand_range(2.0f, 10.0f);
        pt->life = lp_rand_range(0.28f, 0.56f);
        pt->size = (sub_type == BFX_SUB_SPARK && tier >= 0.40f && lp_rand01() < 0.40f) ? 2.0f : 1.0f;
        pt->u.battle.ay = 16.0f;
        pt->u.battle.drag = 3.0f;
        pt->u.battle.swirl_amp = 5.0f;
        pt->u.battle.swirl_omega = lp_rand_range(3.5f, 6.0f);
        pt->alpha = 0.96f;
        break;

    case BATTLE_FX_SHADOW:
        /* Arcane violet-indigo motes curling gently upward around the spell focal point. */
        sp = lp_rand_range(18.0f, 48.0f) * tier_sp * (b->impact ? 1.10f : 0.75f);
        pt->vx = cosf(ang) * sp;
        pt->vy = sinf(ang) * sp - lp_rand_range(4.0f, 14.0f);
        pt->life = lp_rand_range(0.28f, 0.54f);
        pt->size = (sub_type == BFX_SUB_SPARK && tier >= 0.45f && lp_rand01() < 0.35f) ? 2.0f : 1.0f;
        pt->u.battle.ay = -10.0f;
        pt->u.battle.drag = 2.6f;
        pt->u.battle.swirl_amp = 11.0f;
        pt->u.battle.swirl_omega = lp_rand_range(5.0f, 8.0f);
        pt->alpha = 0.94f;
        break;

    case BATTLE_FX_HEAL:
        /* Serene rising 1x1 emerald & warm-gold sparkles. */
        sp = lp_rand_range(6.0f, 18.0f);
        pt->vx = cosf(ang) * sp;
        pt->vy = -lp_rand_range(16.0f, 34.0f);
        pt->life = lp_rand_range(0.38f, 0.72f);
        pt->size = 1.0f;
        pt->u.battle.ay = -14.0f;
        pt->u.battle.drag = 1.2f;
        pt->u.battle.swirl_amp = 6.0f;
        pt->u.battle.swirl_omega = lp_rand_range(3.0f, 5.5f);
        pt->alpha = 0.94f;
        break;

    case BATTLE_FX_PHYS_TECH:
        /* Crisp blade-glint steel & warm-gold sparks. */
        sp = lp_rand_range(34.0f, b->critical ? 88.0f : 70.0f) * tier_sp * (b->impact ? 1.15f : 0.85f);
        pt->vx = cosf(ang) * sp;
        pt->vy = sinf(ang) * sp - (b->impact ? 4.0f : 0.0f);
        pt->life = lp_rand_range(0.13f, b->critical ? 0.30f : 0.26f);
        pt->size = (sub_type == BFX_SUB_SPARK && (b->critical || tier >= 0.48f)) ? 2.0f : 1.0f;
        pt->u.battle.ay = 24.0f;
        pt->u.battle.drag = 4.6f;
        pt->u.battle.swirl_amp = 0.0f;
        pt->alpha = 0.96f;
        break;

    case BATTLE_FX_PHYS_HIT:
    default:
        /* Directional razor-crisp steel-white / gold impact sparks with unmistakable crit punch. */
        if (b->critical && sub_type == BFX_SUB_MOTE) {
            /* Brief golden diamond glint right near the strike point on critical hits. */
            sp = lp_rand_range(12.0f, 28.0f);
            pt->vx = cosf(ang) * sp;
            pt->vy = sinf(ang) * sp - 6.0f;
            pt->life = lp_rand_range(0.14f, 0.24f);
            pt->size = 2.0f;
            pt->variant = 1; /* gold crit glint marker */
            pt->u.battle.ay = 10.0f;
            pt->u.battle.drag = 5.2f;
            pt->u.battle.swirl_amp = 0.0f;
            pt->alpha = 1.00f;
        } else {
            sp = lp_rand_range(b->critical ? 46.0f : 34.0f, b->critical ? 102.0f : 68.0f);
            pt->vx = cosf(ang) * sp;
            pt->vy = sinf(ang) * sp - (b->critical ? 10.0f : 5.0f);
            pt->life = lp_rand_range(b->critical ? 0.16f : 0.11f, b->critical ? 0.31f : 0.21f);
            pt->size = (b->critical || (sub_type == BFX_SUB_SPARK && lp_rand01() < 0.45f)) ? 2.0f : 1.0f;
            pt->variant = b->critical ? 1 : 0;
            pt->u.battle.ay = 30.0f;
            pt->u.battle.drag = b->critical ? 4.8f : 5.4f;
            pt->u.battle.swirl_amp = 0.0f;
            pt->alpha = 0.98f;
        }
        break;
    }
}

void lighting_particles_battle_burst(const BattleFxBurst *burst)
{
    if (burst == NULL || burst->elem == BATTLE_FX_NONE) {
        return;
    }

    float tier = ls_clampf(burst->tier, 0.0f, 1.0f);
    int count = burst->count;
    if (count <= 0) {
        if (burst->impact) {
            if (burst->elem == BATTLE_FX_PHYS_HIT) {
                count = burst->critical ? 11 : 6;
            } else if (burst->elem == BATTLE_FX_HEAL) {
                count = 5 + (int)(tier * 6.0f + 0.5f);
            } else {
                count = 6 + (int)(tier * 10.0f + 0.5f);
            }
        } else {
            count = 1 + (tier >= 0.60f ? 1 : 0);
        }
    }
    if (count > 18) {
        count = 18;
    }

    float base_spread = burst->spread > 0.0f
                      ? burst->spread
                      : (burst->impact ? (burst->directional ? 3.5f : (6.0f + 4.0f * tier))
                                       : (4.0f + 3.0f * tier));
    float base_ang = burst->directional ? atan2f(burst->dir_y, burst->dir_x) : 0.0f;
    int recoil_n = (burst->directional && burst->impact && count >= 5)
                 ? (burst->critical ? 2 : 1) : 0;
    int fwd_n = count - recoil_n;

    for (int i = 0; i < count; i++) {
        SimParticle *pt = lp_alloc();
        uint8_t sub;
        if (burst->elem == BATTLE_FX_PHYS_HIT && burst->critical && i < 2) {
            sub = BFX_SUB_MOTE; /* crisp golden 2x2 diamond crit glint */
        } else if (burst->impact && (i % 3 == 2) && burst->elem != BATTLE_FX_PHYS_HIT) {
            sub = BFX_SUB_MOTE;
        } else if (!burst->impact && lp_rand01() < 0.35f) {
            sub = BFX_SUB_MOTE;
        } else {
            sub = BFX_SUB_SPARK;
        }

        float ang;
        if (burst->directional && burst->impact) {
            if (i < fwd_n) {
                /* Tight directional spray cone away from attacker through the target. */
                float half_cone = burst->critical ? 0.98f : 0.80f; /* ~56 deg crit / ~46 deg normal */
                float u = (fwd_n > 1) ? ((float)i / (float)(fwd_n - 1) - 0.5f) : 0.0f;
                ang = base_ang + u * 2.0f * half_cone + lp_rand_range(-0.18f, 0.18f);
            } else {
                /* High-angle steel clash recoil sparks off the blade edge. */
                float sign = ((i - fwd_n) & 1) == 0 ? 1.0f : -1.0f;
                ang = base_ang + sign * lp_rand_range(1.65f, 2.25f);
            }
        } else if (burst->impact) {
            /* Even angular spacing with slight jitter avoids clumpy blobs. */
            ang = (6.2831853f * (float)i / (float)count) + lp_rand_range(-0.32f, 0.32f);
        } else {
            ang = lp_rand_range(0.0f, 6.2831853f);
        }

        float rad_min = (burst->impact && !burst->directional) ? 4.0f : 1.0f;
        float rad = rad_min + sqrtf(lp_rand01()) * base_spread;
        bfx_init_particle(pt, burst, sub, tier, ang, rad);
    }
}

static SimParticle *bfx_alloc_aura(uint8_t elem, uint8_t sub_type, uint8_t layer_mask)
{
    SimParticle *pt = lp_alloc();
    pt->screen_space = true;
    pt->emitter_idx = -1;
    pt->kind = PARTICLE_KIND_BATTLE;
    pt->shape = NSHVC_PARTICLE_PIXEL;
    pt->layer_mask = layer_mask;
    pt->variant = (uint8_t)(lp_rand01() < 0.5f ? 0 : 1);
    pt->u.battle.elem = elem;
    pt->u.battle.sub_type = sub_type;
    return pt;
}

void lighting_particles_battle_aura(const BattleCasterAura *aura)
{
    if (aura == NULL || aura->elem == BATTLE_FX_NONE || aura->style == BATTLE_AURA_NONE) {
        return;
    }

    float tier = ls_clampf(aura->tier, 0.0f, 1.0f);

    /* Crisp 2-3 frame release pulse right as the magic launches. */
    if (aura->release) {
        if (aura->style == BATTLE_AURA_PULSE_HALO || aura->style == BATTLE_AURA_COMBO) {
            /* Crisp wider concentric ground shock-ring expanding as the spell launches. */
            int segs = 16;
            float r0 = 5.5f;
            float r1 = 21.0f + 5.0f * tier;
            float fy = aura->foot_y - 1.0f;
            for (int i = 0; i < segs; i++) {
                float ang = (6.2831853f * (float)i / (float)segs);
                SimParticle *pt = bfx_alloc_aura(aura->elem, BFX_SUB_AURA_PULSE_RING, BFX_FLOOR_MASK);
                pt->shape = NSHVC_PARTICLE_SPARK;
                pt->phase = ang;
                pt->x = aura->foot_x + cosf(ang) * r0;
                pt->y = fy + sinf(ang) * (r0 * 0.34f);
                pt->spawn_x = r0;
                pt->spawn_y = r1;
                pt->life = 0.32f;
                pt->size = 1.35f + 0.30f * tier;
                pt->alpha = (aura->style == BATTLE_AURA_COMBO) ? 0.56f : 0.62f;
                pt->u.battle.ax = aura->foot_x;
                pt->u.battle.ay = fy;
                pt->u.battle.drag = 0.34f;       /* perspective y/x ratio */
                pt->u.battle.swirl_amp = 0.0f;
                pt->u.battle.swirl_omega = 0.45f;
            }
            if (aura->style == BATTLE_AURA_PULSE_HALO) {
                return;
            }
            /* BATTLE_AURA_COMBO falls through to add the crisp torso release twinkle too. */
        }
        int n = 4 + (int)(tier * 4.0f + 0.5f);
        for (int i = 0; i < n; i++) {
            float ang = (6.2831853f * (float)i / (float)n) + lp_rand_range(-0.22f, 0.22f);
            float rad = lp_rand_range(3.0f, 6.0f);
            float sp = lp_rand_range(18.0f, 38.0f) * (0.85f + 0.35f * tier);
            SimParticle *pt = bfx_alloc_aura(aura->elem, BFX_SUB_AURA_TWINKLE, NSHVC_LIGHT_ALL);
            pt->x = aura->body_x + cosf(ang) * rad;
            pt->y = aura->body_y + sinf(ang) * rad;
            pt->spawn_x = pt->x;
            pt->spawn_y = pt->y;
            pt->vx = cosf(ang) * sp;
            pt->vy = sinf(ang) * sp;
            pt->life = lp_rand_range(0.14f, 0.24f);
            pt->size = (tier >= 0.45f && (i & 1) == 0) ? 2.0f : 1.0f;
            pt->alpha = 0.95f;
            pt->u.battle.ax = 0.0f;
            pt->u.battle.ay = 0.0f;
            pt->u.battle.drag = 6.0f;
        }
        return;
    }

    switch (aura->style) {
    case BATTLE_AURA_ORBIT: {
        /* 2-3 elemental orbs orbiting on distinct angled 3D planes
           (passing behind and in front of the caster) with crisp pixel wake trails. */
        static const float tilts_2[2] = {  0.62f, -0.62f };
        static const float dirs_2[2]  = {  1.0f,  -1.0f  };
        static const float tilts_3[3] = {  0.68f, -0.68f,  0.06f };
        static const float dirs_3[3]  = {  1.0f,  -1.0f,   1.0f  };

        float rx = 12.0f + 2.4f * tier;
        float ry = 4.4f + 1.0f * tier;
        int orbs = (tier >= 0.45f) ? 3 : 2;
        float base_omega = 4.2f + 1.4f * tier;

        for (int i = 0; i < orbs; i++) {
            float tilt = (orbs == 3) ? tilts_3[i] : tilts_2[i];
            float dir  = (orbs == 3) ? dirs_3[i]  : dirs_2[i];
            float omega = base_omega * dir;
            float ang = aura->phase * omega + (6.2831853f * (float)i / (float)orbs);
            float ct = cosf(tilt), st = sinf(tilt);

            float lx = cosf(ang) * rx;
            float ly = sinf(ang) * ry;
            float hx = aura->body_x + lx * ct - ly * st;
            float hy = aura->body_y + lx * st + ly * ct;

            /* Crisp single 2x2 lead orb gliding along its angled 3D plane */
            SimParticle *head = bfx_alloc_aura(aura->elem, BFX_SUB_AURA_ORBIT,
                                               (sinf(ang) < 0.0f) ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL);
            head->phase = ang;
            head->x = hx;
            head->y = hy;
            head->spawn_x = tilt;
            head->spawn_y = 0.0f;
            head->life = 0.062f;
            head->size = 2.0f;
            head->alpha = 0.98f;
            head->u.battle.ax = aura->body_x;
            head->u.battle.ay = aura->body_y;
            head->u.battle.drag = rx;
            head->u.battle.swirl_amp = ry;
            head->u.battle.swirl_omega = omega;

            /* Dotted 1x1 pixel wake trailing along the same angled plane */
            float tang = ang - dir * 0.16f;
            float tlx = cosf(tang) * rx;
            float tly = sinf(tang) * ry;
            SimParticle *tail = bfx_alloc_aura(aura->elem, BFX_SUB_AURA_ORBIT,
                                               (sinf(tang) < 0.0f) ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL);
            tail->phase = tang;
            tail->x = aura->body_x + tlx * ct - tly * st;
            tail->y = aura->body_y + tlx * st + tly * ct;
            tail->spawn_x = tilt;
            tail->spawn_y = 0.0f;
            tail->life = 0.22f;
            tail->size = 1.0f;
            tail->alpha = 0.86f;
            tail->u.battle.ax = aura->body_x;
            tail->u.battle.ay = aura->body_y;
            tail->u.battle.drag = rx;
            tail->u.battle.swirl_amp = ry;
            tail->u.battle.swirl_omega = omega * 0.15f;
        }
        break;
    }

    case BATTLE_AURA_PULSE_HALO:
    case BATTLE_AURA_COMBO: {
        /* Style 4 / Style 5 ground layer: Radiant concentric pulsing ground ki halo
           with unbroken expanding floor shock-rings, outward ground-sweeping energy
           flares, and soft elliptical center pool. In COMBO mode, stays slightly
           lighter and omits extra floating specks so the multi-plane 3D orbits stay
           crisp and uncluttered around the torso. */
        bool combo = (aura->style == BATTLE_AURA_COMBO);
        float fy = aura->foot_y - 1.0f;
        float aspect = 0.35f;
        float r0 = 4.2f;
        float r1 = (combo ? 14.5f : 15.5f) + 3.8f * tier;
        int segs = combo ? 14 : 16;

        /* 1. Unbroken concentric glowing ring expanding flat across the floor */
        float ang_off = aura->phase * 0.6f;
        for (int i = 0; i < segs; i++) {
            float ang = ang_off + (6.2831853f * (float)i / (float)segs);
            SimParticle *pt = bfx_alloc_aura(aura->elem, BFX_SUB_AURA_PULSE_RING, BFX_FLOOR_MASK);
            pt->shape = NSHVC_PARTICLE_SPARK;
            pt->phase = ang;
            pt->x = aura->foot_x + cosf(ang) * r0;
            pt->y = fy + sinf(ang) * (r0 * aspect);
            pt->spawn_x = r0;
            pt->spawn_y = r1;
            pt->life = 0.42f;
            pt->size = (combo ? 1.10f : 1.15f) + 0.25f * tier;
            pt->alpha = (combo ? 0.40f : 0.46f) + 0.12f * tier;
            pt->u.battle.ax = aura->foot_x;
            pt->u.battle.ay = fy;
            pt->u.battle.drag = aspect;
            pt->u.battle.swirl_amp = 0.0f;
            pt->u.battle.swirl_omega = 0.35f;
        }

        /* 2. Slender radial energy streaks fanning outward along the floor */
        int rays = (combo ? 4 : 5) + (int)(tier * 2.5f + 0.5f);
        for (int i = 0; i < rays; i++) {
            float ang = aura->phase * 1.7f + (6.2831853f * (float)i / (float)rays)
                      + lp_rand_range(-0.22f, 0.22f);
            float sr = lp_rand_range(4.0f, 6.5f);
            float er = lp_rand_range(12.5f, (combo ? 16.5f : 18.0f) + 3.2f * tier);
            SimParticle *ry = bfx_alloc_aura(aura->elem, BFX_SUB_AURA_PULSE_RAY, BFX_FLOOR_MASK);
            ry->shape = NSHVC_PARTICLE_SPARK;
            ry->phase = ang;
            ry->x = aura->foot_x + cosf(ang) * sr;
            ry->y = fy + sinf(ang) * (sr * aspect);
            ry->spawn_x = sr;
            ry->spawn_y = er;
            ry->life = lp_rand_range(0.24f, 0.36f);
            ry->size = lp_rand_range(1.00f, 1.40f) + 0.18f * tier;
            ry->alpha = (combo ? 0.30f : 0.36f) + 0.10f * tier;
            ry->u.battle.ax = aura->foot_x;
            ry->u.battle.ay = fy;
            ry->u.battle.drag = aspect;
            ry->u.battle.swirl_amp = lp_rand_range(0.5f, 1.6f); /* gentle rim lift */
            ry->u.battle.swirl_omega = 0.0f;
        }

        /* 3. Breathing elliptical ground glow pool right beneath the caster's boots */
        for (int i = -1; i <= 1; i++) {
            SimParticle *m = bfx_alloc_aura(aura->elem, BFX_SUB_AURA_GROUND_MIST, BFX_FLOOR_MASK);
            m->shape = NSHVC_PARTICLE_SOFT;
            m->phase = 0.0f;
            m->x = aura->foot_x + (float)i * 4.5f;
            m->y = fy;
            m->spawn_x = 0.16f;
            m->spawn_y = 0.0f;
            m->life = 0.32f;
            m->size = (i == 0 ? 4.2f : 3.0f) + 0.7f * tier;
            m->alpha = (combo ? 0.85f : 1.0f) * ((i == 0 ? 0.22f : 0.16f) + 0.06f * tier);
            m->u.battle.ax = aura->foot_x + (float)i * 4.5f;
            m->u.battle.ay = fy;
            m->u.battle.drag = 0.5f;
            m->u.battle.swirl_amp = 0.2f;
            m->u.battle.swirl_omega = 0.0f;
        }

        /* 4. Delicate 1x1 shimmer specks lifting softly off the floor halo (standalone only) */
        if (!combo) {
            int specks = 2 + (tier >= 0.55f ? 1 : 0);
            for (int i = 0; i < specks; i++) {
                float ang = lp_rand_range(0.0f, 6.2831853f);
                float rad = lp_rand_range(6.5f, 13.0f + 2.5f * tier);
                SimParticle *sp = bfx_alloc_aura(aura->elem, BFX_SUB_AURA_TWINKLE,
                                                 (sinf(ang) < 0.0f) ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL);
                sp->x = aura->foot_x + cosf(ang) * rad;
                sp->y = fy + sinf(ang) * (rad * aspect);
                sp->spawn_x = sp->x;
                sp->spawn_y = sp->y;
                sp->vx = cosf(ang) * lp_rand_range(4.0f, 9.0f);
                sp->vy = -lp_rand_range(10.0f, 18.0f);
                sp->life = lp_rand_range(0.28f, 0.44f);
                sp->size = 1.0f;
                sp->alpha = 0.90f;
                sp->u.battle.ax = 0.0f;
                sp->u.battle.ay = 0.0f;
                sp->u.battle.drag = 3.2f;
            }
        }
        break;
    }

    default:
        break;
    }
}

static SimParticle *bfx_alloc_dust(uint8_t sub_type, uint8_t shape, uint8_t layer_mask)
{
    SimParticle *pt = lp_alloc();
    pt->screen_space = true;
    pt->emitter_idx = -1;
    pt->kind = PARTICLE_KIND_BATTLE;
    pt->shape = shape;
    pt->layer_mask = layer_mask;
    pt->variant = (uint8_t)(lp_rand01() < 0.5f ? 0 : 1);
    pt->u.battle.elem = BATTLE_FX_NONE;
    pt->u.battle.sub_type = sub_type;
    return pt;
}

void lighting_particles_battle_dust(const BattleDustPuff *dust)
{
    if (dust == NULL) {
        return;
    }

    float dx = dust->dir_x, dy = dust->dir_y;
    float dlen = sqrtf(dx * dx + dy * dy);
    bool has_dir = (dlen > 0.05f);
    if (has_dir) {
        dx /= dlen;
        dy /= dlen;
    } else {
        dx = 1.0f;
        dy = 0.0f;
    }
    /* Dust kicks opposite to travel direction (or slightly forward on a skid stop). */
    float kx = (dust->kind == BATTLE_DUST_SKID) ? dx : -dx;
    float ky = (dust->kind == BATTLE_DUST_SKID) ? dy : -dy;
    bool bilateral = (dust->kind == BATTLE_DUST_LAND)
                  || (dust->kind == BATTLE_DUST_TAKEOFF && !has_dir);

    int puffs = bilateral ? 2 : (dust->kind == BATTLE_DUST_DASH ? 1 : 2);
    int lobes = (dust->kind == BATTLE_DUST_DASH) ? 2 : 3;

    for (int p = 0; p < puffs; p++) {
        float side = bilateral ? (p == 0 ? -1.0f : 1.0f) : 0.0f;
        float ox = bilateral
                 ? side * lp_rand_range(2.6f, 4.6f)
                 : kx * lp_rand_range(1.5f, 3.8f) + (float)p * kx * 2.0f;
        float oy = -lp_rand_range(0.8f, 2.0f);

        for (int l = 0; l < lobes; l++) {
            SimParticle *pt = bfx_alloc_dust(BFX_SUB_DUST_PUFF, NSHVC_PARTICLE_PIXEL,
                                             (l == 0) ? NSHVC_LIGHT_ALL : BFX_FLOOR_MASK);
            pt->x = dust->x + ox + lp_rand_range(-1.8f, 1.8f);
            pt->y = dust->y + oy + lp_rand_range(-1.1f, 0.7f);
            float sp = lp_rand_range(10.35f, 23.0f);
            if (bilateral) {
                pt->vx = side * sp + lp_rand_range(-3.0f, 3.0f);
                pt->vy = -lp_rand_range(6.9f, 16.1f);
            } else {
                pt->vx = kx * sp + lp_rand_range(-4.0f, 4.0f);
                pt->vy = ky * (sp * 0.25f) - lp_rand_range(6.9f, 17.25f);
            }
            pt->life = lp_rand_range(0.20f, 0.30f);
            pt->size = (l == 0) ? 2.0f : 1.0f;
            pt->alpha = (l == 0) ? 0.94f : 0.86f;
            pt->u.battle.ax = 0.0f;
            pt->u.battle.ay = -6.0f;
            pt->u.battle.drag = 6.2f;
        }
    }
}

static bool step_battle_fx(const ParticleStepCtx *ctx, SimParticle *pt)
{
    uint8_t sub = pt->u.battle.sub_type;
    if (sub == BFX_SUB_AURA_GROUND_MIST) {
        float u = (pt->life > 0.001f) ? ls_clampf(pt->age / pt->life, 0.0f, 1.0f) : 1.0f;
        float expand = 1.0f + u * pt->spawn_x;
        pt->x = pt->u.battle.ax + cosf(pt->phase) * (pt->u.battle.drag * expand);
        pt->y = pt->u.battle.ay + sinf(pt->phase) * (pt->u.battle.swirl_amp * expand);
        return true;
    }
    if (sub == BFX_SUB_AURA_PULSE_RING) {
        float u = (pt->life > 0.001f) ? ls_clampf(pt->age / pt->life, 0.0f, 1.0f) : 1.0f;
        float ease = 1.0f - (1.0f - u) * (1.0f - u);
        float rx = pt->spawn_x + (pt->spawn_y - pt->spawn_x) * ease;
        float ry = rx * pt->u.battle.drag;
        float ang = pt->phase + pt->u.battle.swirl_omega * pt->age;
        pt->x = pt->u.battle.ax + cosf(ang) * rx;
        pt->y = pt->u.battle.ay + sinf(ang) * ry;
        /* Tangent direction makes 16 segments form one continuous glowing ellipse ring. */
        float seg_len = rx * 0.42f;
        pt->vx = -sinf(ang) * (seg_len * 10.0f);
        pt->vy =  cosf(ang) * (seg_len * pt->u.battle.drag * 10.0f);
        return true;
    }
    if (sub == BFX_SUB_AURA_PULSE_RAY) {
        float u = (pt->life > 0.001f) ? ls_clampf(pt->age / pt->life, 0.0f, 1.0f) : 1.0f;
        float ease = 1.0f - (1.0f - u) * (1.0f - u);
        float rad = pt->spawn_x + (pt->spawn_y - pt->spawn_x) * ease;
        float aspect = pt->u.battle.drag;
        float ang = pt->phase;
        pt->x = pt->u.battle.ax + cosf(ang) * rad;
        pt->y = pt->u.battle.ay + sinf(ang) * (rad * aspect) - u * u * pt->u.battle.swirl_amp;
        /* Radial direction streams energy streaks outward across the floor. */
        float sp = 42.0f * (1.0f - 0.45f * u);
        pt->vx = cosf(ang) * sp;
        pt->vy = sinf(ang) * (sp * aspect) - pt->u.battle.swirl_amp * 2.0f;
        return true;
    }
    if (sub == BFX_SUB_AURA_ORBIT) {
        float ang = pt->phase + pt->u.battle.swirl_omega * pt->age;
        float rx = pt->u.battle.drag;
        float ry = pt->u.battle.swirl_amp;
        float tilt = pt->spawn_x;
        float ct = cosf(tilt), st = sinf(tilt);
        float lx = cosf(ang) * rx;
        float ly = sinf(ang) * ry;
        float dlx = -sinf(ang) * rx * pt->u.battle.swirl_omega;
        float dly =  cosf(ang) * ry * pt->u.battle.swirl_omega;
        pt->x = pt->u.battle.ax + lx * ct - ly * st;
        pt->y = pt->u.battle.ay + lx * st + ly * ct;
        pt->vx = dlx * ct - dly * st;
        pt->vy = dlx * st + dly * ct;
        pt->layer_mask = (sinf(ang) < 0.0f) ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL;
        return true;
    }

    float damp = expf(-pt->u.battle.drag * ctx->dt);
    pt->vx *= damp;
    pt->vy *= damp;
    pt->vx += pt->u.battle.ax * ctx->dt;
    pt->vy += pt->u.battle.ay * ctx->dt;

    float sx = 0.0f;
    if (pt->u.battle.swirl_amp > 0.01f) {
        sx = sinf(pt->age * pt->u.battle.swirl_omega + pt->phase) * pt->u.battle.swirl_amp;
    }
    float sy = 0.0f;
    if (sub == BFX_SUB_FIRE_EMBER) {
        sy = cosf(pt->age * 2.3f + pt->phase) * 2.2f;
    }

    pt->x += (pt->vx + sx) * ctx->dt;
    pt->y += (pt->vy + sy) * ctx->dt;

    /* Clamp ballistic water droplets onto their floor landing Y with a brief 2-frame splash pop. */
    if (sub == BFX_SUB_WATER_DROPLET && pt->spawn_y > 1.0f && pt->vy > 0.0f
        && pt->y >= pt->spawn_y) {
        pt->y = pt->spawn_y;
        pt->vx *= 0.18f;
        pt->vy = 0.0f;
        pt->u.battle.ay = 0.0f;
        pt->u.battle.drag = 14.0f;
        pt->spawn_y = 0.0f; /* landed marker */
        pt->layer_mask = BFX_FLOOR_MASK;
        /* Keep just 0.07s (~4 frames) on the floor as a crisp horizontal splash-bead impact. */
        if (pt->life > pt->age + 0.07f) {
            pt->life = pt->age + 0.07f;
        }
    }
    return true;
}

static bool render_battle_fx(const ParticleRenderCtx *ctx, const SimParticle *pt,
                             float px, float py, nshvc_particle *out)
{
    (void)ctx;
    int tick = 0;
    float u = lp_tick15_frac(pt->age, pt->life, &tick);
    if (u >= 0.99f) {
        return false;
    }

    float r = 1.0f, g = 1.0f, b = 1.0f;
    float a = pt->alpha;
    float pw = 1.0f, ph = 1.0f;
    bool big = (pt->size >= 1.5f);
    uint8_t sub = pt->u.battle.sub_type;

    if (sub == BFX_SUB_SHADOW_WISP) {
        /* Rising ink-black / deep-violet umbral miasma wisp or anti-gravity lifted grit speck.
           variant: 0 = ink-obsidian wisp, 1 = deep-indigo-plum wisp, 2 = lifted earth/stone speck. */
        float fade_in = ls_clampf(u / 0.14f, 0.0f, 1.0f);
        float fade_out = 1.0f - ls_clampf((u - 0.56f) / 0.44f, 0.0f, 1.0f);
        if (fade_in * fade_out <= 0.05f) {
            return false;
        }
        float soft_flag = 0.0f;
        if (pt->variant == 2u) {
            /* Tiny dark dust/stone pebble briefly levitated off the cracked void floor! */
            r = 0.14f; g = 0.10f; b = 0.18f;
            pw = big ? 2.0f : 1.0f;
            ph = 1.0f;
        } else if (pt->variant == 1u) {
            /* Deep plum-indigo dark mist curling upward from the void stain. */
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
            /* Pitch-obsidian ink-shadow smoke peeling off struck enemies and void rifts. */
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
        *out = (nshvc_particle){
            .x = floorf(px), .y = floorf(py),
            .size = 1.0f,
            .r = r, .g = g, .b = b,
            .alpha = a * fade_in * fade_out,
            .additivity = 0.0f,
            .vx = pw, .vy = ph,
            .shape = NSHVC_PARTICLE_PIXEL,
            .layer_mask = pt->layer_mask,
            .softness = soft_flag
        };
        return true;
    }

    if (sub == BFX_SUB_SHADOW_MOTE) {
        /* Twinkling cosmic amethyst / starlight gravity mote lifting off the dimensional void.
           variant: 0 = crisp starlight white-lilac, 1 = glowing amethyst, 2 = deep violet pulse. */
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
        *out = (nshvc_particle){
            .x = floorf(px), .y = floorf(py),
            .size = 1.0f,
            .r = r, .g = g, .b = b,
            .alpha = a * fade_in * fade_out,
            .additivity = add,
            .vx = 1.0f, .vy = 1.0f,
            .shape = NSHVC_PARTICLE_PIXEL,
            .layer_mask = pt->layer_mask,
            .softness = 0.0f
        };
        return true;
    }

    if (sub == BFX_SUB_WATER_DROPLET) {
        /* Crisp 16-bit splashing water droplet / mist bead arcing through the air and popping
           on floor impact. variant: 0 = white-cyan foam/spray glint, 1 = clear aqua water drop,
           2 = deep saturated azure drop (high contrast over snow), 3 = ethereal aqua pearl. */
        bool landed = (pt->spawn_y <= 1.0f && pt->u.battle.ay == 0.0f && pt->variant != 3u);
        float fade = 1.0f - ls_clampf((u - 0.64f) / 0.36f, 0.0f, 1.0f);
        if (fade <= 0.06f) {
            return false;
        }
        float add = 0.45f;
        if (landed) {
            /* Brief horizontal micro-splash pop right where the droplet hits the ground! */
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
                /* High-contrast cobalt-azure water drop over bright white snow. */
                r = glint ? 0.32f : 0.08f;
                g = glint ? 0.68f : 0.38f;
                b = 0.96f;
                add = glint ? 0.16f : 0.02f;
                a *= 0.96f;
            } else if (pt->variant == 3u) {
                /* Ethereal buoyant luminous aqua-cyan mist pearl. */
                r = glint ? 0.88f : 0.46f;
                g = glint ? 1.00f : 0.92f;
                b = 1.00f;
                add = 0.82f;
                a *= 0.92f;
            } else if (pt->variant == 0u || glint) {
                /* Sparkling sunlit white-cyan foam / spray highlight bead. */
                r = 0.86f; g = 0.98f; b = 1.00f;
                add = 0.68f;
                a *= 0.96f;
            } else {
                /* Clear glossy sky-aqua water drop. */
                r = 0.30f; g = 0.78f; b = 1.00f;
                add = 0.34f;
                a *= 0.92f;
            }
        }
        *out = (nshvc_particle){
            .x = floorf(px), .y = floorf(py),
            .size = 1.0f,
            .r = r, .g = g, .b = b,
            .alpha = a * fade,
            .additivity = add,
            .vx = pw, .vy = ph,
            .shape = NSHVC_PARTICLE_PIXEL,
            .layer_mask = pt->layer_mask,
            .softness = 0.0f
        };
        return true;
    }

    if (sub == BFX_SUB_LIGHTNING_SPARK) {
        /* High-velocity ballistic projectile spark streaking along its parabolic flight path!
           variant: 0..2 = electric cyan/white, 3 = white-gold arc weld spark,
                    4 = snow cobalt-azure, 5 = burning-nitrogen violet-magenta plasma spark,
                    6 = snow deep royal-violet nitrogen spark. */
        if (u > 0.72f && ((tick + pt->variant) & 1) != 0) {
            return false;
        }
        bool snow_blue = (pt->variant == 4u);
        bool nitrogen  = (pt->variant == 5u);
        bool snow_n2   = (pt->variant == 6u);
        bool gold      = (pt->variant == 3u);
        bool white_core = (u < 0.28f) || (((tick + pt->variant * 2) % 3) == 0);
        float add = 0.84f;
        /* Orient pixel streak along the projectile's live velocity vector. */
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
            /* Bright snow: deep saturated royal-violet ionized nitrogen spark. */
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
            /* Burning atmospheric nitrogen (N2 / N2+ emission): blazing lavender-white core
               shifting into vivid electric violet-magenta and cooling indigo-purple! */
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
        *out = (nshvc_particle){
            .x = floorf(px), .y = floorf(py),
            .size = 1.0f,
            .r = r, .g = g, .b = b,
            .alpha = a * fade,
            .additivity = add,
            .vx = pw, .vy = ph,
            .shape = NSHVC_PARTICLE_PIXEL,
            .layer_mask = pt->layer_mask,
            .softness = 0.0f
        };
        return true;
    }

    if (sub == BFX_SUB_LIGHTNING_EMBER) {
        /* Floating incandescent ember / burning-nitrogen plasma mote drifting lazily upward.
           variant: 0..1 = warm gold-amber arc ember, 2 = electric cyan-violet mote,
                    3 = snow azure mote, 4 = burning-nitrogen violet-magenta plasma mote,
                    5 = snow deep royal-violet nitrogen mote. */
        float fade_in = ls_clampf(u / 0.06f, 0.0f, 1.0f);
        bool glint = ((tick + pt->variant * 3) % 4) == 0;
        float fade = (u < 0.70f) ? 1.0f : (1.0f - (u - 0.70f) / 0.30f);
        if (u > 0.82f && ((tick + pt->variant) & 1) != 0) {
            return false;
        }
        float add = 0.82f;
        if (pt->variant == 5u) {
            /* Bright snow: crisp royal-violet burning-nitrogen mote. */
            r = glint ? 0.68f : 0.42f;
            g = glint ? 0.32f : 0.12f;
            b = 0.92f;
            add = glint ? 0.22f : 0.05f;
        } else if (pt->variant == 4u) {
            /* Burning-nitrogen ionized plasma ember: shimmering violet-magenta -> deep indigo. */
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
            /* Bright snow: crisp electric cobalt-azure floating ionized mote. */
            r = glint ? 0.42f : 0.08f;
            g = glint ? 0.78f : 0.38f;
            b = 0.98f;
            add = glint ? 0.25f : 0.06f;
        } else if (pt->variant == 2u) {
            /* Ionized electric cyan-violet mote. */
            r = glint ? 0.92f : 0.56f;
            g = glint ? 0.96f : 0.76f;
            b = 1.00f;
            add = 0.88f;
        } else {
            /* Warm incandescent gold -> amber-orange floating spark ember from electrical heat. */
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
        *out = (nshvc_particle){
            .x = floorf(px), .y = floorf(py),
            .size = 1.0f,
            .r = r, .g = g, .b = b,
            .alpha = a * fade_in * fade,
            .additivity = add,
            .vx = pw, .vy = ph,
            .shape = NSHVC_PARTICLE_PIXEL,
            .layer_mask = pt->layer_mask,
            .softness = 0.0f
        };
        return true;
    }

    if (sub == BFX_SUB_FIRE_EMBER) {
        /* Floating/rising crisp glowing fire ember cooling along a 15 FPS SNES orange-red ramp. */
        float fade_in = ls_clampf(u / 0.05f, 0.0f, 1.0f);
        bool glint = ((tick + pt->variant * 3) % 4) == 0;
        float add = 0.86f;
        if (u < 0.24f) {
            /* Fresh hot spark: vivid gold-orange with crisp white-gold twinkle. */
            r = 1.00f; g = glint ? 0.90f : 0.66f; b = glint ? 0.42f : 0.14f;
            a *= 1.00f * fade_in;
            add = 0.92f;
            if (big) { pw = 2.0f; ph = 1.0f; }
        } else if (u < 0.62f) {
            /* Lingering mid-air ember: unmistakable fiery orange popping cleanly over green grass. */
            r = 1.00f; g = glint ? 0.64f : 0.36f; b = glint ? 0.16f : 0.05f;
            a *= 0.98f * fade_in;
            add = 0.78f;
            if (big && glint) { pw = 2.0f; ph = 1.0f; }
        } else if (u < 0.86f) {
            /* Cooling crimson-orange ember floating high in the air. */
            r = 0.96f; g = glint ? 0.32f : 0.18f; b = 0.04f;
            a *= 0.88f;
            add = 0.52f;
        } else {
            if ((tick & 1) != 0) return false;
            r = 0.74f; g = 0.12f; b = 0.03f;
            a *= 0.66f;
            add = 0.22f;
        }
        *out = (nshvc_particle){
            .x = floorf(px), .y = floorf(py),
            .size = 1.0f,
            .r = r, .g = g, .b = b,
            .alpha = a,
            .additivity = add,
            .vx = pw, .vy = ph,
            .shape = NSHVC_PARTICLE_PIXEL,
            .layer_mask = pt->layer_mask,
            .softness = 0.0f
        };
        return true;
    }

    if (sub == BFX_SUB_FIRE_SMOKE) {
        /* Crisp 16-bit curling smoke, dusty ash, or billowing white steam puff by surface.
           variant: 0 = dark charcoal smoke, 1 = dusty warm ash, 2 = white/pale-blue steam,
                    3 = thin dark scorched-oil/heat wisp. */
        uint8_t mode = pt->variant;
        float fade_in = ls_clampf(u / 0.14f, 0.0f, 1.0f);
        float fade_out = 1.0f - ls_clampf((u - 0.36f) / 0.64f, 0.0f, 1.0f);
        if (fade_out <= 0.06f) {
            return false;
        }
        float add = 0.0f;
        if (mode == 2u) {
            /* Soft billowing steam plumes rising off flash-melted snow/ice (NSHVC_PARTICLE_SOFT).
               Alternating subtle cool-mist base puffs with airy bright white vapor clouds keeps
               steam natural and readable over both bright white snowfields and dark ice floors. */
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
                .x = px,
                .y = py,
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
            /* Warm dusty ash-gray/tan smoke rising off scorched dirt/sand. */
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
            /* Thin dark heat/oil wisp rising off superheated metal plating. */
            r = 0.16f + 0.14f * u; g = 0.16f + 0.14f * u; b = 0.18f + 0.14f * u;
            pw = (u < 0.60f) ? 2.0f : 1.0f;
            ph = 1.0f;
        } else {
            /* Charcoal dark smoke curling off burning grass, wood, or stone soot. */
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
        *out = (nshvc_particle){
            .x = floorf(px - 0.5f * (pw - 1.0f)),
            .y = floorf(py),
            .size = 1.0f,
            .r = r, .g = g, .b = b,
            .alpha = a * fade_in * fade_out,
            .additivity = add,
            .vx = pw, .vy = ph,
            .shape = NSHVC_PARTICLE_PIXEL,
            .layer_mask = pt->layer_mask,
            .softness = 0.0f
        };
        return true;
    }

    if (sub == BFX_SUB_FROST_FLAKE) {
        /* Slow-drifting 16-bit ice speck / snowflake fluttering across chilled arena terrain. */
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
        *out = (nshvc_particle){
            .x = floorf(px), .y = floorf(py),
            .size = 1.0f,
            .r = r, .g = g, .b = b,
            .alpha = a,
            .additivity = glint ? 0.55f : 0.25f,
            .vx = pw, .vy = ph,
            .shape = NSHVC_PARTICLE_PIXEL,
            .layer_mask = pt->layer_mask,
            .softness = 0.0f
        };
        return true;
    }

    if (sub == BFX_SUB_DUST_PUFF) {
        /* 16-bit anime mini dust cloud: warm sunlit cream -> tan dither -> 1x1 fade. */
        float soft_flag = 0.0f;
        if (u < 0.32f) {
            r = 0.94f; g = 0.90f; b = 0.78f; a *= 0.88f;
            pw = big ? 3.0f : 2.0f; ph = 2.0f;
        } else if (u < 0.68f) {
            r = 0.80f; g = 0.73f; b = 0.58f; a *= 0.76f;
            soft_flag = -1.0f; /* 2x2 checkerboard dither break-up */
            pw = 2.0f; ph = 2.0f;
        } else {
            if ((tick & 1) != 0) return false;
            r = 0.62f; g = 0.55f; b = 0.42f; a *= 0.58f;
            pw = 1.0f; ph = 1.0f;
        }
        *out = (nshvc_particle){
            .x = floorf(px), .y = floorf(py),
            .size = 1.0f,
            .r = r, .g = g, .b = b,
            .alpha = a,
            .additivity = 0.0f,
            .vx = pw, .vy = ph,
            .shape = NSHVC_PARTICLE_PIXEL,
            .layer_mask = pt->layer_mask,
            .softness = soft_flag
        };
        return true;
    }

    if (sub >= BFX_SUB_AURA_TWINKLE) {
        /* Crisp 15 FPS stepped palette ramp for subtle magical caster aura particles. */
        float hr = 1.0f, hg = 1.0f, hb = 1.0f;
        float mr = 0.6f, mg = 0.9f, mb = 1.0f;
        float dr = 0.2f, dg = 0.5f, db = 0.9f;
        switch (pt->u.battle.elem) {
        case BATTLE_FX_FIRE:
            hr = 1.00f; hg = 0.97f; hb = 0.80f;
            mr = 1.00f; mg = 0.66f; mb = 0.24f;
            dr = 0.90f; dg = 0.30f; db = 0.08f;
            break;
        case BATTLE_FX_LIGHTNING:
            hr = 1.00f; hg = 1.00f; hb = 1.00f;
            mr = 0.54f; mg = 0.90f; mb = 1.00f;
            dr = 0.24f; dg = 0.52f; db = 0.96f;
            break;
        case BATTLE_FX_ICE:
            hr = 1.00f; hg = 1.00f; hb = 1.00f;
            mr = 0.72f; mg = 0.95f; mb = 1.00f;
            dr = 0.34f; dg = 0.70f; db = 0.96f;
            break;
        case BATTLE_FX_SHADOW:
            hr = 0.94f; hg = 0.86f; hb = 1.00f;
            mr = 0.68f; mg = 0.38f; mb = 0.98f;
            dr = 0.36f; dg = 0.16f; db = 0.72f;
            break;
        case BATTLE_FX_HEAL:
        default:
            hr = 0.96f; hg = 1.00f; hb = 0.86f;
            mr = 0.42f; mg = 0.94f; mb = 0.60f;
            dr = 0.90f; dg = 0.80f; db = 0.32f;
            break;
        }

        if (sub == BFX_SUB_AURA_PULSE_RING || sub == BFX_SUB_AURA_PULSE_RAY) {
            float su = (pt->life > 0.001f) ? ls_clampf(pt->age / pt->life, 0.0f, 1.0f) : 1.0f;
            float fade_in = ls_clampf(su / 0.16f, 0.0f, 1.0f);
            float fade_out = 1.0f - ls_clampf((su - 0.30f) / 0.70f, 0.0f, 1.0f);
            float env = fade_in * fade_out * fade_out;
            float col_t = ls_clampf(0.18f + su * 1.10f, 0.0f, 1.0f);
            r = hr + (mr - hr) * col_t;
            g = hg + (mg - hg) * col_t;
            b = hb + (mb - hb) * col_t;
            if (su > 0.55f) {
                float dt2 = (su - 0.55f) / 0.45f;
                r += (dr - r) * dt2;
                g += (dg - g) * dt2;
                b += (db - b) * dt2;
            }
            float wa = a * env;
            if (wa <= 0.01f) {
                return false;
            }
            *out = (nshvc_particle){
                .x = px, .y = py,
                .size = pt->size * (sub == BFX_SUB_AURA_PULSE_RING ? (0.85f + 0.35f * su) : (0.90f + 0.25f * fade_in)),
                .r = r, .g = g, .b = b,
                .alpha = wa,
                .additivity = 0.76f,
                .vx = pt->vx, .vy = pt->vy,
                .shape = NSHVC_PARTICLE_SPARK,
                .layer_mask = BFX_FLOOR_MASK,
                .softness = (sub == BFX_SUB_AURA_PULSE_RING) ? 0.65f : 0.72f
            };
            return true;
        } else if (sub == BFX_SUB_AURA_GROUND_MIST) {
            /* Soft glowing ground-pool mist cushioning the concentric floor halo. */
            float su = (pt->life > 0.001f) ? ls_clampf(pt->age / pt->life, 0.0f, 1.0f) : 1.0f;
            float env = sinf(su * 3.14159265f);
            float wa = a * env;
            if (wa <= 0.008f) {
                return false;
            }
            *out = (nshvc_particle){
                .x = px, .y = py,
                .size = pt->size * (0.82f + 0.36f * su),
                .r = mr, .g = mg, .b = mb,
                .alpha = wa,
                .additivity = 0.82f,
                .vx = 0.0f, .vy = 0.0f,
                .shape = NSHVC_PARTICLE_SOFT,
                .layer_mask = BFX_FLOOR_MASK,
                .softness = 0.92f
            };
            return true;
        } else if (sub == BFX_SUB_AURA_ORBIT) {
            /* Crisp orbiting satellite bead (2x2 bright head + 1x1 trailing sparkle). */
            if (big) {
                if (u < 0.55f) {
                    r = hr; g = hg; b = hb;
                    pw = 2.0f; ph = 2.0f;
                } else {
                    r = mr; g = mg; b = mb; a *= 0.88f;
                    pw = 2.0f; ph = 1.0f;
                }
            } else {
                if (u < 0.62f) {
                    r = mr; g = mg; b = mb; a *= 0.84f;
                } else {
                    if ((tick & 1) != 0) return false;
                    r = dr; g = dg; b = db; a *= 0.58f;
                }
            }
        } else {
            /* BFX_SUB_AURA_TWINKLE: calm hovering star-glint or crisp release twinkle. */
            if (u < 0.18f) {
                r = mr; g = mg; b = mb; a *= 0.60f;
            } else if (u < 0.56f) {
                r = hr; g = hg; b = hb;
                if (big) {
                    pw = ((tick & 1) == 0) ? 2.0f : 1.0f;
                    ph = ((tick & 1) == 0) ? 1.0f : 2.0f;
                }
            } else if (u < 0.82f) {
                r = mr; g = mg; b = mb; a *= 0.82f;
            } else {
                if ((tick & 1) != 0) return false;
                r = dr; g = dg; b = db; a *= 0.58f;
            }
        }

        lp_emit_pixel(out, px, py, pw, ph, r, g, b, a, pt->layer_mask);
        return true;
    }

    switch (pt->u.battle.elem) {
    case BATTLE_FX_FIRE:
        if (u < 0.22f) {
            r = 1.00f; g = 0.96f; b = 0.78f;   /* #FFF6C8 hot core */
            if (big) { pw = 2.0f; ph = 2.0f; }
        } else if (u < 0.50f) {
            r = 1.00f; g = 0.69f; b = 0.26f;   /* #FFB042 bright amber */
            if (big && pt->u.battle.sub_type == BFX_SUB_SPARK) { pw = 2.0f; ph = 1.0f; }
        } else if (u < 0.78f) {
            r = 0.95f; g = 0.32f; b = 0.09f;   /* #F25216 vermilion ember */
            a *= 0.88f;
        } else {
            if ((tick & 1) != 0) {
                return false;                  /* crisp 15 FPS cinder blink-out */
            }
            r = 0.55f; g = 0.14f; b = 0.06f;   /* #8C240F cooling ash */
            a *= 0.70f;
        }
        break;

    case BATTLE_FX_LIGHTNING: {
        bool horiz = fabsf(pt->vx) >= fabsf(pt->vy);
        if (u < 0.32f) {
            r = 1.00f; g = 1.00f; b = 1.00f;   /* #FFFFFF arc snap */
            if (big) { pw = horiz ? 2.0f : 1.0f; ph = horiz ? 1.0f : 2.0f; }
        } else if (u < 0.68f) {
            r = 0.52f; g = 0.90f; b = 1.00f;   /* #85E6FF electric cyan */
            if (big && ((tick & 1) == 0)) {
                pw = horiz ? 2.0f : 1.0f;
                ph = horiz ? 1.0f : 2.0f;
            }
        } else {
            if (((tick + pt->variant) & 1) != 0) {
                return false;                  /* crisp crackle strobe */
            }
            r = 0.20f; g = 0.44f; b = 0.92f;   /* #3370EB deep static blue */
            a *= 0.78f;
        }
        break;
    }

    case BATTLE_FX_ICE: {
        bool twinkle = ((tick + pt->variant * 2) % 4) == 0;
        if (u < 0.22f || twinkle) {
            r = 1.00f; g = 1.00f; b = 1.00f;   /* #FFFFFF crystal sparkle */
            if (big && u < 0.28f) { pw = 2.0f; ph = 2.0f; }
        } else if (u < 0.62f) {
            r = 0.76f; g = 0.96f; b = 1.00f;   /* #C2F5FF frost cyan */
            a *= 0.92f;
        } else if (u < 0.85f) {
            r = 0.38f; g = 0.76f; b = 0.98f;   /* #61C2FA glacier blue */
            a *= 0.80f;
        } else {
            if ((tick & 1) != 0) {
                return false;
            }
            r = 0.20f; g = 0.48f; b = 0.84f;   /* #337AD6 fading ice */
            a *= 0.62f;
        }
        break;
    }

    case BATTLE_FX_SHADOW:
        if (u < 0.24f) {
            r = 0.93f; g = 0.85f; b = 1.00f;   /* #EDD9FF pale arcane core */
            if (big) { pw = 2.0f; ph = 2.0f; }
        } else if (u < 0.56f) {
            r = 0.66f; g = 0.38f; b = 0.96f;   /* #A861F5 vivid violet */
        } else if (u < 0.82f) {
            r = 0.38f; g = 0.16f; b = 0.74f;   /* #6129BD deep indigo */
            a *= 0.84f;
        } else {
            if ((tick & 1) != 0) {
                return false;
            }
            r = 0.20f; g = 0.08f; b = 0.42f;   /* #33146B dark wisp */
            a *= 0.68f;
        }
        break;

    case BATTLE_FX_HEAL: {
        bool gold = (pt->variant == 1);
        bool peak = (u >= 0.18f && u < 0.45f);
        if (u < 0.18f) {
            r = 0.95f; g = 1.00f; b = 0.92f;
            a *= 0.72f;
        } else if (peak) {
            if (gold) { r = 1.00f; g = 0.96f; b = 0.68f; }
            else      { r = 0.82f; g = 1.00f; b = 0.84f; }
            if (((tick + pt->variant) % 3) == 0) {
                pw = 2.0f; ph = 1.0f;
            }
        } else if (u < 0.78f) {
            if (gold) { r = 0.94f; g = 0.82f; b = 0.36f; }
            else      { r = 0.36f; g = 0.90f; b = 0.54f; }
            a *= 0.86f;
        } else {
            if ((tick & 1) != 0) {
                return false;
            }
            if (gold) { r = 0.76f; g = 0.58f; b = 0.20f; }
            else      { r = 0.18f; g = 0.64f; b = 0.36f; }
            a *= 0.62f;
        }
        break;
    }

    case BATTLE_FX_PHYS_TECH:
    case BATTLE_FX_PHYS_HIT:
    default: {
        bool horiz = fabsf(pt->vx) >= fabsf(pt->vy);
        bool crit_gold = (pt->u.battle.elem == BATTLE_FX_PHYS_HIT && pt->variant == 1);
        if (crit_gold && pt->u.battle.sub_type == BFX_SUB_MOTE) {
            /* Critical hit golden diamond flash near the impact point. */
            if (u < 0.35f) {
                r = 1.00f; g = 1.00f; b = 0.92f;
                pw = 2.0f; ph = 2.0f;
            } else if (u < 0.72f) {
                r = 1.00f; g = 0.84f; b = 0.24f;   /* #FFD63D vivid crit gold */
                pw = ((tick & 1) == 0) ? 2.0f : 1.0f;
                ph = ((tick & 1) == 0) ? 1.0f : 2.0f;
            } else {
                if ((tick & 1) != 0) {
                    return false;
                }
                r = 0.94f; g = 0.56f; b = 0.14f;
                a *= 0.78f;
            }
        } else if (u < 0.30f) {
            r = 1.00f; g = 0.99f; b = crit_gold ? 0.84f : 0.94f; /* #FFFCE6 steel/crit flash */
            if (big) { pw = horiz ? 2.0f : 1.0f; ph = horiz ? 1.0f : 2.0f; }
        } else if (u < 0.68f) {
            if (crit_gold) { r = 1.00f; g = 0.84f; b = 0.28f; }  /* #FFD647 bold crit gold */
            else           { r = 1.00f; g = 0.88f; b = 0.52f; }  /* #FFE085 warm steel spark */
        } else {
            if ((tick & 1) != 0) {
                return false;
            }
            r = 0.88f; g = 0.52f; b = 0.16f;   /* #E08529 copper cinder blink-out */
            a *= 0.74f;
        }
        break;
    }
    }

    lp_emit_pixel(out, px, py, pw, ph, r, g, b, a, pt->layer_mask);
    return true;
}

const ParticleKindOps lp_ops_battle = {
    .step_emitter    = NULL,
    .step_particle   = step_battle_fx,
    .render_particle = render_battle_fx
};

/* ---- Battle elemental ground residue decals (floor plane, beneath sprites & HUD) ---- */

enum {
    BATTLE_RESIDUES_MAX   = 14,
    BATTLE_ICE_DEBRIS_MAX = 40
};

typedef struct BattleGroundResidue {
    bool    active;
    bool    satellite;
    uint8_t kind;
    uint8_t surface;
    float   x, y;
    float   rx, ry;
    float   age;
    float   life;
    float   delay;
    float   tier;
    float   ember_accum;
    float   smoke_accum;
    u32     seed;
} BattleGroundResidue;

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

/* Physical surface-adaptation profile for battle Lightning ground discharges (Step 6c). */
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
    /* BATTLE_SURFACE_GRASS: compact Lichtenberg singe mark + dancing cyan/gold grounding arcs */
    /* BATTLE_SURFACE_GRASS: center-out branching tree (~0.38s), subtle afterglow & charred roots */
    [BATTLE_SURFACE_GRASS] = {
        .reach_mul = 1.05f, .patch_life = 1.15f,
        .scorch_alpha = 0.58f, .scorch_r = 0.04f, .scorch_g = 0.03f, .scorch_b = 0.02f,
        .ozone_mode = 0u, .arc_strength = 0.92f,
        .spark_rate = 12.0f, .spark_life_mul = 0.95f,
        .conductive = false, .upward_snap = false, .dark_outline = false
    },
    /* BATTLE_SURFACE_WOOD: crisp timber branching forks (~0.36s) + subtle afterglow & singe roots */
    [BATTLE_SURFACE_WOOD] = {
        .reach_mul = 0.96f, .patch_life = 1.08f,
        .scorch_alpha = 0.54f, .scorch_r = 0.05f, .scorch_g = 0.03f, .scorch_b = 0.02f,
        .ozone_mode = 0u, .arc_strength = 0.88f,
        .spark_rate = 11.0f, .spark_life_mul = 0.92f,
        .conductive = false, .upward_snap = false, .dark_outline = false
    },
    /* BATTLE_SURFACE_DIRT: grounding dendritic forks (~0.36s) + dusty ozone puff & afterglow */
    [BATTLE_SURFACE_DIRT] = {
        .reach_mul = 0.98f, .patch_life = 1.02f,
        .scorch_alpha = 0.48f, .scorch_r = 0.07f, .scorch_g = 0.05f, .scorch_b = 0.04f,
        .ozone_mode = 1u, .arc_strength = 0.88f,
        .spark_rate = 11.0f, .spark_life_mul = 0.92f,
        .conductive = false, .upward_snap = false, .dark_outline = false
    },
    /* BATTLE_SURFACE_STONE: insulated ricochet! Tall upward-forking trees (~0.36s) + afterglow */
    [BATTLE_SURFACE_STONE] = {
        .reach_mul = 0.92f, .patch_life = 0.95f,
        .scorch_alpha = 0.40f, .scorch_r = 0.05f, .scorch_g = 0.05f, .scorch_b = 0.06f,
        .ozone_mode = 255u, .arc_strength = 0.96f,
        .spark_rate = 13.0f, .spark_life_mul = 0.95f,
        .conductive = false, .upward_snap = true, .dark_outline = false
    },
    /* BATTLE_SURFACE_METAL: superconductor! Wide cascading branching tree + enemy chains (~0.48s) */
    [BATTLE_SURFACE_METAL] = {
        .reach_mul = 1.38f, .patch_life = 1.05f,
        .scorch_alpha = 0.00f, .scorch_r = 0.0f, .scorch_g = 0.0f, .scorch_b = 0.0f,
        .ozone_mode = 255u, .arc_strength = 1.00f,
        .spark_rate = 18.0f, .spark_life_mul = 1.08f,
        .conductive = true, .upward_snap = false, .dark_outline = false
    },
    /* BATTLE_SURFACE_ICE_SNOW: high-contrast cobalt-outlined branching trees over snow (~0.38s) */
    [BATTLE_SURFACE_ICE_SNOW] = {
        .reach_mul = 1.12f, .patch_life = 0.95f,
        .scorch_alpha = 0.00f, .scorch_r = 0.0f, .scorch_g = 0.0f, .scorch_b = 0.0f,
        .ozone_mode = 255u, .arc_strength = 0.96f,
        .spark_rate = 13.0f, .spark_life_mul = 0.95f,
        .conductive = false, .upward_snap = false, .dark_outline = true
    },
    /* BATTLE_SURFACE_ETHEREAL: luminous cyan-violet dendritic trees + arcane afterglow (~0.46s) */
    [BATTLE_SURFACE_ETHEREAL] = {
        .reach_mul = 1.24f, .patch_life = 1.05f,
        .scorch_alpha = 0.00f, .scorch_r = 0.0f, .scorch_g = 0.0f, .scorch_b = 0.0f,
        .ozone_mode = 255u, .arc_strength = 1.00f,
        .spark_rate = 16.0f, .spark_life_mul = 1.05f,
        .conductive = true, .upward_snap = false, .dark_outline = false
    }
};

static const LightningSurfaceProfile *lightning_surface_profile(uint8_t surface)
{
    return &k_lightning_surface[(surface < 7u) ? surface : BATTLE_SURFACE_STONE];
}

/* Physical surface-adaptation profile for battle Water puddles, wetness, and sheen (Step 6d). */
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
    /* BATTLE_SURFACE_GRASS: dark damp emerald turf soak + translucent sky-reflective rainwater puddles */
    [BATTLE_SURFACE_GRASS] = {
        .reach_mul = 1.06f, .patch_life = 3.55f, .puddle_end = 0.84f,
        .wet_r = 0.04f, .wet_g = 0.16f, .wet_b = 0.08f, .wet_alpha = 0.46f,
        .pool_r = 0.12f, .pool_g = 0.42f, .pool_b = 0.64f, .pool_alpha = 0.46f, .pool_add = 0.04f,
        .rim_r = 0.03f, .rim_g = 0.14f, .rim_b = 0.24f, .rim_alpha = 0.36f,
        .spec_boost = 1.28f, .high_contrast = false, .ethereal = false
    },
    /* BATTLE_SURFACE_WOOD: rich dark rain-soaked timber stain + glossy plank puddles */
    [BATTLE_SURFACE_WOOD] = {
        .reach_mul = 0.98f, .patch_life = 3.50f, .puddle_end = 0.80f,
        .wet_r = 0.09f, .wet_g = 0.05f, .wet_b = 0.03f, .wet_alpha = 0.56f,
        .pool_r = 0.13f, .pool_g = 0.38f, .pool_b = 0.58f, .pool_alpha = 0.45f, .pool_add = 0.04f,
        .rim_r = 0.04f, .rim_g = 0.10f, .rim_b = 0.18f, .rim_alpha = 0.34f,
        .spec_boost = 1.32f, .high_contrast = false, .ethereal = false
    },
    /* BATTLE_SURFACE_DIRT: deep dark wet mud soak absorbing puddles faster while mud stays damp */
    [BATTLE_SURFACE_DIRT] = {
        .reach_mul = 1.02f, .patch_life = 3.45f, .puddle_end = 0.74f,
        .wet_r = 0.12f, .wet_g = 0.07f, .wet_b = 0.04f, .wet_alpha = 0.60f,
        .pool_r = 0.16f, .pool_g = 0.36f, .pool_b = 0.48f, .pool_alpha = 0.44f, .pool_add = 0.02f,
        .rim_r = 0.06f, .rim_g = 0.09f, .rim_b = 0.12f, .rim_alpha = 0.38f,
        .spec_boost = 1.20f, .high_contrast = false, .ethereal = false
    },
    /* BATTLE_SURFACE_STONE: broad glassy non-porous puddles + crisp bright specular sheen */
    [BATTLE_SURFACE_STONE] = {
        .reach_mul = 1.15f, .patch_life = 3.65f, .puddle_end = 0.90f,
        .wet_r = 0.06f, .wet_g = 0.12f, .wet_b = 0.22f, .wet_alpha = 0.50f,
        .pool_r = 0.14f, .pool_g = 0.46f, .pool_b = 0.72f, .pool_alpha = 0.48f, .pool_add = 0.06f,
        .rim_r = 0.03f, .rim_g = 0.14f, .rim_b = 0.30f, .rim_alpha = 0.36f,
        .spec_boost = 1.44f, .high_contrast = false, .ethereal = false
    },
    /* BATTLE_SURFACE_METAL: slick high-gloss wet sheen + bright beaded steel-blue puddles */
    [BATTLE_SURFACE_METAL] = {
        .reach_mul = 1.08f, .patch_life = 3.45f, .puddle_end = 0.86f,
        .wet_r = 0.04f, .wet_g = 0.10f, .wet_b = 0.18f, .wet_alpha = 0.52f,
        .pool_r = 0.14f, .pool_g = 0.48f, .pool_b = 0.76f, .pool_alpha = 0.46f, .pool_add = 0.08f,
        .rim_r = 0.03f, .rim_g = 0.14f, .rim_b = 0.32f, .rim_alpha = 0.36f,
        .spec_boost = 1.52f, .high_contrast = false, .ethereal = false
    },
    /* BATTLE_SURFACE_ICE_SNOW: icy-blue slushy puddles + glacial wet collar + frosty glaze glint */
    [BATTLE_SURFACE_ICE_SNOW] = {
        .reach_mul = 1.04f, .patch_life = 3.50f, .puddle_end = 0.88f,
        .wet_r = 0.24f, .wet_g = 0.42f, .wet_b = 0.68f, .wet_alpha = 0.38f,
        .pool_r = 0.10f, .pool_g = 0.34f, .pool_b = 0.66f, .pool_alpha = 0.50f, .pool_add = 0.00f,
        .rim_r = 0.05f, .rim_g = 0.16f, .rim_b = 0.44f, .rim_alpha = 0.40f,
        .spec_boost = 1.32f, .high_contrast = true, .ethereal = false
    },
    /* BATTLE_SURFACE_ETHEREAL: zero dark stain! Luminous aqua-teal puddles + radiant water ripples */
    [BATTLE_SURFACE_ETHEREAL] = {
        .reach_mul = 1.06f, .patch_life = 3.15f, .puddle_end = 0.92f,
        .wet_r = 0.16f, .wet_g = 0.56f, .wet_b = 0.88f, .wet_alpha = 0.22f,
        .pool_r = 0.22f, .pool_g = 0.78f, .pool_b = 1.00f, .pool_alpha = 0.44f, .pool_add = 0.58f,
        .rim_r = 0.50f, .rim_g = 0.94f, .rim_b = 1.00f, .rim_alpha = 0.30f,
        .spec_boost = 1.46f, .high_contrast = false, .ethereal = true
    }
};

static const WaterSurfaceProfile *water_surface_profile(uint8_t surface)
{
    return &k_water_surface[(surface < 7u) ? surface : BATTLE_SURFACE_STONE];
}

/* Physical surface-adaptation profile for battle Shadow void rifts and umbral blight (Step 6e). */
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
    /* BATTLE_SURFACE_GRASS: withered dark-indigo necrotic turf collar + creeping dark tendrils */
    [BATTLE_SURFACE_GRASS] = {
        .reach_mul = 1.08f, .patch_life = 3.25f,
        .blight_r = 0.06f, .blight_g = 0.03f, .blight_b = 0.14f, .blight_alpha = 0.56f,
        .core_r = 0.02f, .core_g = 0.01f, .core_b = 0.07f, .core_alpha = 0.80f,
        .rim_r = 0.68f, .rim_g = 0.30f, .rim_b = 1.00f, .rim_alpha = 0.74f,
        .wisp_rate = 5.4f, .mote_rate = 4.2f, .fissures = 4, .stars = 4,
        .lifts_grit = false, .ethereal = false
    },
    /* BATTLE_SURFACE_WOOD: stark ink-stained ebony curse mark sinking into timber */
    [BATTLE_SURFACE_WOOD] = {
        .reach_mul = 1.00f, .patch_life = 3.15f,
        .blight_r = 0.06f, .blight_g = 0.02f, .blight_b = 0.11f, .blight_alpha = 0.62f,
        .core_r = 0.02f, .core_g = 0.01f, .core_b = 0.05f, .core_alpha = 0.82f,
        .rim_r = 0.74f, .rim_g = 0.32f, .rim_b = 0.98f, .rim_alpha = 0.72f,
        .wisp_rate = 4.8f, .mote_rate = 3.8f, .fissures = 3, .stars = 3,
        .lifts_grit = false, .ethereal = false
    },
    /* BATTLE_SURFACE_DIRT: cracked umbral sinkhole with fractured earth + levitating grit */
    [BATTLE_SURFACE_DIRT] = {
        .reach_mul = 1.10f, .patch_life = 3.25f,
        .blight_r = 0.08f, .blight_g = 0.04f, .blight_b = 0.15f, .blight_alpha = 0.60f,
        .core_r = 0.03f, .core_g = 0.01f, .core_b = 0.07f, .core_alpha = 0.84f,
        .rim_r = 0.70f, .rim_g = 0.32f, .rim_b = 1.00f, .rim_alpha = 0.70f,
        .wisp_rate = 5.6f, .mote_rate = 4.0f, .fissures = 5, .stars = 3,
        .lifts_grit = true, .ethereal = false
    },
    /* BATTLE_SURFACE_STONE: etched arcane obsidian fractures with crisp lavender edge glints */
    [BATTLE_SURFACE_STONE] = {
        .reach_mul = 1.08f, .patch_life = 3.30f,
        .blight_r = 0.07f, .blight_g = 0.03f, .blight_b = 0.16f, .blight_alpha = 0.56f,
        .core_r = 0.02f, .core_g = 0.01f, .core_b = 0.08f, .core_alpha = 0.84f,
        .rim_r = 0.80f, .rim_g = 0.46f, .rim_b = 1.00f, .rim_alpha = 0.82f,
        .wisp_rate = 4.6f, .mote_rate = 4.5f, .fissures = 5, .stars = 4,
        .lifts_grit = true, .ethereal = false
    },
    /* BATTLE_SURFACE_METAL: pitch-black light-swallowing void blotch + sharp silver-violet rim */
    [BATTLE_SURFACE_METAL] = {
        .reach_mul = 1.04f, .patch_life = 3.15f,
        .blight_r = 0.05f, .blight_g = 0.02f, .blight_b = 0.12f, .blight_alpha = 0.64f,
        .core_r = 0.01f, .core_g = 0.01f, .core_b = 0.04f, .core_alpha = 0.88f,
        .rim_r = 0.88f, .rim_g = 0.68f, .rim_b = 1.00f, .rim_alpha = 0.84f,
        .wisp_rate = 4.4f, .mote_rate = 4.6f, .fissures = 3, .stars = 4,
        .lifts_grit = false, .ethereal = false
    },
    /* BATTLE_SURFACE_ICE_SNOW: stark high-contrast jet-black abyssal ink pool + lilac frost edge */
    [BATTLE_SURFACE_ICE_SNOW] = {
        .reach_mul = 1.06f, .patch_life = 3.30f,
        .blight_r = 0.11f, .blight_g = 0.06f, .blight_b = 0.25f, .blight_alpha = 0.54f,
        .core_r = 0.02f, .core_g = 0.01f, .core_b = 0.09f, .core_alpha = 0.86f,
        .rim_r = 0.66f, .rim_g = 0.36f, .rim_b = 0.98f, .rim_alpha = 0.78f,
        .wisp_rate = 5.2f, .mote_rate = 4.0f, .fissures = 4, .stars = 5,
        .lifts_grit = false, .ethereal = false
    },
    /* BATTLE_SURFACE_ETHEREAL: deep starry cosmic void tear with rich starlight pinpricks */
    [BATTLE_SURFACE_ETHEREAL] = {
        .reach_mul = 1.14f, .patch_life = 3.35f,
        .blight_r = 0.16f, .blight_g = 0.05f, .blight_b = 0.34f, .blight_alpha = 0.50f,
        .core_r = 0.02f, .core_g = 0.00f, .core_b = 0.08f, .core_alpha = 0.86f,
        .rim_r = 0.90f, .rim_g = 0.58f, .rim_b = 1.00f, .rim_alpha = 0.88f,
        .wisp_rate = 4.2f, .mote_rate = 6.4f, .fissures = 4, .stars = 7,
        .lifts_grit = false, .ethereal = true
    }
};

static const ShadowSurfaceProfile *shadow_surface_profile(uint8_t surface)
{
    return &k_shadow_surface[(surface < 7u) ? surface : BATTLE_SURFACE_STONE];
}

typedef struct BattleSpriteShadow {
    bool    active;
    uint8_t surface;
    float   age;
    float   life;
    float   strength;
    float   wisp_accum;
    u32     seed;
} BattleSpriteShadow;

typedef struct BattleSpriteWet {
    bool    active;
    uint8_t surface;
    float   age;
    float   life;
    float   strength;
    float   drip_accum;
    u32     seed;
} BattleSpriteWet;

typedef struct BattleSpriteStatic {
    bool    active;
    uint8_t surface;
    float   age;
    float   life;
    float   strength;
    u32     seed;
} BattleSpriteStatic;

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

static BattleGroundResidue g_residues[BATTLE_RESIDUES_MAX];
static BattleBgFrost       g_bg_frost;
static BattleSpriteFrost   g_sprite_frost[FIGHTERS];
static BattleSpriteStatic  g_sprite_static[FIGHTERS];
static BattleSpriteWet     g_sprite_wet[FIGHTERS];
static BattleSpriteShadow  g_sprite_shadow[FIGHTERS];
static BattleIceDebris     g_ice_debris[BATTLE_ICE_DEBRIS_MAX];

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
enum { ICE_CHUNKS_BASE = 6 };

static float res_hash01(u32 seed, u32 salt)
{
    u32 h = seed ^ (salt * 0x9E3779B9u);
    h ^= h >> 16;
    h *= 0x85EBCA6Bu;
    h ^= h >> 13;
    h *= 0xC2B2AE35u;
    h ^= h >> 16;
    return (float)(h & 0x00FFFFFFu) * (1.0f / 16777216.0f);
}

static void emit_masked_px(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                           float x, float y, float pw, float ph,
                           float r, float g, float b, float a, float add,
                           uint8_t layer_mask, bool dither)
{
    if (*out_count >= max_count || a <= 0.01f || pw < 0.5f || ph < 0.5f) {
        return;
    }
    out[(*out_count)++] = (nshvc_particle){
        .x = floorf(x),
        .y = floorf(y),
        .size = 1.0f,
        .r = r, .g = g, .b = b,
        .alpha = ls_clampf(a, 0.0f, 1.0f),
        .additivity = ls_clampf(add, 0.0f, 1.0f),
        .vx = floorf(pw + 0.5f),
        .vy = floorf(ph + 0.5f),
        .shape = NSHVC_PARTICLE_PIXEL,
        .layer_mask = layer_mask,
        .softness = dither ? -1.0f : 0.0f
    };
}

static void emit_floor_px(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                          float x, float y, float pw, float ph,
                          float r, float g, float b, float a, float add, bool dither)
{
    emit_masked_px(out, out_count, max_count, x, y, pw, ph, r, g, b, a, add,
                   BFX_FLOOR_MASK, dither);
}

void lp_battle_reset(void)
{
    memset(g_residues, 0, sizeof g_residues);
    memset(&g_bg_frost, 0, sizeof g_bg_frost);
    memset(g_sprite_frost, 0, sizeof g_sprite_frost);
    memset(g_sprite_static, 0, sizeof g_sprite_static);
    memset(g_sprite_wet, 0, sizeof g_sprite_wet);
    memset(g_sprite_shadow, 0, sizeof g_sprite_shadow);
    memset(g_ice_debris, 0, sizeof g_ice_debris);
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
static int sprite_frost_shake_dx(const BattleSpriteFrost *sf)
{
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

/* Visual-only high-frequency electrocution micro-shake while a struck enemy is shocked
   (zero gameplay state mutated). */
static void sprite_static_shake(const BattleSpriteStatic *ss, int *out_dx, int *out_dy)
{
    if (!ss->active || ss->age < 0.0f || ss->age >= ss->life) {
        return;
    }
    float u = ss->age / fmaxf(ss->life, 0.08f);
    int step = (int)floorf(ss->age * 36.0f);
    /* Tapering final 25% drops to half duty cycle so the shock settles cleanly. */
    if (u > 0.78f && ((step & 2) != 0)) {
        return;
    }
    *out_dx += (step & 1) ? 1 : -1;
    if (u < 0.65f && ((step & 3) == 1)) {
        *out_dy += -1;
    }
}

void lighting_particles_battle_adjust_sprites(nshvc_sprite *list, uint32_t count)
{
    if (list == NULL || count == 0) {
        return;
    }
    int dx_per_f[FIGHTERS];
    int dy_per_f[FIGHTERS];
    bool any = false;
    for (int f = 0; f < FIGHTERS; f++) {
        dx_per_f[f] = sprite_frost_shake_dx(&g_sprite_frost[f]);
        dy_per_f[f] = 0;
        sprite_static_shake(&g_sprite_static[f], &dx_per_f[f], &dy_per_f[f]);
        if (dx_per_f[f] != 0 || dy_per_f[f] != 0) {
            any = true;
        }
    }
    if (!any) {
        return;
    }

    uint8_t shifted[256];
    uint32_t lim = (count < 256u) ? count : 256u;
    memset(shifted, 0, lim);

    int off_x = field_slide_x + view.margin;
    int off_y = field_slide_y + picture_rows_above();

    for (int f = 0; f < FIGHTERS; f++) {
        int dx = dx_per_f[f];
        int dy = dy_per_f[f];
        if (dx == 0 && dy == 0) {
            continue;
        }
        const BattleFigure *fig = &figures[f];
        if (!fig->present || fig->hiding != FIGURE_SEEN || fig->sprite_count == 0) {
            continue;
        }
        const Mover *mv = figure_mover((u8)f);
        int bx = mv->x + fig->shift_x + off_x;
        int by = mv->y + fig->shift_y + off_y;

        for (unsigned s = 0; s < fig->sprite_count; s++) {
            int tx = bx + fig->sprites[s].x;
            int ty = by + fig->sprites[s].y;
            u16 tile = fig->sprites[s].tile;
            for (uint32_t i = 0; i < lim; i++) {
                if (!shifted[i] && list[i].tile == tile && list[i].x == tx && list[i].y == ty) {
                    list[i].x += dx;
                    list[i].y += dy;
                    shifted[i] = 1;
                    break;
                }
            }
        }
    }
}

static void spawn_ice_debris_from_sprite(uint8_t fighter, u32 seed)
{
    int min_x = 0, max_x = 0, min_y = 0, max_y = 0;
    if (!ls_battle_figure_bounds(fighter, &min_x, &max_x, &min_y, &max_y)) {
        return;
    }
    float x0 = (float)(min_x + view.margin);
    float y0 = (float)(min_y + picture_rows_above());
    float w  = (float)(max_x - min_x + 1);
    float h  = (float)(max_y - min_y + 1);
    if (w < 4.0f || h < 4.0f) {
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
                    + (res_hash01(seed, 390u + (u32)i) - 0.5f) * 0.55f;
        float ct = cosf(theta);
        float st = sinf(theta);
        float base_r = w * 0.34f;
        float limit_r = base_r + ICE_MAX_RAD;
        float body_r = w * (0.14f + res_hash01(seed, 400u + (u32)i) * 0.20f);
        float gx = cx + ct * body_r;
        float gz = st * (body_r * 0.65f);
        float u_y = 0.16f + res_hash01(seed, 420u + (u32)i) * 0.64f;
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
        SimParticle *pt = lp_alloc();
        float ang = (6.2831853f * ((float)k + 0.5f) / 5.0f) + lp_rand_range(-0.3f, 0.3f);
        float dust_spd = ICE_OUT_VX * 0.70f;
        pt->screen_space = true;
        pt->emitter_idx = -1;
        pt->kind = PARTICLE_KIND_BATTLE;
        pt->shape = NSHVC_PARTICLE_PIXEL;
        pt->layer_mask = NSHVC_LIGHT_ALL;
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
        pt->u.battle.elem = BATTLE_FX_ICE;
        pt->u.battle.sub_type = BFX_SUB_FROST_FLAKE;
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
        SimParticle *pt = lp_alloc();
        float ang = lp_rand_range(0.0f, 6.2831853f);
        float rad = sqrtf(lp_rand01());
        pt->screen_space = true;
        pt->emitter_idx = -1;
        pt->kind = PARTICLE_KIND_BATTLE;
        pt->shape = NSHVC_PARTICLE_PIXEL;
        /* Keep most flakes on the environment/floor plane, with a few airy front specks. */
        pt->layer_mask = (i % 3 == 0) ? NSHVC_LIGHT_ALL : BFX_FLOOR_MASK;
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
        pt->u.battle.elem = BATTLE_FX_ICE;
        pt->u.battle.sub_type = BFX_SUB_FROST_FLAKE;
        pt->u.battle.ax = 0.0f;
        pt->u.battle.ay = 0.8f;
        pt->u.battle.drag = 0.65f;
        pt->u.battle.swirl_amp = lp_rand_range(5.5f, 10.5f);
        pt->u.battle.swirl_omega = lp_rand_range(2.4f, 4.6f);
    }
}

static float fire_burn_radius_mod(u32 seed, float ang)
{
    float p1 = res_hash01(seed, 301u) * 6.2831853f;
    float p2 = res_hash01(seed, 302u) * 6.2831853f;
    float m = 1.0f + 0.19f * sinf(2.0f * ang + p1) + 0.13f * cosf(3.0f * ang + p2);
    return ls_clampf(m, 0.72f, 1.30f);
}

/* Computes non-uniform directional burn progress along angle ang: different sides of a
   burn patch ignite at staggered times and propagate outward at distinct burn rates so
   one tongue surges ahead and cools while another side keeps creeping outward. */
static void fire_local_burn(u32 seed, float ang, float jitter_mul, float eff_age,
                            float base_dur, float *out_front, float *out_finish_t)
{
    float ph1 = res_hash01(seed, 311u) * 6.2831853f;
    float ph2 = res_hash01(seed, 312u) * 6.2831853f;
    float ph3 = res_hash01(seed, 313u) * 6.2831853f;
    float dur_mul = 1.0f
                  + 0.44f * sinf(ang + ph1)
                  + 0.26f * cosf(2.0f * ang + ph2)
                  + 0.15f * sinf(3.0f * ang + ph3);
    dur_mul = ls_clampf(dur_mul * jitter_mul, 0.48f, 1.72f);

    /* Fast-burning direction catches immediately; slower sides lag slightly behind. */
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

static void spawn_fire_smoke_particle(float x, float y, uint8_t smoke_mode,
                                      float base_alpha, bool back_layer)
{
    if (smoke_mode == 255u || base_alpha <= 0.02f) {
        return;
    }
    SimParticle *pt = lp_alloc();
    bool is_steam = (smoke_mode == 2u);
    pt->screen_space = true;
    pt->emitter_idx = -1;
    pt->kind = PARTICLE_KIND_BATTLE;
    pt->shape = NSHVC_PARTICLE_PIXEL;
    pt->layer_mask = back_layer ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL;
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
    pt->u.battle.elem = BATTLE_FX_FIRE;
    pt->u.battle.sub_type = BFX_SUB_FIRE_SMOKE;
    pt->u.battle.ax = lp_rand_range(-1.5f, 2.8f);
    pt->u.battle.ay = is_steam ? -6.5f : -3.4f;
    pt->u.battle.drag = lp_rand_range(is_steam ? 1.15f : 0.90f, is_steam ? 1.55f : 1.30f);
    pt->u.battle.swirl_amp = lp_rand_range(is_steam ? 5.2f : 4.2f, is_steam ? 9.8f : 8.2f);
    pt->u.battle.swirl_omega = lp_rand_range(1.6f, 2.9f);
}

static void spawn_fire_ember_particle(float x, float y, float tier, float life_mul,
                                      bool burst_spark, bool back_layer)
{
    SimParticle *pt = lp_alloc();
    float t_w = ls_clampf(tier, 0.0f, 1.0f);
    float lm = ls_clampf(life_mul, 0.30f, 1.40f);
    pt->screen_space = true;
    pt->emitter_idx = -1;
    pt->kind = PARTICLE_KIND_BATTLE;
    pt->shape = NSHVC_PARTICLE_PIXEL;
    pt->layer_mask = back_layer ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL;
    pt->variant = (uint8_t)(lp_rand01() * 4.0f);
    pt->phase = lp_rand_range(0.0f, 6.2831853f);
    pt->x = x;
    pt->y = y;
    pt->spawn_x = x;
    pt->spawn_y = y;
    pt->alpha = 0.99f;
    pt->u.battle.elem = BATTLE_FX_FIRE;
    pt->u.battle.sub_type = BFX_SUB_FIRE_EMBER;

    if (burst_spark) {
        /* Energetic rising spark popping upward off impact or fresh ignition edge. */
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
        /* Lingering buoyant air ember: lifts cleanly into mid/upper arena air, slows via drag,
           and drifts lazily across the battlefield on warm updrafts. */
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

static void spawn_lightning_spark_particle(float x, float y, float tier, float life_mul,
                                           bool upward_snap, bool ethereal, bool dark_outline,
                                           bool back_layer)
{
    SimParticle *pt = lp_alloc();
    float t_w = ls_clampf(tier, 0.0f, 1.0f);
    float lm = ls_clampf(life_mul, 0.45f, 1.40f);
    float ang = lp_rand_range(0.0f, 6.2831853f);
    /* Fast ballistic projectile launch outward & upward with true parabolic gravity arc! */
    float spd = lp_rand_range(54.0f, 108.0f + 22.0f * t_w);
    pt->screen_space = true;
    pt->emitter_idx = -1;
    pt->kind = PARTICLE_KIND_BATTLE;
    pt->shape = NSHVC_PARTICLE_PIXEL;
    pt->layer_mask = back_layer ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL;
    /* variant: 4/6 = snow cobalt/violet; 5 = burning-nitrogen violet-magenta plasma;
       3 = white-gold arc weld spark; 0..2 = electric cyan/white */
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
    pt->u.battle.elem = BATTLE_FX_LIGHTNING;
    pt->u.battle.sub_type = BFX_SUB_LIGHTNING_SPARK;

    if (ethereal) {
        /* Weightless rapid radial projectile darts curving lightly upward on Ethereal. */
        pt->vx = cosf(ang) * spd * 0.78f;
        pt->vy = sinf(ang) * spd * 0.42f - lp_rand_range(26.0f, 54.0f);
        pt->life = lp_rand_range(0.32f, 0.58f) * lm;
        pt->u.battle.ax = 0.0f;
        pt->u.battle.ay = 18.0f;
        pt->u.battle.drag = 1.6f;
        pt->u.battle.swirl_amp = 0.0f;
        pt->u.battle.swirl_omega = 0.0f;
    } else if (upward_snap) {
        /* Steep upward ricochet projectile shower bouncing high off insulated Stone! */
        pt->vx = cosf(ang) * spd * 0.62f;
        pt->vy = -lp_rand_range(58.0f, 108.0f);
        pt->life = lp_rand_range(0.28f, 0.52f) * lm;
        pt->u.battle.ax = 0.0f;
        pt->u.battle.ay = 210.0f;
        pt->u.battle.drag = 1.05f;
        pt->u.battle.swirl_amp = 0.0f;
        pt->u.battle.swirl_omega = 0.0f;
    } else {
        /* Crisp parabolic electric spark shower ejected outward from the discharge epicenter. */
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
    SimParticle *pt = lp_alloc();
    float t_w = ls_clampf(tier, 0.0f, 1.0f);
    pt->screen_space = true;
    pt->emitter_idx = -1;
    pt->kind = PARTICLE_KIND_BATTLE;
    pt->shape = NSHVC_PARTICLE_PIXEL;
    pt->layer_mask = back_layer ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL;
    if (surface == BATTLE_SURFACE_ICE_SNOW) {
        pt->variant = (lp_rand01() < 0.48f) ? 5u : 3u;
    } else if (surface == BATTLE_SURFACE_ETHEREAL) {
        pt->variant = (lp_rand01() < 0.56f) ? 4u : 2u;
    } else {
        /* Mix of burning-nitrogen violet plasma motes (~44%) and warm incandescent gold/amber embers. */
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
    pt->u.battle.elem = BATTLE_FX_LIGHTNING;
    pt->u.battle.sub_type = BFX_SUB_LIGHTNING_EMBER;
    pt->u.battle.ax = lp_rand_range(-2.0f, 3.0f);
    pt->u.battle.ay = -lp_rand_range(3.5f, 6.5f);
    pt->u.battle.drag = lp_rand_range(1.35f, 1.95f);
    pt->u.battle.swirl_amp = lp_rand_range(6.5f, 12.5f);
    pt->u.battle.swirl_omega = lp_rand_range(1.8f, 3.4f);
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
    SimParticle *pt = lp_alloc();
    const WaterSurfaceProfile *wp = water_surface_profile(surface);
    float t_w = ls_clampf(tier, 0.0f, 1.0f);
    pt->screen_space = true;
    pt->emitter_idx = -1;
    pt->kind = PARTICLE_KIND_BATTLE;
    pt->shape = NSHVC_PARTICLE_PIXEL;
    pt->layer_mask = back_layer ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL;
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
    pt->u.battle.elem = BATTLE_FX_ICE;
    pt->u.battle.sub_type = BFX_SUB_WATER_DROPLET;

    if (drip) {
        /* Tiny glistening drop falling straight off a soaked enemy sprite onto its boots. */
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
        /* Weightless pearlescent mist droplets drifting outward and rising gently. */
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
        /* Crisp compact low-arc splash crown erupting right as a scatter puddle lands! */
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
        /* Focused parabolic splash droplets arcing crisply around struck targets! */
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
    SimParticle *pt = lp_alloc();
    float t_w = ls_clampf(tier, 0.0f, 1.0f);
    pt->screen_space = true;
    pt->emitter_idx = -1;
    pt->kind = PARTICLE_KIND_BATTLE;
    pt->shape = NSHVC_PARTICLE_PIXEL;
    pt->layer_mask = back_layer ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL;
    pt->variant = grit ? 2u : (uint8_t)(lp_rand01() < 0.52f ? 0u : 1u);
    pt->phase = lp_rand_range(0.0f, 6.2831853f);
    pt->x = x;
    pt->y = y;
    pt->spawn_x = x;
    pt->spawn_y = y;
    pt->u.battle.elem = BATTLE_FX_SHADOW;
    pt->u.battle.sub_type = BFX_SUB_SHADOW_WISP;

    if (grit) {
        /* Anti-gravity dust/stone grit briefly hovering upward before falling softly. */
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
        /* Ink-black / deep-violet umbral miasma curling upward off the void rift. */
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
    SimParticle *pt = lp_alloc();
    float t_w = ls_clampf(tier, 0.0f, 1.0f);
    pt->screen_space = true;
    pt->emitter_idx = -1;
    pt->kind = PARTICLE_KIND_BATTLE;
    pt->shape = NSHVC_PARTICLE_PIXEL;
    pt->layer_mask = back_layer ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL;
    float r01 = lp_rand01();
    pt->variant = (r01 < (ethereal ? 0.44f : 0.30f)) ? 0u : ((r01 < 0.78f) ? 1u : 2u);
    pt->phase = lp_rand_range(0.0f, 6.2831853f);
    pt->x = x;
    pt->y = y;
    pt->spawn_x = x;
    pt->spawn_y = y;
    /* Pull gently inward toward rift epicenter while levitating upward (void gravity!). */
    float dx = cx - x;
    float dy = cy - y;
    float d = hypotf(dx, dy);
    float pull = (d > 2.0f) ? lp_rand_range(6.0f, 16.0f) : 0.0f;
    pt->vx = (d > 2.0f ? (dx / d) * pull : 0.0f) + lp_rand_range(-5.0f, 5.0f);
    pt->vy = (d > 2.0f ? (dy / d) * (pull * 0.35f) : 0.0f) - lp_rand_range(14.0f, 28.0f + 6.0f * t_w);
    pt->life = lp_rand_range(0.95f, 1.65f);
    pt->size = 1.0f;
    pt->alpha = 0.96f;
    pt->u.battle.elem = BATTLE_FX_SHADOW;
    pt->u.battle.sub_type = BFX_SUB_SHADOW_MOTE;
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

    /* 1. Fast ballistic projectile sparks ejected outward from the discharge epicenter. */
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

    /* 2. Floating incandescent embers & burning-nitrogen plasma motes drifting lazily upward. */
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

    /* 3. Brief ozone / singe puff at strike point on combustible or dusty surfaces only. */
    if (lp->ozone_mode != 255u) {
        int wisps = (count >= 10) ? 2 : 1;
        for (int w = 0; w < wisps; w++) {
            float ang = lp_rand_range(0.0f, 6.2831853f);
            float rad = sqrtf(lp_rand01()) * 0.40f;
            spawn_fire_smoke_particle(x + cosf(ang) * (rx * rad),
                                      y + sinf(ang) * (ry * rad) - lp_rand_range(2.0f, 6.0f),
                                      lp->ozone_mode, 0.38f, false);
        }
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

    /* Mix of immediate rising sparks and longer-lived floating mid-air embers.
       On ice/snow, embers snuff out almost immediately while flash-steam erupts instead. */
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

    /* Initial curling smoke / dusty ash / billowing steam plumes by surface material. */
    if (sp->smoke_mode != 255u) {
        int smoke_n = (sp->smoke_mode == 2u) ? ((count >= 10) ? 14 : 9)
                    : ((count >= 10) ? 6 : 4);
        for (int s = 0; s < smoke_n; s++) {
            float ang = lp_rand_range(0.0f, 6.2831853f);
            float rad = sqrtf(lp_rand01()) * 0.72f * reach;
            bool back_l = (sinf(ang) < -0.20f) && (lp_rand01() < 0.35f);
            spawn_fire_smoke_particle(x + cosf(ang) * (rx * rad),
                                      y + sinf(ang) * (ry * rad) - lp_rand_range(2.0f, 8.0f),
                                      sp->smoke_mode, sp->smoke_alpha, back_l);
        }
    }
}

void lighting_particles_battle_residue(const BattleGroundResidueDesc *desc)
{
    if (desc == NULL || desc->kind == BATTLE_RESIDUE_NONE) {
        return;
    }

    float rx = (desc->rx > 2.0f) ? desc->rx : (desc->satellite ? 9.0f : 16.0f);
    float ry = (desc->ry > 1.5f) ? desc->ry : (rx * 0.42f);
    float life = desc->satellite ? lp_rand_range(1.75f, 2.05f) : 2.20f;
    if (desc->kind == BATTLE_RESIDUE_FIRE) {
        const FireSurfaceProfile *sp = fire_surface_profile(desc->surface);
        life = desc->satellite ? (sp->patch_life * lp_rand_range(0.76f, 0.88f)) : sp->patch_life;
    } else if (desc->kind == BATTLE_RESIDUE_LIGHTNING) {
        const LightningSurfaceProfile *lp = lightning_surface_profile(desc->surface);
        life = desc->satellite ? (lp->patch_life * lp_rand_range(0.72f, 0.88f)) : lp->patch_life;
    } else if (desc->kind == BATTLE_RESIDUE_WATER) {
        const WaterSurfaceProfile *wp = water_surface_profile(desc->surface);
        life = desc->satellite ? (wp->patch_life * lp_rand_range(0.74f, 0.92f)) : wp->patch_life;
    } else if (desc->kind == BATTLE_RESIDUE_SHADOW) {
        const ShadowSurfaceProfile *sp = shadow_surface_profile(desc->surface);
        life = desc->satellite ? (sp->patch_life * lp_rand_range(0.70f, 0.86f)) : sp->patch_life;
    }
    float merge_r = desc->satellite ? 10.0f : 14.0f;

    /* Refresh an existing nearby residue of the same element instead of double-stacking. */
    int slot = -1;
    for (int i = 0; i < BATTLE_RESIDUES_MAX; i++) {
        if (g_residues[i].active && g_residues[i].kind == desc->kind) {
            float dx = g_residues[i].x - desc->x;
            float dy = g_residues[i].y - desc->y;
            if (dx * dx + dy * dy <= merge_r * merge_r) {
                /* Never downgrade a primary under-enemy patch into a smaller satellite. */
                if (!g_residues[i].satellite && desc->satellite) {
                    return;
                }
                slot = i;
                break;
            }
        }
    }
    if (slot < 0) {
        for (int i = 0; i < BATTLE_RESIDUES_MAX; i++) {
            if (!g_residues[i].active) {
                slot = i;
                break;
            }
        }
    }
    if (slot < 0) {
        /* Prefer evicting an older satellite before evicting a primary target patch. */
        float best_score = -1.0f;
        slot = 0;
        for (int i = 0; i < BATTLE_RESIDUES_MAX; i++) {
            float u = g_residues[i].life > 0.001f ? (g_residues[i].age / g_residues[i].life) : 1.0f;
            float score = u + (g_residues[i].satellite ? 1.5f : 0.0f);
            if (score > best_score) {
                best_score = score;
                slot = i;
            }
        }
    }

    u32 seed = ((u32)(int)floorf(desc->x * 13.0f) * 2654435761u)
             ^ ((u32)(int)floorf(desc->y * 31.0f) * 2246822519u)
             ^ ((u32)(lp_rand01() * 65535.0f) * 3266489917u)
             ^ (desc->satellite ? 0x5A7E117Eu : 0x1CE0F00Du);
    if (seed == 0) seed = 0x1CE0F00Du;

    g_residues[slot] = (BattleGroundResidue){
        .active = true,
        .satellite = desc->satellite,
        .kind = desc->kind,
        .surface = desc->surface,
        .x = desc->x,
        .y = desc->y,
        .rx = rx,
        .ry = ry,
        .age = 0.0f,
        .life = life,
        .delay = (desc->delay > 0.0f) ? desc->delay : 0.0f,
        .tier = ls_clampf(desc->tier, 0.0f, 1.0f),
        .ember_accum = 0.0f,
        .smoke_accum = 0.0f,
        .seed = seed
    };
}

void lp_battle_step(const ParticleStepCtx *ctx)
{
    if (!ctx->battle) {
        return;
    }
    for (int i = 0; i < BATTLE_RESIDUES_MAX; i++) {
        if (!g_residues[i].active) {
            continue;
        }
        BattleGroundResidue *res = &g_residues[i];
        res->age += ctx->dt;
        if (res->age >= res->life + res->delay) {
            res->active = false;
            continue;
        }

        /* Continuously shed surface-adapted floating embers AND curling smoke/ash/steam puffs. */
        if (res->kind == BATTLE_RESIDUE_FIRE) {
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

            /* Smoldering smoke / dusty ash / white steam plumes curling up off the ground mark.
               Flash-steam on snow/ice erupts intensely right after impact and clears earlier to
               reveal the glistening meltwater puddle slowly refreezing. */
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
                        spawn_fire_smoke_particle(sx, sy, sp->smoke_mode, sp->smoke_alpha, back_l);
                    }
                }
            }
        } else if (res->kind == BATTLE_RESIDUE_LIGHTNING) {
            /* Shed crisp ballistic projectile sparks along the active wavefront (0..0.24s)
               plus 1-2 drifting floating embers as the current dissipates! */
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
        } else if (res->kind == BATTLE_RESIDUE_WATER) {
            /* Emit a crisp 2-3 droplet micro-splash crown right as each scattered puddle lands! */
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
        } else if (res->kind == BATTLE_RESIDUE_SHADOW) {
            /* Continuously curl dark umbral wisps and twinkling gravity starlight motes up
               out of the separate staggered sub-drains as the void fractures and seals shut. */
            const ShadowSurfaceProfile *sp = shadow_surface_profile(res->surface);
            float eff_age = res->age - res->delay;
            float shed_end = res->life * (res->satellite ? 0.64f : 0.82f);
            if (eff_age >= 0.0f && eff_age < shed_end) {
                float u_s = ls_clampf(eff_age / fmaxf(shed_end, 0.1f), 0.0f, 1.0f);
                float scale_sat = res->satellite ? 0.36f : 1.0f;
                float full_rx = res->rx * sp->reach_mul;
                float full_ry = res->ry * sp->reach_mul;

                /* Pick one of the off-center sub-drain focal points so wisps & motes track
                   where the split drains actually live instead of one dead-center point! */
                int n_dr = res->satellite ? 2 : 3;
                float base_a = res_hash01(res->seed, 912u) * 6.2831853f;
                int dk = (int)(lp_rand01() * (float)n_dr);
                if (dk >= n_dr) dk = n_dr - 1;
                float da = base_a + ((float)dk / (float)n_dr) * 6.2831853f
                         + (res_hash01(res->seed, 915u + (u32)dk) - 0.5f) * 0.55f;
                float dr = 0.48f + res_hash01(res->seed, 920u + (u32)dk) * 0.24f;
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
    }
    if (g_bg_frost.active) {
        g_bg_frost.age += ctx->dt;
        if (g_bg_frost.age >= g_bg_frost.life) {
            g_bg_frost.active = false;
        }
    }
    for (int f = 0; f < FIGHTERS; f++) {
        BattleSpriteStatic *ss = &g_sprite_static[f];
        if (ss->active) {
            ss->age += ctx->dt;
            if (ss->age >= ss->life) {
                ss->active = false;
            }
        }
    }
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
        /* Periodically drip tiny glistening water drops off soaked enemy sprites. */
        float u = ls_clampf(sw->age / fmaxf(sw->life, 0.2f), 0.0f, 1.0f);
        sw->drip_accum += (4.8f * (1.0f - u * 0.65f)) * ctx->dt;
        if (sw->drip_accum >= 1.0f) {
            sw->drip_accum -= 1.0f;
            int min_x = 0, max_x = 0, min_y = 0, max_y = 0;
            if (ls_battle_figure_bounds((uint8_t)f, &min_x, &max_x, &min_y, &max_y)) {
                float sx = (float)(min_x + view.margin)
                         + lp_rand_range(0.18f, 0.82f) * (float)(max_x - min_x + 1);
                float sy = (float)(min_y + picture_rows_above())
                         + lp_rand_range(0.28f, 0.72f) * (float)(max_y - min_y + 1);
                float fy = (float)(max_y + 1 + picture_rows_above()) + lp_rand_range(-1.0f, 2.0f);
                spawn_water_droplet_particle(sx, sy, fy, 0.5f, sw->surface, false, true, false);
            }
        }
    }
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
        /* Periodically peel tiny dark umbral wisps off shadow-struck enemy silhouettes. */
        float u = ls_clampf(sh->age / fmaxf(sh->life, 0.2f), 0.0f, 1.0f);
        sh->wisp_accum += (4.2f * (1.0f - u * 0.65f)) * ctx->dt;
        if (sh->wisp_accum >= 1.0f) {
            sh->wisp_accum -= 1.0f;
            int min_x = 0, max_x = 0, min_y = 0, max_y = 0;
            if (ls_battle_figure_bounds((uint8_t)f, &min_x, &max_x, &min_y, &max_y)) {
                float sx = (float)(min_x + view.margin)
                         + lp_rand_range(0.16f, 0.84f) * (float)(max_x - min_x + 1);
                float sy = (float)(min_y + picture_rows_above())
                         + lp_rand_range(0.18f, 0.76f) * (float)(max_y - min_y + 1);
                spawn_shadow_wisp_particle(sx, sy, 0.5f, false, false);
            }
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
        emit_masked_px(out, out_count, max_count,
                       px, py, 2.0f, 1.0f,
                       0.78f, 0.92f, 1.00f, 0.78f * fade, 0.16f, layer_mask, false);
        emit_masked_px(out, out_count, max_count,
                       px + (flip ? 1.0f : 0.0f), py - 1.0f, 1.0f, 1.0f,
                       0.98f, 0.99f, 1.00f, 0.86f * fade, 0.28f, layer_mask, false);
        return;
    }

    switch (variant & 3) {
    case 0: {
        /* Variant 0: Broken angled shard lying on its side (~5x3px). */
        float w = (scale >= 0.85f) ? 4.0f : 3.0f;
        if (draw_shadow) {
            emit_masked_px(out, out_count, max_count,
                           px - 1.0f, py + 1.0f, w + 1.0f, 1.0f,
                           0.14f, 0.26f, 0.56f, 0.62f * fade, 0.0f, layer_mask, false);
        }
        emit_masked_px(out, out_count, max_count,
                       px + (flip ? -1.0f : 0.0f), py, w, 1.0f,
                       0.48f + 0.20f * flash, 0.70f + 0.18f * flash, 0.98f,
                       0.92f * fade, 0.12f, layer_mask, false);
        emit_masked_px(out, out_count, max_count,
                       px + (flip ? 0.0f : -1.0f), py - 1.0f, w - 1.0f, 1.0f,
                       0.84f + 0.12f * flash, 0.94f + 0.06f * flash, 1.00f,
                       0.95f * fade, 0.24f + 0.16f * flash, layer_mask, false);
        emit_masked_px(out, out_count, max_count,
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
            emit_masked_px(out, out_count, max_count,
                           px - 1.0f, py + 1.0f, bw + 1.0f, 1.0f,
                           0.14f, 0.26f, 0.56f, 0.64f * fade, 0.0f, layer_mask, false);
        }
        emit_masked_px(out, out_count, max_count,
                       px - 1.0f, py - (bh - 1.0f), bw, bh,
                       0.50f + 0.20f * flash, 0.72f + 0.18f * flash, 0.98f,
                       0.92f * fade, 0.12f, layer_mask, false);
        emit_masked_px(out, out_count, max_count,
                       px + (flip ? 0.0f : -1.0f), py - (bh - 1.0f), bw - 1.0f, bh - 1.0f,
                       0.84f + 0.12f * flash, 0.95f + 0.05f * flash, 1.00f,
                       0.95f * fade, 0.24f, layer_mask, false);
        emit_masked_px(out, out_count, max_count,
                       px + (flip ? 0.0f : -1.0f), py - (bh - 1.0f), 2.0f, 1.0f,
                       1.00f, 1.00f, 1.00f,
                       0.98f * fade, 0.44f + 0.18f * flash, layer_mask, false);
        break;
    }
    case 2: {
        /* Variant 2: Small chipped ice splinter/pebble (~2x2 or 3x2px). */
        float sw = (scale >= 0.75f) ? 3.0f : 2.0f;
        emit_masked_px(out, out_count, max_count,
                       px, py, sw, 1.0f,
                       0.48f + 0.20f * flash, 0.72f + 0.18f * flash, 0.98f,
                       0.88f * fade, 0.12f, layer_mask, false);
        emit_masked_px(out, out_count, max_count,
                       px + (flip ? 1.0f : 0.0f), py - 1.0f, (sw > 2.0f ? 2.0f : 1.0f), 1.0f,
                       0.98f, 0.99f, 1.00f,
                       0.95f * fade, 0.36f + 0.18f * flash, layer_mask, false);
        break;
    }
    default: {
        /* Variant 3: Medium fractured crystal chunk (~5x4px, wide grounded base). */
        float h = (scale >= 0.85f) ? 4.0f : 3.0f;
        if (draw_shadow) {
            emit_masked_px(out, out_count, max_count,
                           px - 2.0f, py + 1.0f, 5.0f, 1.0f,
                           0.14f, 0.26f, 0.56f, 0.64f * fade, 0.0f, layer_mask, false);
        }
        emit_masked_px(out, out_count, max_count,
                       px + (flip ? -2.0f : 0.0f), py - (h - 2.0f), 3.0f, h - 1.0f,
                       0.48f + 0.20f * flash, 0.70f + 0.18f * flash, 0.98f,
                       0.92f * fade, 0.12f, layer_mask, false);
        emit_masked_px(out, out_count, max_count,
                       px - 1.0f, py - (h - 1.0f), 2.0f, h,
                       0.86f + 0.10f * flash, 0.95f + 0.05f * flash, 1.00f,
                       0.95f * fade, 0.24f, layer_mask, false);
        emit_masked_px(out, out_count, max_count,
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

    float skew_x = (res_hash01(seed, 201u) - 0.5f) * 0.62f;
    float lobe_l = 0.80f + res_hash01(seed, 202u) * 0.42f;
    float lobe_r = 0.80f + res_hash01(seed, 203u) * 0.42f;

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
        float jit_l = (res_hash01(seed, 210u + (u32)r) - 0.5f) * 0.26f;
        float jit_r = (res_hash01(seed, 230u + (u32)r) - 0.5f) * 0.26f;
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
            emit_floor_px(out, out_count, max_count,
                          x0 + 1.0f, (float)ry1, fmaxf(2.0f, w - 2.0f), 1.0f,
                          0.58f + 0.16f * flash, 0.78f + 0.14f * flash, 1.00f,
                          0.28f * row_fade, 0.12f, false);
        }

        /* Crisp chilly snow-white frost blanket (smooth non-dithered alpha). */
        float alpha = (is_edge ? (ICE_FROST_ALPHA * 0.60f) : ICE_FROST_ALPHA) * row_fade;
        emit_floor_px(out, out_count, max_count,
                      x0, py, w, row_h,
                      0.88f + 0.12f * flash, 0.96f + 0.04f * flash, 1.00f,
                      alpha, 0.28f + 0.18f * flash, false);
    }

    /* Inner asymmetric bright snow-white frost core off-center inside the oval patch. */
    if (core_fade > 0.10f && rx >= 5.5f) {
        float icx = cx + (res_hash01(seed, 250u) - 0.5f) * (rx * 0.36f);
        float icy = cy + (res_hash01(seed, 251u) - 0.5f) * (ry * 0.30f);
        float iw1 = floorf(rx * (0.64f + res_hash01(seed, 252u) * 0.24f));
        float iw2 = floorf(iw1 * 0.62f);
        if (iw1 < 3.0f) iw1 = 3.0f;
        if (iw2 < 2.0f) iw2 = 2.0f;
        float off2 = floorf((res_hash01(seed, 253u) - 0.5f) * 3.0f);
        float ih = (ry >= 4.5f) ? 2.0f : 1.0f;

        emit_floor_px(out, out_count, max_count,
                      floorf(icx - 0.5f * iw1), floorf(icy), iw1, ih,
                      0.94f, 0.98f, 1.00f,
                      0.42f * core_fade, 0.32f + 0.18f * flash, false);
        emit_floor_px(out, out_count, max_count,
                      floorf(icx - 0.5f * iw2) + off2, floorf(icy) - 1.0f, iw2, 1.0f,
                      1.00f, 1.00f, 1.00f,
                      0.56f * core_fade, 0.36f + 0.16f * flash, false);
    }
}

/* Renders crisp 16-bit asymmetric oval snow-frost patches on the ground (primary targets
   receive dynamic falling broken ice pieces from the sprite shatter; satellites keep small
   scattered ice chips across the wider arena). */
static void emit_ice_residue(const BattleGroundResidue *res, int primary_count,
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
            float p_scale = (0.80f + res_hash01(res->seed, 22u) * 0.24f) * p_grow * (1.0f - 0.55f * melt_u);
            int base_var = (int)(res->seed % 4u);

            float ox0 = (res_hash01(res->seed, 20u) - 0.5f) * (rx * 0.85f);
            float oy0 = (res_hash01(res->seed, 21u) - 0.5f) * (ry * 0.70f);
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
            float gx = (res_hash01(res->seed, 72u) - 0.5f) * (rx * 1.45f);
            float gy = (res_hash01(res->seed, 76u) - 0.5f) * (ry * 1.20f);
            emit_floor_px(out, out_count, max_count,
                          cx + gx, cy + gy, 1.0f, 1.0f,
                          1.00f, 1.00f, 1.00f, 0.96f, 0.65f, false);
        }
    }
}

/* Emits broken ice chunks that detached from a shivering frosted enemy, arched through
   the air, bounced near their feet, and gradually shrink & melt away on the floor. */
static void emit_ice_debris(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                            int shake_x, int shake_y)
{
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
            /* Subtle ground-plane drop shadow directly below the falling chunk anchors its
               exact landing point on the oblique floor as elevation h drops to 0. */
            float sh_fade = ls_clampf(1.0f - d->h / 42.0f, 0.24f, 0.85f);
            float sh_w = (d->scale >= 0.85f && d->h < 14.0f) ? 3.0f : 2.0f;
            emit_floor_px(out, out_count, max_count,
                          px - 1.0f, gy + 1.0f, sh_w, 1.0f,
                          0.12f, 0.22f, 0.48f, 0.52f * sh_fade, 0.0f, false);

            /* Depth-aware layer: chunks shaken off the North/back side fall behind the
               enemy silhouette; front/side chunks fall in front over sprites. */
            uint8_t air_mask = (d->gz < -1.5f) ? BFX_FLOOR_MASK : NSHVC_LIGHT_ALL;
            emit_ice_piece(out, out_count, max_count,
                           px, py, d->scale, 1.0f, flash,
                           d->variant, d->flip, air_mask, false);
        } else {
            /* Settled on ground: shrinks cleanly and melts away without heavy dithering. */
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
            /* Brief 1x1 white ice twinkle on freshly landed chunks. */
            if (u < 0.65f && ((tick + (int)(d->seed & 7u)) % 7) == 0) {
                emit_floor_px(out, out_count, max_count,
                              px, gy - 1.0f, 1.0f, 1.0f,
                              1.00f, 1.00f, 1.00f, 0.95f * fade, 0.60f, false);
            }
        }
    }
}

/* Coats surrounding background scenery (cliffs, stone walls, pillars, ledges) in organic
   low-dither asymmetric oval snow-white frost patches with occasional scattered ice chips. */
static void emit_bg_frost(const BattleBgFrost *bg,
                          nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                          int shake_x, int shake_y)
{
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
        float jx = (res_hash01(bg->seed, 10u + (u32)i) - 0.5f) * 14.0f;
        float jy = (res_hash01(bg->seed, 30u + (u32)i) - 0.5f) * 10.0f;
        float lx = floorf(ls_clampf(cx + cl_dx[i] * rx * 0.94f + jx, arena_x0 + 8.0f, arena_x1 - 12.0f));
        float ly = floorf(ls_clampf(cy + cl_dy[i] * ry * 0.92f + jy, arena_y0 + 2.0f, arena_y1 - 8.0f));

        u32 pseed = bg->seed ^ ((u32)(i + 1) * 0x9E3779B9u);
        float prx = 5.5f + res_hash01(pseed, 1u) * 4.2f;
        float pry = 1.8f + res_hash01(pseed, 2u) * 0.9f;

        emit_asymmetric_frost_oval(out, out_count, max_count,
                                   lx, ly, prx, pry, pseed,
                                   core_fade * 0.90f, rim_fade * 0.85f,
                                   flash, 4);

        if ((i & 1) == 0 && u15 < 0.80f) {
            float chip_x = lx + (res_hash01(pseed, 4u) - 0.5f) * (prx * 1.1f);
            float chip_y = ly + (res_hash01(pseed, 5u) - 0.5f) * (pry * 0.8f);
            emit_ice_piece(out, out_count, max_count,
                           chip_x, chip_y, 0.72f * (0.55f + 0.45f * core_fade),
                           core_fade * 0.90f, flash, 2, (i & 2) != 0,
                           BFX_FLOOR_MASK, false);
        }

        if (bg->age < 1.35f && ((tick + i * 2) % 5) == 0) {
            emit_floor_px(out, out_count, max_count,
                          lx, ly, 1.0f, 1.0f,
                          1.00f, 1.00f, 1.00f,
                          0.96f * core_fade, 0.65f, false);
        }
    }
}

/* Coats active frosted fighters in clean low-dither OBJ-silhouette-masked ice & frost.
   Directly struck (encased) enemies wear clinging ice chunks & frost crust that micro-shake
   with their sprite for ~0.24s before breaking off into falling ground debris. */
static void emit_sprite_frosts(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                               int shake_x, int shake_y)
{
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
        int min_x = 0, max_x = 0, min_y = 0, max_y = 0;
        if (!ls_battle_figure_bounds((u8)f, &min_x, &max_x, &min_y, &max_y)) {
            continue;
        }

        int sdx = sprite_frost_shake_dx(sf);
        float x0 = (float)(min_x + view.margin + sdx - shake_x);
        float y0 = (float)(min_y + picture_rows_above() - shake_y);
        float w  = (float)(max_x - min_x + 1);
        float h  = (float)(max_y - min_y + 1);
        if (w < 2.0f || h < 2.0f) {
            continue;
        }

        if (sf->encased && !sf->shattered) {
            /* Encased & shivering phase (0.00s..0.24s): clean translucent ice glaze +
               crisp snow-white top frost cap + 3-5 clinging 2-tone faceted ice chunks. */
            float flash = ls_clampf(1.0f - sf->age / 0.14f, 0.0f, 1.0f);
            float crack_flash = (sf->age >= 0.17f) ? ls_clampf((sf->age - 0.17f) / 0.07f, 0.0f, 1.0f) : 0.0f;

            /* 1. Clean non-dithered translucent ice-white frost glaze across sprite silhouette. */
            emit_masked_px(out, out_count, max_count,
                           x0, y0, w, h,
                           0.86f, 0.95f, 1.00f,
                           0.34f + 0.14f * flash + 0.12f * crack_flash,
                           0.24f + 0.22f * crack_flash,
                           NSHVC_LIGHT_SPRITES, false);

            /* 2. Crisp snow-white frost crust along the head and shoulders. */
            float cap_h = ls_clampf(floorf(h * 0.34f + 0.5f), 3.0f, h);
            emit_masked_px(out, out_count, max_count,
                           x0, y0, w, cap_h,
                           0.97f, 0.99f, 1.00f,
                           0.48f + 0.14f * flash,
                           0.30f + 0.20f * crack_flash,
                           NSHVC_LIGHT_SPRITES, false);

            /* 3. Sculpted 2-tone ice chunks clinging directly to the enemy's silhouette. */
            int chunks = (w >= 34.0f) ? 5 : 3;
            for (int c = 0; c < chunks; c++) {
                float cx = x0 + (0.18f + res_hash01(sf->seed, 500u + (u32)c) * 0.64f) * w;
                float cy = y0 + (0.18f + res_hash01(sf->seed, 520u + (u32)c) * 0.58f) * h;
                emit_ice_piece(out, out_count, max_count,
                               cx, cy, (c == 0) ? 0.92f : 0.78f,
                               0.96f, flash + 0.5f * crack_flash,
                               c & 3, (c & 1) != 0,
                               NSHVC_LIGHT_SPRITES, false);
            }
        } else {
            /* Post-shatter lingering frost glaze (or gentle nearby chill): melts smoothly
               off the sprite with clean non-dithered translucent white alpha. */
            float drop_t = ICE_SHAKE_SEC - 0.03f;
            float rem_age = sf->encased ? (sf->age - drop_t) : sf->age;
            float rem_life = sf->encased ? 0.65f : sf->life;
            float fade = 1.0f - ls_clampf(rem_age / rem_life, 0.0f, 1.0f);
            float s = sf->strength * fade;
            if (s <= 0.03f) {
                continue;
            }
            emit_masked_px(out, out_count, max_count,
                           x0, y0, w, h,
                           0.90f, 0.97f, 1.00f,
                           (sf->encased ? 0.26f : 0.24f) * s,
                           0.20f,
                           NSHVC_LIGHT_SPRITES, false);
            float cap_h = ls_clampf(floorf(h * 0.30f + 0.5f), 2.0f, h);
            emit_masked_px(out, out_count, max_count,
                           x0, y0, w, cap_h,
                           0.98f, 1.00f, 1.00f,
                           (sf->encased ? 0.34f : 0.30f) * s,
                           0.26f,
                           NSHVC_LIGHT_SPRITES, false);
        }
    }
}

/* Helper: maps 0..1 burning rim heat to crisp SNES fiery orange-red / gold-orange color. */
static void fire_rim_color(float heat, bool hot_flare, float *r, float *g, float *b,
                           float *alpha, float *add)
{
    if (hot_flare && heat > 0.68f) {
        /* Brief bright warm gold-orange ignition crest (avoids blending with yellow-green grass). */
        *r = 1.00f; *g = 0.76f; *b = 0.22f;
        *alpha = 0.98f;
        *add = 0.90f;
    } else if (heat > 0.52f) {
        /* Vivid fiery orange consuming front. */
        float m = (heat - 0.52f) / 0.48f;
        *r = 1.00f; *g = 0.34f + 0.26f * m; *b = 0.05f + 0.05f * m;
        *alpha = 0.96f;
        *add = 0.78f + 0.10f * m;
    } else if (heat > 0.24f) {
        /* Smoldering molten red-orange ember rim. */
        float m = (heat - 0.24f) / 0.28f;
        *r = 0.90f + 0.10f * m; *g = 0.14f + 0.20f * m; *b = 0.03f;
        *alpha = 0.90f;
        *add = 0.36f + 0.34f * m;
    } else {
        /* Dying deep cherry-crimson coal. */
        *r = 0.72f; *g = 0.10f; *b = 0.02f;
        *alpha = 0.72f;
        *add = 0.18f;
    }
}

/* Draws an organic surface-adapted Fire ground mark:
   - Grass / Wood: uneven-rate consuming burn front with glowing rim + dark charred interior.
   - Dirt / Stone: compact non-propagating ash/soot deposit with brief impact warmth.
   - Metal: tight heat-tarnish halo with a superheated orange-red cooling steel core.
   - Ice / Snow: dark glossy wet slush thaw patch (zero soot/char) that smoothly refreezes. */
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

    float tilt = (res_hash01(seed, 101u) - 0.5f) * 2.4f;
    float asym_l = 0.82f + res_hash01(seed, 102u) * 0.34f;
    float asym_r = 0.82f + res_hash01(seed, 103u) * 0.34f;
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
            float jit_l = 0.84f + res_hash01(seed, 240u + (u32)i) * 0.34f;
            float jit_r = 0.84f + res_hash01(seed, 260u + (u32)i) * 0.34f;
            fire_local_burn(seed, ang_l, jit_l, eff_age, burn_dur, &front_l, &fin_l);
            fire_local_burn(seed, ang_r, jit_r, eff_age, burn_dur, &front_r, &fin_r);
        }

        float row_l = full_rx * front_l * profile * edge_taper * asym_l
                    * (0.84f + res_hash01(seed, 200u + (u32)i) * 0.32f);
        float row_r = full_rx * front_r * profile * edge_taper * asym_r
                    * (0.84f + res_hash01(seed, 220u + (u32)i) * 0.32f);
        float shift = v * tilt;
        float x0 = floorf(cx - row_l + shift + 0.5f);
        float x1 = floorf(cx + row_r + shift + 0.5f);
        float rw = x1 - x0;
        if (rw < 2.0f) {
            continue;
        }

        /* 1. Ground deposit band: deep char (grass/wood), dusty ash (dirt/stone),
              thin tarnish (metal), or dark wet melted slush (snow/ice). */
        float base_a = sp->soot_alpha * (is_edge ? 0.62f : 1.00f) * soot_fade;
        emit_floor_px(out, out_count, max_count,
                      x0, (float)ry0, rw, (float)bh,
                      sp->soot_r, sp->soot_g, sp->soot_b, base_a, 0.0f, false);

        /* 2. Interior thermal glow (superheated molten steel on metal; brief thermal core on others). */
        if (core_heat > 0.06f && !is_edge && rw >= 4.0f) {
            float w_frac = is_metal ? (0.54f + 0.36f * core_heat) : (0.36f + 0.20f * core_heat);
            float cw = floorf(rw * w_frac + 0.5f);
            float cx0 = floorf(x0 + 0.5f * (rw - cw) + 0.5f);
            float cr = is_metal ? (0.86f + 0.14f * core_heat) : 1.00f;
            float cg = is_metal ? (0.14f + 0.60f * core_heat) : (0.20f + 0.22f * core_heat);
            float cb = is_metal ? (0.03f + 0.22f * core_heat * core_heat) : 0.03f;
            float add = is_metal ? (0.90f * core_heat) : (0.42f * core_heat);
            emit_floor_px(out, out_count, max_count,
                          cx0, (float)ry0, cw, (float)bh,
                          cr, cg, cb, sp->core_heat_alpha * core_heat, add, false);
        }

        /* 3. Advancing consuming burn contour (grass/wood; brief impact edge on dirt; none on stone/metal/snow). */
        if (sp->rim_strength <= 0.02f) {
            continue;
        }
        if (is_edge) {
            int segs = (!sat && rw >= 9.0f) ? 2 : 1;
            float base_fin = is_top ? fin_top : fin_bot;
            for (int s = 0; s < segs; s++) {
                u32 hkey = (is_top ? 410u : 430u) + (u32)s;
                float seg_fin = (segs == 2) ? (0.5f * (base_fin + (s == 0 ? fin_l : fin_r))) : base_fin;
                float cool_d = (sat ? 0.52f : 0.78f) + res_hash01(seed, hkey) * (sat ? 0.38f : 0.58f);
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
                emit_floor_px(out, out_count, max_count,
                              sx0, sy, fmaxf(1.0f, sw), 1.0f,
                              r, g, b, a, add, false);
            }
        } else {
            for (int side = 0; side < 2; side++) {
                u32 hkey = 450u + (u32)(i * 2 + side);
                float side_fin = (side == 0) ? fin_l : fin_r;
                float cool_d = (sat ? 0.50f : 0.76f) + res_hash01(seed, hkey) * (sat ? 0.40f : 0.62f);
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
                emit_floor_px(out, out_count, max_count,
                              ex, (float)ry0, rim_w, (float)bh,
                              r, g, b, a, add, false);
            }
        }
    }
}

typedef struct SnowMeltLobe {
    float cx, cy;
    float rx, ry;
    u32   seed;
} SnowMeltLobe;

static void emit_snow_lobe_band(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                                const SnowMeltLobe *lb, float pad_x, float pad_y,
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
    float tilt = (res_hash01(lb->seed, 600u) - 0.5f) * 2.6f;

    for (int i = 0; i < bands; i++) {
        int ry0 = y0 + (i * h) / bands;
        int ry1 = y0 + ((i + 1) * h) / bands;
        int bh = ry1 - ry0;
        if (bh <= 0) continue;
        float v = ls_clampf(((float)ry0 + 0.5f * (float)bh - lb->cy) / fmaxf(ry, 1.0f), -0.95f, 0.95f);
        float prof = sqrtf(fmaxf(0.10f, 1.0f - v * v));
        float wob_l = 0.78f + res_hash01(lb->seed, 610u + (u32)i) * 0.44f;
        float wob_r = 0.78f + res_hash01(lb->seed, 620u + (u32)i) * 0.44f;
        float shift = v * tilt;
        float x0 = floorf(lb->cx - rx * prof * wob_l + shift + 0.5f);
        float x1 = floorf(lb->cx + rx * prof * wob_r + shift + 0.5f);
        float rw = x1 - x0;
        if (rw < 2.0f) continue;
        bool is_top = (i == 0);
        bool is_bot = (i == bands - 1);
        float ba = alpha * ((is_top || is_bot) ? 0.74f : 1.00f);
        emit_floor_px(out, out_count, max_count,
                      x0, (float)ry0, rw, (float)bh,
                      r, g, b, ba, 0.0f, dither);
        if (top_shadow && is_top && rw >= 4.0f) {
            emit_floor_px(out, out_count, max_count,
                          x0 + 1.0f, (float)ry0, rw - 2.0f, 1.0f,
                          0.10f, 0.20f, 0.36f, 0.28f * fade, 0.0f, false);
        }
    }
}

/* Emits a blotchy, varied-size melted-snow / wet-ice thaw cluster (zero harsh bars or soot):
   overlapping organic multi-lobe meltwater pools of varying size per target, soft dithered
   soaked-snow collars, scattered mini melt splatters, and subtle curved specular water glints. */
static void emit_snow_melt_puddle(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                                  float cx, float cy, float full_rx, float full_ry, u32 seed,
                                  float fade, float eff_age, int tick, bool sat)
{
    if (fade <= 0.04f || full_rx < 2.5f || full_ry < 1.2f) {
        return;
    }
    float melt_in = ls_clampf(0.45f + 0.55f * (eff_age / 0.28f), 0.45f, 1.0f);

    /* Per-pool organic size & aspect variation so every melted spot has its own scale/shape. */
    float size_var = sat ? (0.62f + res_hash01(seed, 650u) * 0.68f)
                         : (0.76f + res_hash01(seed, 650u) * 0.48f);
    float asp_var  = 0.86f + res_hash01(seed, 651u) * 0.30f;
    float base_rx = full_rx * melt_in * size_var * asp_var;
    float base_ry = full_ry * melt_in * size_var / sqrtf(asp_var);

    /* Build 2-3 overlapping offset lobes for an irregular blotchy melt silhouette. */
    SnowMeltLobe lobes[3];
    int n_lobes = sat ? ((size_var > 0.90f) ? 2 : 1) : 3;

    /* Main off-center core lobe */
    float main_ox = (res_hash01(seed, 652u) - 0.5f) * base_rx * 0.28f;
    float main_oy = (res_hash01(seed, 653u) - 0.5f) * base_ry * 0.24f;
    lobes[0] = (SnowMeltLobe){
        .cx = cx + main_ox,
        .cy = cy + main_oy,
        .rx = base_rx * (sat ? 0.92f : 0.78f),
        .ry = base_ry * (sat ? 0.92f : 0.80f),
        .seed = seed ^ 0x13579BDFu
    };

    if (n_lobes >= 2) {
        float ang1 = res_hash01(seed, 654u) * 6.2831853f;
        float dist1 = 0.44f + res_hash01(seed, 655u) * 0.30f;
        float sc1 = 0.52f + res_hash01(seed, 656u) * 0.34f;
        lobes[1] = (SnowMeltLobe){
            .cx = cx + cosf(ang1) * base_rx * dist1,
            .cy = cy + sinf(ang1) * base_ry * dist1,
            .rx = base_rx * sc1,
            .ry = base_ry * sc1 * (0.85f + res_hash01(seed, 657u) * 0.30f),
            .seed = seed ^ 0x2468ACE1u
        };
    }
    if (n_lobes >= 3) {
        float ang1 = res_hash01(seed, 654u) * 6.2831853f;
        float ang2 = ang1 + 2.05f + res_hash01(seed, 658u) * 1.95f;
        float dist2 = 0.48f + res_hash01(seed, 659u) * 0.34f;
        float sc2 = 0.36f + res_hash01(seed, 660u) * 0.30f;
        lobes[2] = (SnowMeltLobe){
            .cx = cx + cosf(ang2) * base_rx * dist2,
            .cy = cy + sinf(ang2) * base_ry * dist2,
            .rx = base_rx * sc2,
            .ry = base_ry * sc2 * (0.85f + res_hash01(seed, 661u) * 0.30f),
            .seed = seed ^ 0x369CF258u
        };
    }

    /* Pass 1: Soft dithered outer soaked-snow collar across all lobes so they fuse smoothly. */
    for (int l = 0; l < n_lobes; l++) {
        emit_snow_lobe_band(out, out_count, max_count, &lobes[l],
                            1.8f, 1.0f, (l == 0 && !sat) ? 4 : 3,
                            0.32f, 0.46f, 0.62f, 0.24f * fade, true, false, fade);
    }

    /* Pass 2: Translucent icy meltwater pool across all lobes (slightly varied depth per lobe). */
    for (int l = 0; l < n_lobes; l++) {
        float depth_mul = (l == 0) ? 1.00f : (0.82f + 0.16f * res_hash01(seed, 665u + (u32)l));
        emit_snow_lobe_band(out, out_count, max_count, &lobes[l],
                            0.0f, 0.0f, (l == 0 && !sat) ? 4 : 3,
                            0.16f, 0.34f, 0.54f, 0.34f * fade * depth_mul, false, (l == 0), fade);
    }

    /* Pass 3: 1-2 tiny detached melt splatters / mini slush puddles around the blotch perimeter. */
    int splats = sat ? 1 : 2;
    for (int s = 0; s < splats; s++) {
        float sa = res_hash01(seed, 670u + (u32)s) * 6.2831853f;
        float sd = 1.08f + res_hash01(seed, 675u + (u32)s) * 0.44f;
        float sx = floorf(cx + cosf(sa) * base_rx * sd + 0.5f);
        float sy = floorf(cy + sinf(sa) * base_ry * sd + 0.5f);
        float sw = (res_hash01(seed, 680u + (u32)s) > 0.45f) ? 4.0f : 3.0f;
        float sh = (sw >= 4.0f) ? 2.0f : 1.0f;
        emit_floor_px(out, out_count, max_count,
                      sx - floorf(sw * 0.5f), sy, sw, sh,
                      0.18f, 0.36f, 0.56f, 0.30f * fade, 0.0f, false);
    }

    /* Pass 4: Crisp curved specular water sheen on the primary lobe + gentle sparkle on a side lobe. */
    if (lobes[0].rx >= 4.0f && fade > 0.20f) {
        float shimmer = 0.78f + 0.22f * sinf((float)tick * 0.85f + (float)(seed & 7u));
        float gx = floorf(lobes[0].cx - lobes[0].rx * 0.40f + 0.5f);
        float gy = floorf(lobes[0].cy - lobes[0].ry * 0.26f + 0.5f);
        float gw = ls_clampf(floorf(lobes[0].rx * 0.34f + 0.5f), 2.0f, 4.0f);
        emit_floor_px(out, out_count, max_count,
                      gx, gy, gw, 1.0f,
                      0.92f, 0.99f, 1.00f, 0.56f * fade * shimmer, 0.32f, false);
        if (!sat && gw >= 3.0f) {
            emit_floor_px(out, out_count, max_count,
                          gx - 1.0f, gy + 1.0f, 2.0f, 1.0f,
                          0.84f, 0.96f, 1.00f, 0.38f * fade * shimmer, 0.20f, false);
        }
        if (n_lobes >= 2 && ((tick + (int)(seed & 3u)) % 3) != 0) {
            emit_floor_px(out, out_count, max_count,
                          floorf(lobes[1].cx - lobes[1].rx * 0.20f + 0.5f),
                          floorf(lobes[1].cy - lobes[1].ry * 0.15f + 0.5f),
                          (lobes[1].rx >= 5.0f) ? 2.0f : 1.0f, 1.0f,
                          0.94f, 0.99f, 1.00f, 0.50f * fade, 0.34f, false);
        }
    }
}

/* Emits a surface-adapted Fire ground reaction (consuming burn on grass/wood, ash deposit on
   dirt/stone, superheated steel glow on metal, melted thaw slush on snow/ice, or a clean
   luminous golden-amber heat-ripple on ethereal planes). */
static void emit_fire_residue(const BattleGroundResidue *res, int primary_count,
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

    /* Ethereal / Astral plane: ZERO dark soot; emit a clean, weightless luminous golden-amber
       radiant floor bloom + twin staggered expanding energy ripples dissolving into buoyant embers. */
    if (res->surface == BATTLE_SURFACE_ETHEREAL) {
        float dur = fmaxf(sp->core_heat_dur, 0.35f);
        if (eff_age >= dur) {
            return;
        }
        /* Warm golden-amber center floor shimmer fading out cleanly over the first 1.05s. */
        float bloom_u = ls_clampf(eff_age / (dur * 0.72f), 0.0f, 1.0f);
        if (bloom_u < 0.96f) {
            float bf = (1.0f - bloom_u) * (1.0f - bloom_u);
            float bw = floorf(full_rx * (0.95f + 0.35f * bloom_u) + 0.5f);
            float bh = floorf(full_ry * (0.85f + 0.25f * bloom_u) + 0.5f);
            emit_floor_px(out, out_count, max_count,
                          cx - floorf(bw * 0.5f), cy - floorf(bh * 0.5f), fmaxf(4.0f, bw), fmaxf(2.0f, bh),
                          1.00f, 0.68f, 0.20f, 0.42f * bf, 0.92f * bf, false);
        }
        /* Two staggered expanding luminous elliptical heat-ripples. */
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
                emit_floor_px(out, out_count, max_count,
                              ex - floorf(pw * 0.5f), ey, pw, ph,
                              1.00f, glint ? 0.90f : 0.62f, glint ? 0.46f : 0.14f,
                              0.94f * fade, 0.96f * fade, false);
            }
        }
        return;
    }

    float soot_fade = 1.0f - ls_clampf((u15 - (sat ? 0.54f : 0.62f)) / 0.38f, 0.0f, 1.0f);

    /* Ice / Snow: smooth recessed melted slush/water pool (zero harsh bars or soot). */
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

    /* 1. Surface-adapted ground mark (consuming burn, ash smudge, heated metal, or melted slush). */
    emit_consuming_scorch_oval(out, out_count, max_count,
                               cx, cy, full_rx, full_ry, res->seed, sp, res->surface,
                               soot_fade * (sat ? 0.90f : 1.00f), core_heat,
                               eff_age, burn_dur, tick, sat ? 4 : (crowded ? 5 : 6), sat);

    /* 1b. Settled pale-gray / warm-ash dust speckles over Dirt & Stone soot deposits so they
           read distinctly as settled ash rather than charred foliage. */
    if ((res->surface == BATTLE_SURFACE_DIRT || res->surface == BATTLE_SURFACE_STONE)
        && soot_fade > 0.14f) {
        int ash_n = sat ? 2 : 4;
        bool is_dirt = (res->surface == BATTLE_SURFACE_DIRT);
        for (int a = 0; a < ash_n; a++) {
            float aa = res_hash01(res->seed, 540u + (u32)a) * 6.2831853f;
            float ar = 0.22f + res_hash01(res->seed, 560u + (u32)a) * 0.56f;
            float ax = floorf(cx + cosf(aa) * (full_rx * ar) + 0.5f);
            float ay = floorf(cy + sinf(aa) * (full_ry * ar) + 0.5f);
            float aw = (a == 0 && !sat) ? 2.0f : 1.0f;
            emit_floor_px(out, out_count, max_count,
                          ax, ay, aw, 1.0f,
                          is_dirt ? 0.48f : 0.52f,
                          is_dirt ? 0.43f : 0.52f,
                          is_dirt ? 0.38f : 0.56f,
                          0.44f * soot_fade, 0.0f, false);
        }
    }

    /* 2. Lingering embedded glowing coals (longest on wood/grass, brief on dirt/stone, none on snow). */
    if (sp->coal_life > 0.05f && sp->coal_count > 0) {
        float coal_life = sat ? (sp->coal_life * 0.72f) : sp->coal_life;
        float coal_cool = 1.0f - ls_clampf(eff_age / coal_life, 0.0f, 1.0f);
        if (coal_cool > 0.10f) {
            int coals = sat ? ((sp->coal_count >= 3) ? 2 : 1)
                            : (crowded ? ((sp->coal_count + 1) / 2) : sp->coal_count);
            for (int c = 0; c < coals; c++) {
                float ca = res_hash01(res->seed, 500u + (u32)c) * 6.2831853f;
                float lfront = 1.0f;
                if (sp->propagates) {
                    fire_local_burn(res->seed, ca, 1.0f, eff_age, burn_dur, &lfront, NULL);
                }
                float cr = (0.16f + res_hash01(res->seed, 520u + (u32)c) * 0.52f) * lfront;
                float ox = cosf(ca) * (full_rx * cr);
                float oy = sinf(ca) * (full_ry * cr);
                bool flare = (((tick + c * 3 + (int)(res->seed & 7u)) % 5) == 0) && coal_cool > 0.28f;
                if (coal_cool < 0.28f && ((tick + c) & 1) != 0) {
                    continue;
                }
                emit_floor_px(out, out_count, max_count,
                              cx + ox, cy + oy, (flare && !sat && c == 0) ? 2.0f : 1.0f, 1.0f,
                              1.00f, flare ? 0.68f : (0.20f + 0.28f * coal_cool),
                              flare ? 0.16f : 0.04f,
                              0.94f * coal_cool, flare ? 0.78f : 0.44f, false);
            }
        }
    }
}

/* Draws a propagating & dissipating sub-span [t_start, t_end] of one 16-bit jagged lightning
   bolt between (x0,y0) and (x1,y1).
   level: 0 = hot thick main trunk (bright white core + subtle violet-blue corona),
          1 = primary fork (white-cyan core tapering to electric blue-violet),
          2 = fine terminal twig (crisp electric violet-blue / cyan tip).
   out_vx / out_vy (when non-NULL, array of length >= segs+1) receive the exact kink vertices
   so child forks branch cleanly off the exact parent vertex like a Tesla-coil tree! */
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
        float base_j = (res_hash01(seed, 710u + (u32)i) * 2.0f - 1.0f) * jitter * env;
        /* Subtle 1px high-frequency electrical tremor without breaking tree connectivity. */
        float trem = (res_hash01(seed ^ ((u32)(tick + 1) * 0x9E3779B9u), 720u + (u32)i) * 2.0f - 1.0f) * 0.65f;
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

        /* Position within the active traveling wave: 1.0 = hot advancing tip, 0.0 = dissolving tail. */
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
            /* Fine terminal twigs: ionized nitrogen violet-blue tips matching Tesla-coil discharge! */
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
            /* Main trunk: blazing white-lavender core; L1 forks: electric cyan-violet! */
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
                    emit_masked_px(out, out_count, max_count,
                                   px, py + 1.0f, pw, 1.0f,
                                   0.04f, 0.16f, 0.80f, 0.86f * seg_alpha, 0.0f, layer_mask, false);
                } else if (level == 0 && i < 2 && !dark_outline) {
                    /* Subtle nitrogen-violet plasma corona hugging the hot trunk near the center! */
                    emit_masked_px(out, out_count, max_count,
                                   px, py + 1.0f, pw, 1.0f,
                                   0.66f, 0.34f, 1.00f, 0.58f * seg_alpha, 0.78f, layer_mask, false);
                }
                emit_masked_px(out, out_count, max_count,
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
                    emit_masked_px(out, out_count, max_count,
                                   px + 1.0f, py, 1.0f, ph,
                                   0.04f, 0.16f, 0.80f, 0.86f * seg_alpha, 0.0f, layer_mask, false);
                } else if (level == 0 && i < 2 && !dark_outline) {
                    emit_masked_px(out, out_count, max_count,
                                   px + 1.0f, py, 1.0f, ph,
                                   0.66f, 0.34f, 1.00f, 0.58f * seg_alpha, 0.78f, layer_mask, false);
                }
                emit_masked_px(out, out_count, max_count,
                               px, py, 1.0f, ph,
                               cr, cg, cb, seg_alpha, add, layer_mask, false);
            }
        }
    }

    /* Crisp white-hot leader spark right at the advancing front while propagating! */
    if (drew_any && t_end < 0.96f && level < 2) {
        emit_masked_px(out, out_count, max_count,
                       floorf(tip_x + 0.5f), floorf(tip_y + 0.5f), 2.0f, 1.0f,
                       1.00f, 1.00f, 1.00f,
                       alpha, dark_outline ? 0.45f : 0.96f, layer_mask, false);
    }
}

/* Emits a center-out hierarchical 3-level dendritic Lightning discharge (matching a Tesla-coil
   branching tree!) that propagates rapidly from the bright epicenter, splits into recursive
   Level-1 forks and fine electric blue-violet Level-2 terminal twigs, dissipates cleanly, and
   leaves a subtle soft ionized after-glow (plus brief charred Lichtenberg roots on grass/wood/dirt). */
static void emit_lightning_residue(const BattleGroundResidue *res, int res_idx, int primary_count,
                                   nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                                   int shake_x, int shake_y)
{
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

    /* Generous dendritic tree reach radiating outward from the struck center. */
    float full_rx = ls_clampf(res->rx * 1.95f, 24.0f, 44.0f) * lp->reach_mul;
    float full_ry = ls_clampf(res->ry * 1.85f, 11.5f, 21.0f) * lp->reach_mul;

    /* 1. Subtle soft residual ionized after-glow right at the discharge epicenter!
          Starts as a bright white-cyan core flash during launch (0..0.22s), then settles into
          a gentle translucent ionized cyan-blue/violet floor after-glow fading over ~0.95s. */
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

    /* 2. Compact charred Lichtenberg imprint on Grass/Wood/Dirt/Stone: traces along the
          inner trunk directions as the strike hits, then gently fades after the bolts vanish. */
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
                float rw = floorf(2.0f * srx * prof * (0.78f + 0.30f * res_hash01(res->seed, 730u + (u32)b)) + 0.5f);
                float offx = (res_hash01(res->seed, 735u + (u32)b) - 0.5f) * 2.0f;
                float ry0 = floorf(cy + v * sry + 0.5f);
                emit_floor_px(out, out_count, max_count,
                              cx - floorf(rw * 0.5f) + floorf(offx), ry0, fmaxf(3.0f, rw), 1.0f,
                              lp->scorch_r, lp->scorch_g, lp->scorch_b,
                              lp->scorch_alpha * sc_fade * (b == 1 ? 0.90f : 0.56f), 0.0f, (b != 1));
            }
            if (!is_stone) {
                int roots = (res->surface == BATTLE_SURFACE_GRASS) ? 4 : 3;
                for (int r_i = 0; r_i < roots; r_i++) {
                    float base_a = ((float)r_i / (float)roots) * 6.2831853f
                                 + (res_hash01(res->seed, 740u + (u32)r_i) - 0.5f) * 0.58f;
                    float mid_r = 0.34f * sc_grow;
                    float tip_r = 0.56f * sc_grow;
                    float kink_a = base_a + (res_hash01(res->seed, 758u + (u32)r_i) - 0.5f) * 0.68f;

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
                                emit_floor_px(out, out_count, max_count,
                                              fminf(xa, xb), py, fmaxf(1.0f, fabsf(xb - xa) + 1.0f), 1.0f,
                                              lp->scorch_r, lp->scorch_g, lp->scorch_b,
                                              sa, 0.0f, false);
                            } else {
                                float ya = floorf(ay + sdy * t0 + 0.5f);
                                float yb = floorf(ay + sdy * t1 + 0.5f);
                                float px = floorf(ax + sdx * (0.5f * (t0 + t1)) + 0.5f);
                                emit_floor_px(out, out_count, max_count,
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

    /* 3. Active center-out propagating & multi-forking dendritic tree!
          Once eff_age exceeds wave_total, ALL electric bolts have cleanly dissipated. */
    float prop_dur = is_metal ? 0.16f : (is_eth ? 0.15f : 0.13f);
    float hold_dur = prop_dur + (is_metal ? 0.055f : 0.045f);
    float diss_dur = is_metal ? 0.19f : (is_eth ? 0.17f : 0.15f);
    float wave_total = hold_dur + diss_dur; /* ~0.33s normal, ~0.41s Metal */
    if (eff_age >= wave_total + 0.14f) {
        return;
    }

    /* Crisp white-hot center discharge flash at the epicenter while trunks are live. */
    if (eff_age < hold_dur + 0.03f) {
        float cf = 1.0f - ls_clampf(eff_age / (hold_dur + 0.03f), 0.0f, 1.0f);
        if (lp->dark_outline) {
            emit_floor_px(out, out_count, max_count,
                          cx - 3.0f, cy + 1.0f, 7.0f, 1.0f,
                          0.04f, 0.16f, 0.80f, 0.88f * cf, 0.0f, false);
        }
        emit_floor_px(out, out_count, max_count,
                      cx - 2.0f, cy, 5.0f, 1.0f,
                      1.00f, 1.00f, 1.00f,
                      0.99f * cf, lp->dark_outline ? 0.50f : 0.98f, false);
        emit_floor_px(out, out_count, max_count,
                      cx - 1.0f, cy - 1.0f, 3.0f, 3.0f,
                      0.82f, 0.92f, 1.00f,
                      0.86f * cf, lp->dark_outline ? 0.35f : 0.92f, false);
    }

    /* 4. Hierarchical 3-level dendritic branching arms radiating from (cx, cy)!
          Level 0 (Trunk) -> Level 1 (2 alternating Y-forks) -> Level 2 (fine blue-violet twigs). */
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
                     + (res_hash01(res->seed, 740u + (u32)b) - 0.5f) * 0.65f;
        float span = 0.85f + res_hash01(bseed, 704u) * 0.38f;
        float ex = cx + cosf(base_a) * (full_rx * span);
        float ey = cy + sinf(base_a) * (full_ry * span);
        uint8_t lmask = BFX_FLOOR_MASK;

        if (lp->upward_snap) {
            /* Insulated Stone: dramatic branching discharge trees arching upward & diagonally! */
            float spread_ang = -1.5707963f + ((float)b - 0.5f * (float)(arms - 1)) * 0.72f
                             + (res_hash01(bseed, 705u) - 0.5f) * 0.34f;
            float slen = (18.0f + res_hash01(bseed, 706u) * 16.0f) * lp->reach_mul;
            ex = cx + cosf(spread_ang) * slen * 1.15f;
            ey = cy + sinf(spread_ang) * slen;
            lmask = NSHVC_LIGHT_ALL;
        }

        bool bgold = !is_snow && !is_eth && (res_hash01(bseed, 707u) < 0.20f);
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
        float first_sign = (res_hash01(bseed, 711u) < 0.5f) ? -1.0f : 1.0f;

        /* Level 1 Fork A (at trunk vertex 1 = 25%) and Fork B (at trunk vertex 2 = 50% or 3 = 75%),
           alternating left & right like a real branching Tesla-coil arc! */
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
            float fang = parent_ang + sgn * (0.50f + res_hash01(fseed, 712u) * 0.40f);
            float flen = tlen * ((f_i == 0) ? 0.56f : 0.44f) * (0.85f + res_hash01(fseed, 713u) * 0.30f);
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

            /* Level 2 fine electric blue-violet terminal twig branching off Level-1 midpoint! */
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
                    float tw_sgn = (res_hash01(twseed, 718u) < 0.5f) ? -1.0f : 1.0f;
                    float twang = fang + tw_sgn * (0.48f + res_hash01(twseed, 719u) * 0.42f);
                    float twlen = flen * (0.50f + res_hash01(twseed, 720u) * 0.24f);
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

    /* 5. Conductive surfaces (Metal / Ethereal): high-voltage cross-conduction trunks jumping
          directly between struck enemies, with mid-span dendritic side forks! */
    if (lp->conductive) {
        int bridges = 0;
        for (int j = res_idx + 1; j < BATTLE_RESIDUES_MAX && bridges < 2; j++) {
            if (!g_residues[j].active || g_residues[j].kind != BATTLE_RESIDUE_LIGHTNING) {
                continue;
            }
            float ox = floorf(g_residues[j].x - (float)shake_x + 0.5f);
            float oy = floorf(g_residues[j].y - (float)shake_y + 0.5f);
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

                /* Mid-span side fork branching off the conduction bridge across the metal floor! */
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
                        float sgn = (res_hash01(cfseed, 714u) < 0.5f) ? -1.0f : 1.0f;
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

/* Renders one smooth curved multi-band puddle / wetness lobe (zero harsh jagged bars). */
static void emit_water_lobe_band(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                                 const SnowMeltLobe *lb, float pad_x, float pad_y,
                                 int bands, float r, float g, float b, float alpha, float add,
                                 bool dither, bool top_rim, float rim_r, float rim_g,
                                 float rim_b, float rim_a)
{
    float rx = lb->rx + pad_x;
    float ry = lb->ry + pad_y;
    if (rx < 1.4f || ry < 0.7f || alpha <= 0.02f) {
        return;
    }
    int y0 = (int)floorf(lb->cy - ry + 0.5f);
    int y1 = (int)floorf(lb->cy + ry + 0.5f);
    if (y1 <= y0 + 1) y1 = y0 + 2;
    int h = y1 - y0;
    if (bands > h) bands = h;
    float tilt = (res_hash01(lb->seed, 800u) - 0.5f) * 2.2f;
    float ph_l = res_hash01(lb->seed, 802u) * 6.2831853f;
    float ph_r = res_hash01(lb->seed, 803u) * 6.2831853f;

    for (int i = 0; i < bands; i++) {
        int ry0 = y0 + (i * h) / bands;
        int ry1 = y0 + ((i + 1) * h) / bands;
        int bh = ry1 - ry0;
        if (bh <= 0) continue;
        float v = ls_clampf(((float)ry0 + 0.5f * (float)bh - lb->cy) / fmaxf(ry, 1.0f), -0.96f, 0.96f);
        float prof = sqrtf(fmaxf(0.10f, 1.0f - v * v));
        /* Smooth organic sinusoidal edge undulation (never jagged blocky steps). */
        float wob_l = 0.96f + 0.14f * sinf(v * 2.8f + ph_l) + 0.06f * cosf(v * 5.0f + ph_r);
        float wob_r = 0.96f + 0.14f * sinf(v * 2.8f + ph_r) + 0.06f * cosf(v * 5.0f + ph_l);
        float shift = v * tilt;
        float x0 = floorf(lb->cx - rx * prof * wob_l + shift + 0.5f);
        float x1 = floorf(lb->cx + rx * prof * wob_r + shift + 0.5f);
        float rw = x1 - x0;
        if (rw < 2.0f) continue;
        bool is_top = (i == 0);
        bool is_bot = (i == bands - 1);
        float ba = alpha * ((is_top || is_bot) ? 0.72f : 1.00f);
        emit_floor_px(out, out_count, max_count,
                      x0, (float)ry0, rw, (float)bh,
                      r, g, b, ba, add, dither);
        if (top_rim && is_top && rw >= 4.0f && rim_a > 0.02f) {
            emit_floor_px(out, out_count, max_count,
                          x0 + 1.0f, (float)ry0, rw - 2.0f, 1.0f,
                          rim_r, rim_g, rim_b, rim_a, add * 0.5f, false);
        }
    }
}

/* Emits a surface-aware Water puddle + darkened ground wetness zone + expanding splash ripples +
   glistening animated specular sheen that evaporates and dries smoothly over ~2.5s. */
static void emit_water_residue(const BattleGroundResidue *res, int primary_count,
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

    /* Splash-out spread in first 0.14s, hold glassy past Water 2's dark tint, then dry smoothly. */
    float spread_in = ls_clampf(0.42f + 0.58f * (eff_age / 0.14f), 0.42f, 1.0f);
    float wet_fade = 1.0f - ls_clampf((u15 - 0.56f) / 0.44f, 0.0f, 1.0f);
    wet_fade = wet_fade * (0.60f + 0.40f * wet_fade);

    float p_u = ls_clampf(u15 / fmaxf(wp->puddle_end, 0.25f), 0.0f, 1.0f);
    float pool_fade = 1.0f - ls_clampf((p_u - 0.48f) / 0.52f, 0.0f, 1.0f);
    /* Standing water shrinks inward smoothly as it evaporates, exposing the drying wet rim! */
    float pool_shrink = 1.0f - 0.44f * ls_clampf((p_u - 0.42f) / 0.58f, 0.0f, 1.0f);

    float size_var = sat ? (0.62f + res_hash01(seed, 840u) * 0.66f)
                         : (0.88f + res_hash01(seed, 840u) * 0.32f);
    float asp_var  = 0.84f + res_hash01(seed, 841u) * 0.32f;
    float base_rx = (sat ? ls_clampf(res->rx * 1.04f, 5.5f, 14.5f)
                         : ls_clampf(res->rx * 1.24f, 12.5f, 22.5f))
                  * wp->reach_mul * spread_in * size_var * asp_var;
    float base_ry = (sat ? ls_clampf(res->ry * 1.02f, 2.8f, 6.8f)
                         : ls_clampf(res->ry * 1.18f, 5.4f, 10.0f))
                  * wp->reach_mul * spread_in * size_var / sqrtf(asp_var);

    /* Build 1-3 overlapping organic lobes for realistic non-uniform puddles. */
    SnowMeltLobe lobes[3];
    bool very_crowded = (primary_count >= 4);
    int n_lobes = sat ? ((base_rx >= 8.2f) ? 2 : 1) : (very_crowded ? 2 : 3);

    float ox0 = (res_hash01(seed, 842u) - 0.5f) * base_rx * 0.22f;
    float oy0 = (res_hash01(seed, 843u) - 0.5f) * base_ry * 0.20f;
    lobes[0] = (SnowMeltLobe){
        .cx = cx + ox0,
        .cy = cy + oy0,
        .rx = base_rx * (sat ? 0.90f : 0.78f),
        .ry = base_ry * (sat ? 0.90f : 0.80f),
        .seed = seed ^ 0x13579BDFu
    };
    if (n_lobes >= 2) {
        float ang1 = res_hash01(seed, 844u) * 6.2831853f;
        float d1   = 0.44f + res_hash01(seed, 845u) * 0.28f;
        float sc1  = 0.50f + res_hash01(seed, 846u) * 0.30f;
        lobes[1] = (SnowMeltLobe){
            .cx = cx + cosf(ang1) * base_rx * d1,
            .cy = cy + sinf(ang1) * base_ry * d1,
            .rx = base_rx * sc1,
            .ry = base_ry * sc1 * (0.86f + res_hash01(seed, 847u) * 0.26f),
            .seed = seed ^ 0x2468ACE1u
        };
    }
    if (n_lobes >= 3) {
        float ang1 = res_hash01(seed, 844u) * 6.2831853f;
        float ang2 = ang1 + 2.10f + res_hash01(seed, 848u) * 1.90f;
        float d2   = 0.48f + res_hash01(seed, 849u) * 0.30f;
        float sc2  = 0.38f + res_hash01(seed, 850u) * 0.26f;
        lobes[2] = (SnowMeltLobe){
            .cx = cx + cosf(ang2) * base_rx * d2,
            .cy = cy + sinf(ang2) * base_ry * d2,
            .rx = base_rx * sc2,
            .ry = base_ry * sc2 * (0.86f + res_hash01(seed, 851u) * 0.26f),
            .seed = seed ^ 0x369CF258u
        };
    }

    /* 1. Surface-aware ground wetness soak zone (wider smooth curved damp collar drying cleanly). */
    if (wp->wet_alpha > 0.02f && wet_fade > 0.04f) {
        float pad_x = sat ? 3.2f : 5.0f;
        float pad_y = sat ? 1.6f : 2.5f;
        float wet_add = wp->ethereal ? 0.42f : 0.0f;
        emit_water_lobe_band(out, out_count, max_count, &lobes[0],
                             pad_x, pad_y, sat ? 4 : 6,
                             wp->wet_r, wp->wet_g, wp->wet_b,
                             wp->wet_alpha * wet_fade, wet_add, true,
                             false, 0.0f, 0.0f, 0.0f, 0.0f);
        if (n_lobes >= 2) {
            emit_water_lobe_band(out, out_count, max_count, &lobes[1],
                                 sat ? 2.0f : 3.0f, sat ? 1.0f : 1.5f, 4,
                                 wp->wet_r, wp->wet_g, wp->wet_b,
                                 wp->wet_alpha * 0.85f * wet_fade, wet_add, true,
                                 false, 0.0f, 0.0f, 0.0f, 0.0f);
        }
    }

    /* 2. Translucent standing water puddle lobes (shrinking cleanly inward as water evaporates). */
    if (pool_fade > 0.04f) {
        for (int l = 0; l < n_lobes; l++) {
            SnowMeltLobe shrunk = lobes[l];
            shrunk.rx *= pool_shrink;
            shrunk.ry *= pool_shrink;
            float depth = (l == 0) ? 1.00f : (0.82f + 0.16f * res_hash01(seed, 855u + (u32)l));
            int pbands = (l == 0) ? (sat ? 4 : 6) : 4;
            emit_water_lobe_band(out, out_count, max_count, &shrunk,
                                 0.0f, 0.0f, pbands,
                                 wp->pool_r, wp->pool_g, wp->pool_b,
                                 wp->pool_alpha * pool_fade * depth, wp->pool_add, false,
                                 (l == 0), wp->rim_r, wp->rim_g, wp->rim_b,
                                 wp->rim_alpha * pool_fade);
        }

        /* 3. Tiny detached splatter droplets around each puddle perimeter for organic scatter! */
        int splats = sat ? 1 : 2;
        for (int s = 0; s < splats; s++) {
            float sa = res_hash01(seed, 860u + (u32)s) * 6.2831853f;
            float sd = 1.08f + res_hash01(seed, 865u + (u32)s) * 0.42f;
            float sx = floorf(cx + cosf(sa) * base_rx * sd + 0.5f);
            float sy = floorf(cy + sinf(sa) * base_ry * sd + 0.5f);
            float sw = (res_hash01(seed, 870u + (u32)s) > 0.45f) ? 3.0f : 2.0f;
            float sh = (sw >= 3.0f && !sat) ? 2.0f : 1.0f;
            emit_floor_px(out, out_count, max_count,
                          sx - floorf(sw * 0.5f), sy, sw, sh,
                          wp->pool_r, wp->pool_g, wp->pool_b,
                          wp->pool_alpha * 0.85f * pool_fade, wp->pool_add, false);
        }
    }

    /* 4. Staggered expanding elliptical water ripple rings on splashdown (0..0.92s)! */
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
            emit_floor_px(out, out_count, max_count,
                          ex - floorf(pw * 0.5f), ey, pw, ph,
                          wp->high_contrast ? 0.92f : 0.86f,
                          wp->high_contrast ? 0.99f : 0.98f,
                          1.00f, ls_clampf(ra, 0.0f, 0.94f), wp->high_contrast ? 0.34f : 0.72f, false);
        }
    }

    /* 5. Glistening animated specular sheen gliding across the puddle and wet floor surface! */
    float sheen_fade = fmaxf(pool_fade, wet_fade * 0.52f);
    if (lobes[0].rx >= 3.0f && sheen_fade > 0.12f) {
        float drift = sinf((float)tick * 0.55f + (float)(seed & 7u));
        float shimmer = (0.74f + 0.26f * sinf((float)tick * 0.95f + (float)(seed & 15u))) * wp->spec_boost;
        float gx = floorf(lobes[0].cx - lobes[0].rx * (0.36f * pool_shrink) + drift * 1.2f + 0.5f);
        float gy = floorf(lobes[0].cy - lobes[0].ry * (0.24f * pool_shrink) + 0.5f);
        float gw = ls_clampf(floorf(lobes[0].rx * 0.40f * pool_shrink + 0.5f), 2.0f, sat ? 4.0f : 5.0f);
        float add_s = wp->high_contrast ? 0.42f : 0.70f;

        /* Primary curved specular highlight bar */
        emit_floor_px(out, out_count, max_count,
                      gx, gy, gw, 1.0f,
                      0.94f, 0.99f, 1.00f,
                      ls_clampf(0.64f * sheen_fade * shimmer, 0.0f, 0.96f), add_s, false);
        if (!sat && gw >= 3.0f) {
            emit_floor_px(out, out_count, max_count,
                          gx - 1.0f, gy + 1.0f, 2.0f, 1.0f,
                          0.82f, 0.97f, 1.00f,
                          ls_clampf(0.46f * sheen_fade * shimmer, 0.0f, 0.82f), add_s * 0.78f, false);
        }

        /* Secondary glistening twinkle spark on side lobe or opposite damp sheen edge */
        if (((tick + (int)(seed & 3u)) % 3) != 0) {
            float tx, ty;
            if (n_lobes >= 2) {
                tx = floorf(lobes[1].cx - lobes[1].rx * 0.18f + 0.5f);
                ty = floorf(lobes[1].cy - lobes[1].ry * 0.14f + 0.5f);
            } else {
                tx = floorf(lobes[0].cx + lobes[0].rx * 0.30f * pool_shrink + 0.5f);
                ty = floorf(lobes[0].cy + lobes[0].ry * 0.20f * pool_shrink + 0.5f);
            }
            emit_floor_px(out, out_count, max_count,
                          tx, ty, (!sat && lobes[0].rx >= 7.0f) ? 2.0f : 1.0f, 1.0f,
                          0.96f, 0.99f, 1.00f,
                          ls_clampf(0.58f * sheen_fade * shimmer, 0.0f, 0.92f), add_s, false);
        }
        /* Subtle wet-ground glint catching light right on the damp outer soak rim! */
        if (!sat && wet_fade > 0.22f && ((tick + (int)(seed & 7u)) % 4) < 2) {
            float wx = floorf(lobes[0].cx + lobes[0].rx * 0.88f + 0.5f);
            float wy = floorf(lobes[0].cy - lobes[0].ry * 0.45f + 0.5f);
            emit_floor_px(out, out_count, max_count,
                          wx, wy, 2.0f, 1.0f,
                          0.88f, 0.97f, 1.00f,
                          ls_clampf(0.42f * wet_fade * wp->spec_boost, 0.0f, 0.72f), add_s * 0.75f, false);
        }
    }
}

/* Renders subtle glistening wet water-sheen glints clinging to soaked enemy sprites (OBJ-only). */
static void emit_sprite_wets(nshvc_particle *out, uint32_t *out_count, uint32_t max_count)
{
    for (int f = 0; f < FIGHTERS; f++) {
        const BattleSpriteWet *sw = &g_sprite_wet[f];
        if (!sw->active) {
            continue;
        }
        int min_x = 0, max_x = 0, min_y = 0, max_y = 0;
        if (!ls_battle_figure_bounds((uint8_t)f, &min_x, &max_x, &min_y, &max_y)) {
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
        float x0 = (float)(min_x + view.margin);
        float y0 = (float)(min_y + picture_rows_above());
        float w  = (float)(max_x - min_x + 1);
        float h  = (float)(max_y - min_y + 1);
        if (w < 4.0f || h < 4.0f) {
            continue;
        }
        /* Two subtle animated specular water glints dancing across the soaked sprite silhouette. */
        for (int g = 0; g < 2; g++) {
            if (((tick + g * 2 + (int)(sw->seed & 3u)) % 4) == 3) {
                continue;
            }
            float gx = floorf(x0 + (0.20f + res_hash01(sw->seed, 880u + (u32)g) * 0.60f) * w + 0.5f);
            float gy = floorf(y0 + (0.18f + res_hash01(sw->seed, 885u + (u32)g) * 0.56f) * h + 0.5f);
            emit_masked_px(out, out_count, max_count,
                           gx, gy, (g == 0) ? 2.0f : 1.0f, 1.0f,
                           0.86f, 0.98f, 1.00f,
                           0.64f * fade, 0.62f, NSHVC_LIGHT_SPRITES, false);
        }
    }
}

/* Emits a surface-aware Shadow dimensional void stain that opens as a unified abyssal mass
   and then fractures apart into 3-4 separate off-center staggered drains, each shrinking
   independently into its own swirling pinhole with a crisp amethyst implosion blink. */
static void emit_shadow_residue(const BattleGroundResidue *res, int primary_count,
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

    const ShadowSurfaceProfile *sp = shadow_surface_profile(res->surface);
    float cx = floorf(res->x - (float)shake_x + 0.5f);
    float cy = floorf(res->y - (float)shake_y + 0.5f);
    bool sat = res->satellite;
    u32 seed = res->seed;

    /* Rapid initial tear open (0..0.14s). */
    float open_in = ls_clampf(0.40f + 0.60f * (eff_age / 0.14f), 0.40f, 1.0f);
    float size_var = sat ? (0.76f + res_hash01(seed, 910u) * 0.36f)
                         : (0.94f + res_hash01(seed, 910u) * 0.20f);
    float base_rx = (sat ? ls_clampf(res->rx * 1.06f, 6.0f, 12.5f)
                         : ls_clampf(res->rx * 1.32f, 14.5f, 23.5f))
                  * sp->reach_mul * open_in * size_var;
    float base_ry = (sat ? ls_clampf(res->ry * 1.04f, 3.0f, 6.0f)
                         : ls_clampf(res->ry * 1.26f, 6.4f, 10.6f))
                  * sp->reach_mul * open_in * size_var;

    /* Build 3 distinct off-center drain focal points (triad around the target, echoing
       Dark Matter's geometry; 2 on compact satellites). Early on their rounded lobes
       overlap across the center into one dark void mass; as each drain contracts at its
       own staggered pace, the center breaks open first and the dark matter separates
       cleanly into smooth, organic vanishing sinkholes! */
    int n_drains = sat ? 2 : 3;
    float base_a = res_hash01(seed, 912u) * 6.2831853f;

    typedef struct ShadowDrain {
        float x, y;
        float rx, ry;
        float du;        /* 0..1 local drain progress (staggered per drain) */
        float shrink;    /* 1 -> 0.12 radius multiplier as this drain swallows itself */
        float fade;
        bool  alive;
        u32   dseed;
    } ShadowDrain;
    ShadowDrain dr[3];

    for (int k = 0; k < n_drains; k++) {
        u32 dseed = seed ^ ((u32)(k + 1) * 0x9E3779B9u);
        float ang = base_a + ((float)k / (float)n_drains) * 6.2831853f
                  + (res_hash01(seed, 915u + (u32)k) - 0.5f) * 0.52f;
        /* Spread focal points well apart so shrinking opens clean ground between them! */
        float dist_f = (sat ? 0.48f : 0.54f) + res_hash01(seed, 920u + (u32)k) * 0.22f;
        float sz_f   = (sat ? 0.66f : 0.58f) + res_hash01(seed, 925u + (u32)k) * 0.16f;

        /* Staggered drain lifetimes: fastest drain closes ~60% in, slowest lingers to ~98%. */
        float slot_order = (n_drains > 1) ? ((float)k / (float)(n_drains - 1)) : 0.5f;
        float perm = res_hash01(seed, 930u + (u32)k);
        float end_frac = ls_clampf(0.60f + 0.36f * (0.65f * slot_order + 0.35f * perm), 0.58f, 0.99f);
        float drain_begin = end_frac * 0.24f;
        float du = ls_clampf((u15 - drain_begin) / fmaxf(end_frac - drain_begin, 0.18f), 0.0f, 1.0f);

        /* Smooth accelerating suction: holds wide briefly, then pulls sharply into a pinhole! */
        float pull = du * du * (1.25f - 0.25f * du);
        float shrink = 1.0f - 0.88f * ls_clampf(pull, 0.0f, 1.0f);
        float fade = 1.0f - ls_clampf((du - 0.72f) / 0.28f, 0.0f, 1.0f);

        /* Focal center shifts subtly outward from center (0.68 -> 1.0) as the puddle tears apart. */
        float sep = 0.68f + 0.32f * ls_clampf(du * 1.6f, 0.0f, 1.0f);
        float drx = base_rx * sz_f * shrink;
        /* Slightly fuller isometric ellipse (0.56 aspect) so drains read as smooth round pools! */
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

    /* 0. Brief central umbral bridge right after impact (u15 = 0..0.34) that quickly thins
          and ruptures FIRST so the viewer sees the unified stain split apart into drains! */
    if (!sat && u15 < 0.36f) {
        float bridge_u = ls_clampf(u15 / 0.36f, 0.0f, 1.0f);
        float bridge_f = (1.0f - bridge_u) * (1.0f - bridge_u);
        SnowMeltLobe mid = {
            .cx = cx, .cy = cy,
            .rx = base_rx * 0.54f * (1.0f - 0.45f * bridge_u),
            .ry = base_ry * 0.58f * (1.0f - 0.45f * bridge_u),
            .seed = seed ^ 0x51A0D00Fu
        };
        emit_water_lobe_band(out, out_count, max_count, &mid,
                             0.0f, 0.0f, 5,
                             sp->core_r, sp->core_g, sp->core_b,
                             sp->core_alpha * 0.88f * bridge_f, 0.0f, (bridge_u > 0.48f),
                             false, 0.0f, 0.0f, 0.0f, 0.0f);
    }

    /* 1. Smooth rounded outer dithered umbral blight collars around each still-open sub-drain. */
    for (int k = 0; k < n_drains; k++) {
        if (!dr[k].alive || dr[k].rx < 1.8f) {
            continue;
        }
        SnowMeltLobe bl = {
            .cx = dr[k].x, .cy = dr[k].y,
            .rx = dr[k].rx, .ry = dr[k].ry,
            .seed = dr[k].dseed ^ 0x73B19E41u
        };
        float pad_x = (sat ? 2.2f : 3.2f) * (0.45f + 0.55f * dr[k].shrink);
        float pad_y = (sat ? 1.2f : 1.8f) * (0.45f + 0.55f * dr[k].shrink);
        emit_water_lobe_band(out, out_count, max_count, &bl,
                             pad_x, pad_y, sat ? 4 : 5,
                             sp->blight_r, sp->blight_g, sp->blight_b,
                             sp->blight_alpha * 0.88f * dr[k].fade, 0.0f, true,
                             false, 0.0f, 0.0f, 0.0f, 0.0f);
    }

    /* 2. Smooth rounded pitch-obsidian void cores draining independently (zero blocky bars!). */
    for (int k = 0; k < n_drains; k++) {
        if (!dr[k].alive) {
            continue;
        }
        if (dr[k].rx >= 2.0f && dr[k].ry >= 1.2f) {
            SnowMeltLobe cl = {
                .cx = dr[k].x, .cy = dr[k].y,
                .rx = dr[k].rx, .ry = dr[k].ry,
                .seed = dr[k].dseed ^ 0x51A0D00Fu
            };
            int cbands = (dr[k].ry >= 3.2f) ? 6 : 4;
            emit_water_lobe_band(out, out_count, max_count, &cl,
                                 0.0f, 0.0f, sat ? 4 : cbands,
                                 sp->core_r, sp->core_g, sp->core_b,
                                 sp->core_alpha * dr[k].fade, 0.0f, false,
                                 false, 0.0f, 0.0f, 0.0f, 0.0f);
        } else {
            /* Final tiny 2x2 / 2x1 / 1x1 black pinhole right before this drain snaps shut! */
            float pw = (dr[k].du < 0.88f) ? 2.0f : 1.0f;
            float ph = (dr[k].du < 0.80f) ? 2.0f : 1.0f;
            emit_floor_px(out, out_count, max_count,
                          dr[k].x - floorf(pw * 0.5f), dr[k].y - floorf(ph * 0.5f), pw, ph,
                          sp->core_r, sp->core_g, sp->core_b,
                          sp->core_alpha * dr[k].fade, 0.0f, false);
        }

        /* Local radial umbral tendril / arcane fracture retracting INTO its parent drain! */
        if (!sat && k < sp->fissures && dr[k].du < 0.82f) {
            float tang = atan2f(dr[k].y - cy, dr[k].x - cx)
                       + (res_hash01(dr[k].dseed, 940u) - 0.5f) * 0.70f;
            float tlen = (7.5f + res_hash01(dr[k].dseed, 941u) * 4.0f)
                       * sp->reach_mul * (1.0f - dr[k].du * 0.85f);
            int segs = 3;
            float px = dr[k].x + cosf(tang) * (dr[k].rx * 0.65f);
            float py = dr[k].y + sinf(tang) * (dr[k].ry * 0.65f);
            for (int s = 0; s < segs; s++) {
                float kink = (res_hash01(dr[k].dseed, 945u + (u32)s) - 0.5f) * 0.62f;
                float a = tang + kink;
                float step = tlen / (float)segs;
                px += cosf(a) * step;
                py += sinf(a) * step * 0.52f;
                float gx = floorf(px + 0.5f);
                float gy = floorf(py + 0.5f);
                emit_floor_px(out, out_count, max_count,
                              gx, gy, 1.0f, 1.0f,
                              sp->core_r, sp->core_g, sp->core_b,
                              sp->core_alpha * 0.82f * dr[k].fade, 0.0f, false);
                if (s == 1 && (res->surface == BATTLE_SURFACE_STONE
                               || res->surface == BATTLE_SURFACE_METAL
                               || sp->ethereal)) {
                    emit_floor_px(out, out_count, max_count,
                                  gx, gy - 1.0f, 1.0f, 1.0f,
                                  sp->rim_r, sp->rim_g, sp->rim_b,
                                  sp->rim_alpha * 0.72f * dr[k].fade, 0.80f, false);
                }
            }
        }

        /* Swirling inward mini-vortex rim dots pulling into THIS drain as it closes! */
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
                emit_floor_px(out, out_count, max_count,
                              vx, vy, 1.0f, 1.0f,
                              violet ? sp->rim_r : sp->core_r,
                              violet ? sp->rim_g : sp->core_g,
                              violet ? sp->rim_b : sp->core_b,
                              (violet ? sp->rim_alpha : 0.82f) * dr[k].fade,
                              violet ? 0.84f : 0.0f, false);
            }
        }

        /* Crisp 1px cosmic starlight pinprick twinkling inside each drain (plus snap-shut blink!). */
        if (dr[k].du >= 0.84f && dr[k].du <= 0.97f) {
            emit_floor_px(out, out_count, max_count,
                          dr[k].x, dr[k].y, 1.0f, 1.0f,
                          0.95f, 0.86f, 1.00f,
                          0.92f * dr[k].fade, 0.92f, false);
        } else if (dr[k].rx >= 2.6f) {
            int st_per = (sp->stars >= 6 && !sat) ? 2 : 1;
            for (int st = 0; st < st_per; st++) {
                if (((tick + k * 2 + st * 3 + (int)(seed & 3u)) % 5) == 4) {
                    continue;
                }
                float sa = res_hash01(dr[k].dseed, 960u + (u32)st) * 6.2831853f;
                float sr = 0.22f + res_hash01(dr[k].dseed, 965u + (u32)st) * 0.52f;
                float sx = floorf(dr[k].x + cosf(sa) * (dr[k].rx * sr) + 0.5f);
                float sy = floorf(dr[k].y + sinf(sa) * (dr[k].ry * sr) + 0.5f);
                bool bright = ((k + st + tick) % 3) == 0;
                emit_floor_px(out, out_count, max_count,
                              sx, sy, 1.0f, 1.0f,
                              bright ? 0.96f : sp->rim_r,
                              bright ? 0.90f : sp->rim_g,
                              1.00f,
                              (bright ? 0.92f : sp->rim_alpha) * dr[k].fade,
                              0.88f, false);
            }
        }
    }
    (void)primary_count;
}

/* Renders eerie OBJ-masked umbral shroud flecks clinging briefly to shadow-struck enemies. */
static void emit_sprite_shadows(nshvc_particle *out, uint32_t *out_count, uint32_t max_count)
{
    for (int f = 0; f < FIGHTERS; f++) {
        const BattleSpriteShadow *sh = &g_sprite_shadow[f];
        if (!sh->active) {
            continue;
        }
        int min_x = 0, max_x = 0, min_y = 0, max_y = 0;
        if (!ls_battle_figure_bounds((uint8_t)f, &min_x, &max_x, &min_y, &max_y)) {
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
        float x0 = (float)(min_x + view.margin);
        float y0 = (float)(min_y + picture_rows_above());
        float w  = (float)(max_x - min_x + 1);
        float h  = (float)(max_y - min_y + 1);
        if (w < 4.0f || h < 4.0f) {
            continue;
        }
        /* Two dark void ink flecks + one twinkling amethyst silhouette speck on the sprite. */
        for (int g = 0; g < 3; g++) {
            if (((tick + g * 2 + (int)(sh->seed & 3u)) % 4) == 3) {
                continue;
            }
            float drift_y = (float)((tick + g) % 5) * -0.6f;
            float gx = floorf(x0 + (0.18f + res_hash01(sh->seed, 980u + (u32)g) * 0.64f) * w + 0.5f);
            float gy = floorf(y0 + (0.20f + res_hash01(sh->seed, 985u + (u32)g) * 0.60f) * h + drift_y + 0.5f);
            bool glow = (g == 2);
            emit_masked_px(out, out_count, max_count,
                           gx, gy, glow ? 1.0f : 2.0f, 1.0f,
                           glow ? 0.80f : 0.04f,
                           glow ? 0.44f : 0.01f,
                           glow ? 1.00f : 0.12f,
                           (glow ? 0.82f : 0.72f) * fade,
                           glow ? 0.82f : 0.0f, NSHVC_LIGHT_SPRITES, false);
        }
    }
}

/* Renders crisp crackling static arcs sweeping across electrocuted enemy sprites in sync
   with their high-frequency shock micro-shake (~0.42s). */
static void emit_sprite_statics(nshvc_particle *out, uint32_t *out_count, uint32_t max_count)
{
    for (int f = 0; f < FIGHTERS; f++) {
        const BattleSpriteStatic *ss = &g_sprite_static[f];
        if (!ss->active) {
            continue;
        }
        int min_x = 0, max_x = 0, min_y = 0, max_y = 0;
        if (!ls_battle_figure_bounds((uint8_t)f, &min_x, &max_x, &min_y, &max_y)) {
            continue;
        }
        float u = ls_clampf(ss->age / fmaxf(ss->life, 0.10f), 0.0f, 1.0f);
        if (u >= 0.99f) {
            continue;
        }
        int tick = (int)floorf(ss->age * 24.0f);

        float x0 = (float)(min_x + view.margin);
        float y0 = (float)(min_y + picture_rows_above());
        float w  = (float)(max_x - min_x + 1);
        float h  = (float)(max_y - min_y + 1);
        if (w < 4.0f || h < 4.0f) {
            continue;
        }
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
            float sx0 = x0 + (0.10f + res_hash01(aseed, 761u) * 0.80f) * w;
            float sy0 = y0 + (0.04f + res_hash01(aseed, 762u) * 0.30f) * h;
            float sx1 = x0 + (0.06f + res_hash01(aseed, 763u) * 0.88f) * w;
            float sy1 = y0 + (0.62f + res_hash01(aseed, 764u) * 0.34f) * h;
            emit_lightning_bolt_span(out, out_count, max_count,
                                     sx0, sy0, sx1, sy1,
                                     3, 2.8f, aseed, tick,
                                     ts, te, 1, 2,
                                     false, violet, dark_outline,
                                     0.98f * al, NSHVC_LIGHT_ALL, NULL, NULL);
        }
    }
}

void lp_battle_emit_residues(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                             int shake_x, int shake_y)
{
    int primary_count = 0;
    bool has_fire = false;
    bool has_lgt = false;
    bool has_wtr = false;
    bool has_shd = false;
    int any = g_bg_frost.active ? 1 : 0;
    for (int i = 0; i < BATTLE_RESIDUES_MAX; i++) {
        if (g_residues[i].active) {
            any++;
            if (!g_residues[i].satellite) {
                primary_count++;
            }
            if (g_residues[i].kind == BATTLE_RESIDUE_FIRE) {
                has_fire = true;
            } else if (g_residues[i].kind == BATTLE_RESIDUE_LIGHTNING) {
                has_lgt = true;
            } else if (g_residues[i].kind == BATTLE_RESIDUE_WATER) {
                has_wtr = true;
            } else if (g_residues[i].kind == BATTLE_RESIDUE_SHADOW) {
                has_shd = true;
            }
        }
    }
    for (int f = 0; f < FIGHTERS; f++) {
        if (g_sprite_frost[f].active || g_sprite_static[f].active
            || g_sprite_wet[f].active || g_sprite_shadow[f].active) {
            any++;
        }
    }
    for (int i = 0; i < BATTLE_ICE_DEBRIS_MAX; i++) {
        if (g_ice_debris[i].active) {
            any++;
        }
    }
    if (any == 0) {
        return;
    }

    /* Reserve generous headroom in the 256-slot buffer for ballistic sparks, droplets, wisps, and smoke. */
    uint32_t reserve = has_fire ? 116u : (has_lgt ? 84u : (has_shd ? 72u : (has_wtr ? 64u : 44u)));
    uint32_t res_cap = (max_count > reserve) ? (max_count - reserve) : max_count;

    /* 1. Background scenery frost patches first (deepest layer). */
    if (g_bg_frost.active) {
        emit_bg_frost(&g_bg_frost, out, out_count, res_cap, shake_x, shake_y);
    }

    /* 2. Satellite environmental patches, then primary under-target ground residues. */
    for (int pass = 0; pass < 2; pass++) {
        bool want_sat = (pass == 0);
        for (int i = 0; i < BATTLE_RESIDUES_MAX; i++) {
            if (!g_residues[i].active || g_residues[i].satellite != want_sat) {
                continue;
            }
            switch (g_residues[i].kind) {
            case BATTLE_RESIDUE_ICE:
                emit_ice_residue(&g_residues[i], primary_count, out, out_count, res_cap,
                                 shake_x, shake_y);
                break;
            case BATTLE_RESIDUE_FIRE:
                emit_fire_residue(&g_residues[i], primary_count, out, out_count, res_cap,
                                  shake_x, shake_y);
                break;
            case BATTLE_RESIDUE_LIGHTNING:
                emit_lightning_residue(&g_residues[i], i, primary_count, out, out_count, res_cap,
                                       shake_x, shake_y);
                break;
            case BATTLE_RESIDUE_WATER:
                emit_water_residue(&g_residues[i], primary_count, out, out_count, res_cap,
                                   shake_x, shake_y);
                break;
            case BATTLE_RESIDUE_SHADOW:
                emit_shadow_residue(&g_residues[i], primary_count, out, out_count, res_cap,
                                    shake_x, shake_y);
                break;
            default:
                break;
            }
        }
    }

    /* 3. Broken ice pieces (falling over sprites while airborne, melting on floor when landed). */
    emit_ice_debris(out, out_count, res_cap, shake_x, shake_y);

    /* 4. Silhouette-masked ice, frost, wet glints, shadow shroud, and static arcs on struck sprites. */
    emit_sprite_frosts(out, out_count, res_cap, shake_x, shake_y);
    emit_sprite_statics(out, out_count, res_cap);
    emit_sprite_wets(out, out_count, res_cap);
    emit_sprite_shadows(out, out_count, res_cap);
}
