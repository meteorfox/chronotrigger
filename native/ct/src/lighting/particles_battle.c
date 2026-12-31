/*
 * particles_battle.c: core coordinator for 16-bit SNES-authentic battle VFX particles.
 *
 * Owns shared pixel-art helpers, generic impact bursts, tiered caster auras,
 * footwork dust puffs, the shared ground residue pool, sprite micro-shake
 * application, and thin dispatch into per-element modules:
 *   - particles_battle_ice.c
 *   - particles_battle_fire.c
 *   - particles_battle_lightning.c
 *   - particles_battle_water.c
 *   - particles_battle_shadow.c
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
#include "lighting/particles_battle_internal.h"
#include "video/picture.h"
#include "video/view.h"

static BattleGroundResidue g_residues[BATTLE_RESIDUES_MAX];

/* ---- Shared helpers exposed via particles_battle_internal.h ---- */

SimParticle *bfx_alloc_pixel(uint8_t elem, uint8_t sub_type, uint8_t layer_mask)
{
    SimParticle *pt = lp_alloc();
    pt->screen_space = true;
    pt->emitter_idx = -1;
    pt->kind = PARTICLE_KIND_BATTLE;
    pt->shape = NSHVC_PARTICLE_PIXEL;
    pt->layer_mask = layer_mask;
    pt->u.battle.elem = elem;
    pt->u.battle.sub_type = sub_type;
    return pt;
}

bool bfx_fighter_pic_bounds(uint8_t fighter, float *x0, float *y0, float *w, float *h)
{
    int min_x = 0, max_x = 0, min_y = 0, max_y = 0;
    if (!ls_battle_figure_bounds(fighter, &min_x, &max_x, &min_y, &max_y)) {
        return false;
    }
    *x0 = (float)(min_x + view.margin);
    *y0 = (float)(min_y + picture_rows_above());
    *w  = (float)(max_x - min_x + 1);
    *h  = (float)(max_y - min_y + 1);
    return true;
}

void bfx_emit_px(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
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

void bfx_emit_floor_px(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                       float x, float y, float pw, float ph,
                       float r, float g, float b, float a, float add, bool dither)
{
    bfx_emit_px(out, out_count, max_count, x, y, pw, ph, r, g, b, a, add,
                BFX_FLOOR_MASK, dither);
}

void bfx_emit_curved_lobe(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                          const BattlePixelLobe *lb, float pad_x, float pad_y,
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
    float tilt = (bfx_hash01(lb->seed, 800u) - 0.5f) * 2.2f;
    float ph_l = bfx_hash01(lb->seed, 802u) * 6.2831853f;
    float ph_r = bfx_hash01(lb->seed, 803u) * 6.2831853f;

    for (int i = 0; i < bands; i++) {
        int ry0 = y0 + (i * h) / bands;
        int ry1 = y0 + ((i + 1) * h) / bands;
        int bh = ry1 - ry0;
        if (bh <= 0) continue;
        float v = ls_clampf(((float)ry0 + 0.5f * (float)bh - lb->cy) / fmaxf(ry, 1.0f), -0.96f, 0.96f);
        float prof = sqrtf(fmaxf(0.10f, 1.0f - v * v));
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
        bfx_emit_floor_px(out, out_count, max_count,
                          x0, (float)ry0, rw, (float)bh,
                          r, g, b, ba, add, dither);
        if (top_rim && is_top && rw >= 4.0f && rim_a > 0.02f) {
            bfx_emit_floor_px(out, out_count, max_count,
                              x0 + 1.0f, (float)ry0, rw - 2.0f, 1.0f,
                              rim_r, rim_g, rim_b, rim_a, add * 0.5f, false);
        }
    }
}

/* ---- Generic combat sparks, tiered caster auras, and footwork dust ---- */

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
        if (b->critical && sub_type == BFX_SUB_MOTE) {
            sp = lp_rand_range(12.0f, 28.0f);
            pt->vx = cosf(ang) * sp;
            pt->vy = sinf(ang) * sp - 6.0f;
            pt->life = lp_rand_range(0.14f, 0.24f);
            pt->size = 2.0f;
            pt->variant = 1;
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
            sub = BFX_SUB_MOTE;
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
                float half_cone = burst->critical ? 0.98f : 0.80f;
                float u = (fwd_n > 1) ? ((float)i / (float)(fwd_n - 1) - 0.5f) : 0.0f;
                ang = base_ang + u * 2.0f * half_cone + lp_rand_range(-0.18f, 0.18f);
            } else {
                float sign = ((i - fwd_n) & 1) == 0 ? 1.0f : -1.0f;
                ang = base_ang + sign * lp_rand_range(1.65f, 2.25f);
            }
        } else if (burst->impact) {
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
    SimParticle *pt = bfx_alloc_pixel(elem, sub_type, layer_mask);
    pt->variant = (uint8_t)(lp_rand01() < 0.5f ? 0 : 1);
    return pt;
}

