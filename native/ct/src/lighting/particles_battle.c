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

#include "lighting/lighting_particles.h"
#include "lighting/particles_internal.h"

enum {
    BFX_SUB_SPARK            = 0,
    BFX_SUB_MOTE             = 1,
    BFX_SUB_AURA_TWINKLE     = 2,
    BFX_SUB_AURA_ORBIT       = 3,
    BFX_SUB_AURA_GROUND_MIST = 4,
    BFX_SUB_AURA_PULSE_RING  = 5,
    BFX_SUB_AURA_PULSE_RAY   = 6,
    BFX_SUB_DUST_PUFF        = 7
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
