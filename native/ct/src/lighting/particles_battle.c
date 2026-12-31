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
    BFX_SUB_FROST_FLAKE      = 8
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

    pt->x += (pt->vx + sx) * ctx->dt;
    pt->y += pt->vy * ctx->dt;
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
    float   x, y;
    float   rx, ry;
    float   age;
    float   life;
    float   delay;
    float   tier;
    u32     seed;
} BattleGroundResidue;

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

void lighting_particles_battle_adjust_sprites(nshvc_sprite *list, uint32_t count)
{
    if (list == NULL || count == 0) {
        return;
    }
    int dx_per_f[FIGHTERS];
    bool any = false;
    for (int f = 0; f < FIGHTERS; f++) {
        dx_per_f[f] = sprite_frost_shake_dx(&g_sprite_frost[f]);
        if (dx_per_f[f] != 0) {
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
        if (dx == 0) {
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

void lighting_particles_battle_residue(const BattleGroundResidueDesc *desc)
{
    if (desc == NULL || desc->kind == BATTLE_RESIDUE_NONE) {
        return;
    }

    float rx = (desc->rx > 2.0f) ? desc->rx : (desc->satellite ? 9.0f : 16.0f);
    float ry = (desc->ry > 1.5f) ? desc->ry : (rx * 0.42f);
    float life = desc->satellite ? lp_rand_range(1.75f, 2.05f) : 2.20f;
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
        .x = desc->x,
        .y = desc->y,
        .rx = rx,
        .ry = ry,
        .age = 0.0f,
        .life = life,
        .delay = (desc->delay > 0.0f) ? desc->delay : 0.0f,
        .tier = ls_clampf(desc->tier, 0.0f, 1.0f),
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
        g_residues[i].age += ctx->dt;
        if (g_residues[i].age >= g_residues[i].life + g_residues[i].delay) {
            g_residues[i].active = false;
        }
    }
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

void lp_battle_emit_residues(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                             int shake_x, int shake_y)
{
    int primary_count = 0;
    int any = g_bg_frost.active ? 1 : 0;
    for (int i = 0; i < BATTLE_RESIDUES_MAX; i++) {
        if (g_residues[i].active) {
            any++;
            if (!g_residues[i].satellite) {
                primary_count++;
            }
        }
    }
    for (int f = 0; f < FIGHTERS; f++) {
        if (g_sprite_frost[f].active) {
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

    /* Reserve headroom in the 256-slot buffer for drifting frost flakes, sparks, and auras. */
    uint32_t res_cap = (max_count > 44u) ? (max_count - 44u) : max_count;

    /* 1. Background scenery frost patches first (deepest layer). */
    if (g_bg_frost.active) {
        emit_bg_frost(&g_bg_frost, out, out_count, res_cap, shake_x, shake_y);
    }

    /* 2. Satellite environmental frost patches, then primary under-target frost ovals. */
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
            default:
                break;
            }
        }
    }

    /* 3. Broken ice pieces (falling over sprites while airborne, melting on floor when landed). */
    emit_ice_debris(out, out_count, res_cap, shake_x, shake_y);

    /* 4. Silhouette-masked ice & frost clinging to frosted sprites (OBJ-only). */
    emit_sprite_frosts(out, out_count, res_cap, shake_x, shake_y);
}