void lighting_particles_battle_aura(const BattleCasterAura *aura)
{
    if (aura == NULL || aura->elem == BATTLE_FX_NONE || aura->style == BATTLE_AURA_NONE) {
        return;
    }

    float tier = ls_clampf(aura->tier, 0.0f, 1.0f);

    if (aura->release) {
        if (aura->style == BATTLE_AURA_PULSE_HALO || aura->style == BATTLE_AURA_COMBO) {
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
                pt->u.battle.drag = 0.34f;
                pt->u.battle.swirl_amp = 0.0f;
                pt->u.battle.swirl_omega = 0.45f;
            }
            if (aura->style == BATTLE_AURA_PULSE_HALO) {
                return;
            }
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
        bool combo = (aura->style == BATTLE_AURA_COMBO);
        float fy = aura->foot_y - 1.0f;
        float aspect = 0.35f;
        float r0 = 4.2f;
        float r1 = (combo ? 14.5f : 15.5f) + 3.8f * tier;
        int segs = combo ? 14 : 16;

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
            ry->u.battle.swirl_amp = lp_rand_range(0.5f, 1.6f);
            ry->u.battle.swirl_omega = 0.0f;
        }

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
            SimParticle *pt = bfx_alloc_pixel(BATTLE_FX_NONE, BFX_SUB_DUST_PUFF,
                                              (l == 0) ? NSHVC_LIGHT_ALL : BFX_FLOOR_MASK);
            pt->variant = (uint8_t)(lp_rand01() < 0.5f ? 0 : 1);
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

/* ---- Particle simulation & rendering dispatch ---- */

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

    if (sub == BFX_SUB_WATER_DROPLET) {
        bfx_water_step_particle(pt);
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

    bool big = (pt->size >= 1.5f);
    uint8_t sub = pt->u.battle.sub_type;

    switch (sub) {
    case BFX_SUB_SHADOW_WISP:
    case BFX_SUB_SHADOW_MOTE:
        return bfx_shadow_render_particle(pt, px, py, u, tick, big, out);
    case BFX_SUB_WATER_DROPLET:
        return bfx_water_render_particle(pt, px, py, u, tick, big, out);
    case BFX_SUB_LIGHTNING_SPARK:
    case BFX_SUB_LIGHTNING_EMBER:
        return bfx_lightning_render_particle(pt, px, py, u, tick, big, out);
    case BFX_SUB_FIRE_EMBER:
    case BFX_SUB_FIRE_SMOKE:
        return bfx_fire_render_particle(pt, px, py, u, tick, big, out);
    case BFX_SUB_FROST_FLAKE:
        return bfx_ice_render_particle(pt, px, py, u, tick, big, out);
    default:
        break;
    }

    float r = 1.0f, g = 1.0f, b = 1.0f;
    float a = pt->alpha;
    float pw = 1.0f, ph = 1.0f;

    if (sub == BFX_SUB_DUST_PUFF) {
        float soft_flag = 0.0f;
        if (u < 0.32f) {
            r = 0.94f; g = 0.90f; b = 0.78f; a *= 0.88f;
            pw = big ? 3.0f : 2.0f; ph = 2.0f;
        } else if (u < 0.68f) {
            r = 0.80f; g = 0.73f; b = 0.58f; a *= 0.76f;
            soft_flag = -1.0f;
            pw = 2.0f; ph = 2.0f;
        } else {
            if ((tick & 1) != 0) return false;
            r = 0.62f; g = 0.55f; b = 0.42f; a *= 0.58f;
            pw = 1.0f; ph = 1.0f;
        }
        bfx_fill_pixel_particle(out, px, py, pw, ph, r, g, b, a, 0.0f, pt->layer_mask, soft_flag);
        return true;
    }

    if (sub >= BFX_SUB_AURA_TWINKLE) {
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
            r = 1.00f; g = 0.96f; b = 0.78f;
            if (big) { pw = 2.0f; ph = 2.0f; }
        } else if (u < 0.50f) {
            r = 1.00f; g = 0.69f; b = 0.26f;
            if (big && sub == BFX_SUB_SPARK) { pw = 2.0f; ph = 1.0f; }
        } else if (u < 0.78f) {
            r = 0.95f; g = 0.32f; b = 0.09f;
            a *= 0.88f;
        } else {
            if ((tick & 1) != 0) return false;
            r = 0.55f; g = 0.14f; b = 0.06f;
            a *= 0.70f;
        }
        break;

    case BATTLE_FX_LIGHTNING: {
        bool horiz = fabsf(pt->vx) >= fabsf(pt->vy);
        if (u < 0.32f) {
            r = 1.00f; g = 1.00f; b = 1.00f;
            if (big) { pw = horiz ? 2.0f : 1.0f; ph = horiz ? 1.0f : 2.0f; }
        } else if (u < 0.68f) {
            r = 0.52f; g = 0.90f; b = 1.00f;
            if (big && ((tick & 1) == 0)) {
                pw = horiz ? 2.0f : 1.0f;
                ph = horiz ? 1.0f : 2.0f;
            }
        } else {
            if (((tick + pt->variant) & 1) != 0) return false;
            r = 0.20f; g = 0.44f; b = 0.92f;
            a *= 0.78f;
        }
        break;
    }

    case BATTLE_FX_ICE: {
        bool twinkle = ((tick + pt->variant * 2) % 4) == 0;
        if (u < 0.22f || twinkle) {
            r = 1.00f; g = 1.00f; b = 1.00f;
            if (big && u < 0.28f) { pw = 2.0f; ph = 2.0f; }
        } else if (u < 0.62f) {
            r = 0.76f; g = 0.96f; b = 1.00f;
            a *= 0.92f;
        } else if (u < 0.85f) {
            r = 0.38f; g = 0.76f; b = 0.98f;
            a *= 0.80f;
        } else {
            if ((tick & 1) != 0) return false;
            r = 0.20f; g = 0.48f; b = 0.84f;
            a *= 0.62f;
        }
        break;
    }

    case BATTLE_FX_SHADOW:
        if (u < 0.24f) {
            r = 0.93f; g = 0.85f; b = 1.00f;
            if (big) { pw = 2.0f; ph = 2.0f; }
        } else if (u < 0.56f) {
            r = 0.66f; g = 0.38f; b = 0.96f;
        } else if (u < 0.82f) {
            r = 0.38f; g = 0.16f; b = 0.74f;
            a *= 0.84f;
        } else {
            if ((tick & 1) != 0) return false;
            r = 0.20f; g = 0.08f; b = 0.42f;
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
            if ((tick & 1) != 0) return false;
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
        if (crit_gold && sub == BFX_SUB_MOTE) {
            if (u < 0.35f) {
                r = 1.00f; g = 1.00f; b = 0.92f;
                pw = 2.0f; ph = 2.0f;
            } else if (u < 0.72f) {
                r = 1.00f; g = 0.84f; b = 0.24f;
                pw = ((tick & 1) == 0) ? 2.0f : 1.0f;
                ph = ((tick & 1) == 0) ? 1.0f : 2.0f;
            } else {
                if ((tick & 1) != 0) return false;
                r = 0.94f; g = 0.56f; b = 0.14f;
                a *= 0.78f;
            }
        } else if (u < 0.30f) {
            r = 1.00f; g = 0.99f; b = crit_gold ? 0.84f : 0.94f;
            if (big) { pw = horiz ? 2.0f : 1.0f; ph = horiz ? 1.0f : 2.0f; }
        } else if (u < 0.68f) {
            if (crit_gold) { r = 1.00f; g = 0.84f; b = 0.28f; }
            else           { r = 1.00f; g = 0.88f; b = 0.52f; }
        } else {
            if ((tick & 1) != 0) return false;
            r = 0.88f; g = 0.52f; b = 0.16f;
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

/* ---- Shared residue pool, lifecycle, sprite shake, and emission ---- */

void lp_battle_reset(void)
{
    memset(g_residues, 0, sizeof g_residues);
    bfx_ice_reset();
    bfx_lightning_reset();
    bfx_water_reset();
    bfx_shadow_reset();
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
        dx_per_f[f] = bfx_ice_sprite_shake_dx((uint8_t)f);
        dy_per_f[f] = 0;
        bfx_lightning_sprite_shake((uint8_t)f, &dx_per_f[f], &dy_per_f[f]);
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

void lighting_particles_battle_residue(const BattleGroundResidueDesc *desc)
{
    if (desc == NULL || desc->kind == BATTLE_RESIDUE_NONE) {
        return;
    }

    float rx = (desc->rx > 2.0f) ? desc->rx : (desc->satellite ? 9.0f : 16.0f);
    float ry = (desc->ry > 1.5f) ? desc->ry : (rx * 0.42f);
    float life = desc->satellite ? lp_rand_range(1.75f, 2.05f) : 2.20f;
    if (desc->kind == BATTLE_RESIDUE_FIRE) {
        float pl = bfx_fire_patch_life(desc->surface);
        life = desc->satellite ? (pl * lp_rand_range(0.76f, 0.88f)) : pl;
    } else if (desc->kind == BATTLE_RESIDUE_LIGHTNING) {
        float pl = bfx_lightning_patch_life(desc->surface);
        life = desc->satellite ? (pl * lp_rand_range(0.72f, 0.88f)) : pl;
    } else if (desc->kind == BATTLE_RESIDUE_WATER) {
        float pl = bfx_water_patch_life(desc->surface);
        life = desc->satellite ? (pl * lp_rand_range(0.74f, 0.92f)) : pl;
    } else if (desc->kind == BATTLE_RESIDUE_SHADOW) {
        float pl = bfx_shadow_patch_life(desc->surface);
        life = desc->satellite ? (pl * lp_rand_range(0.70f, 0.86f)) : pl;
    }
    float merge_r = desc->satellite ? 10.0f : 14.0f;

    int slot = -1;
    for (int i = 0; i < BATTLE_RESIDUES_MAX; i++) {
        if (g_residues[i].active && g_residues[i].kind == desc->kind) {
            float dx = g_residues[i].x - desc->x;
            float dy = g_residues[i].y - desc->y;
            if (dx * dx + dy * dy <= merge_r * merge_r) {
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
        switch (res->kind) {
        case BATTLE_RESIDUE_FIRE:
            bfx_fire_step_residue(ctx, res);
            break;
        case BATTLE_RESIDUE_LIGHTNING:
            bfx_lightning_step_residue(ctx, res);
            break;
        case BATTLE_RESIDUE_WATER:
            bfx_water_step_residue(ctx, res);
            break;
        case BATTLE_RESIDUE_SHADOW:
            bfx_shadow_step_residue(ctx, res);
            break;
        default:
            break;
        }
    }

    /* Preserve exact overlay stepping order for deterministic RNG parity. */
    bfx_lightning_step_overlays(ctx);
    bfx_water_step_overlays(ctx);
    bfx_shadow_step_overlays(ctx);
    bfx_ice_step_overlays(ctx);
}

void lp_battle_emit_residues(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                             int shake_x, int shake_y)
{
    int primary_count = 0;
    bool has_fire = false;
    bool has_lgt = false;
    bool has_wtr = false;
    bool has_shd = false;
    bool any = bfx_ice_has_active() || bfx_lightning_has_active()
            || bfx_water_has_active() || bfx_shadow_has_active();

    for (int i = 0; i < BATTLE_RESIDUES_MAX; i++) {
        if (g_residues[i].active) {
            any = true;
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
    if (!any) {
        return;
    }

    /* Reserve generous headroom in the 256-slot buffer for ballistic sparks, droplets, wisps, and smoke. */
    uint32_t reserve = has_fire ? 116u : (has_lgt ? 84u : (has_shd ? 72u : (has_wtr ? 64u : 44u)));
    uint32_t res_cap = (max_count > reserve) ? (max_count - reserve) : max_count;

    /* 1. Background scenery frost patches first (deepest layer). */
    bfx_ice_emit_bg_frost(out, out_count, res_cap, shake_x, shake_y);

    /* 2. Satellite environmental patches, then primary under-target ground residues. */
    for (int pass = 0; pass < 2; pass++) {
        bool want_sat = (pass == 0);
        for (int i = 0; i < BATTLE_RESIDUES_MAX; i++) {
            if (!g_residues[i].active || g_residues[i].satellite != want_sat) {
                continue;
            }
            switch (g_residues[i].kind) {
            case BATTLE_RESIDUE_ICE:
                bfx_ice_emit_residue(&g_residues[i], primary_count, out, out_count, res_cap,
                                     shake_x, shake_y);
                break;
            case BATTLE_RESIDUE_FIRE:
                bfx_fire_emit_residue(&g_residues[i], primary_count, out, out_count, res_cap,
                                      shake_x, shake_y);
                break;
            case BATTLE_RESIDUE_LIGHTNING:
                bfx_lightning_emit_residue(g_residues, i, primary_count, out, out_count, res_cap,
                                           shake_x, shake_y);
                break;
            case BATTLE_RESIDUE_WATER:
                bfx_water_emit_residue(&g_residues[i], primary_count, out, out_count, res_cap,
                                       shake_x, shake_y);
                break;
            case BATTLE_RESIDUE_SHADOW:
                bfx_shadow_emit_residue(&g_residues[i], primary_count, out, out_count, res_cap,
                                        shake_x, shake_y);
                break;
            default:
                break;
            }
        }
    }

    /* 3. Broken ice pieces and silhouette-masked sprite overlays. */
    bfx_ice_emit_debris_and_sprites(out, out_count, res_cap, shake_x, shake_y);
    bfx_lightning_emit_sprites(out, out_count, res_cap);
    bfx_water_emit_sprites(out, out_count, res_cap);
    bfx_shadow_emit_sprites(out, out_count, res_cap);
}
