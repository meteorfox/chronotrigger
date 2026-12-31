/*
 * particles_battle_internal.h: private shared types, pixel helpers, and per-element
 * module seams for the modular battle VFX particle system.
 *
 * All files under src/lighting/ are excluded from gameplay state (NOT_STATE)
 * and stripped cleanly when CT_LIGHTING=OFF.
 */
#ifndef CT_PARTICLES_BATTLE_INTERNAL_H
#define CT_PARTICLES_BATTLE_INTERNAL_H

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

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

enum {
    BFX_FLOOR_MASK      = (uint8_t)(NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP),
    BATTLE_RESIDUES_MAX = 14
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

/* Rounded multi-band pixel-art floor lobe shared by Fire snow-melt, Water, and Shadow. */
typedef struct BattlePixelLobe {
    float cx, cy;
    float rx, ry;
    u32   seed;
} BattlePixelLobe;

/* ---- Shared deterministic hash & pixel helpers ---- */

static inline float bfx_hash01(u32 seed, u32 salt)
{
    u32 h = seed ^ (salt * 0x9E3779B9u);
    h ^= h >> 16;
    h *= 0x85EBCA6Bu;
    h ^= h >> 13;
    h *= 0xC2B2AE35u;
    h ^= h >> 16;
    return (float)(h & 0x00FFFFFFu) * (1.0f / 16777216.0f);
}

static inline void bfx_fill_pixel_particle(nshvc_particle *out, float px, float py,
                                           float pw, float ph,
                                           float r, float g, float b,
                                           float alpha, float additivity,
                                           uint8_t layer_mask, float softness)
{
    *out = (nshvc_particle){
        .x = floorf(px),
        .y = floorf(py),
        .size = 1.0f,
        .r = r, .g = g, .b = b,
        .alpha = alpha,
        .additivity = additivity,
        .vx = pw, .vy = ph,
        .shape = NSHVC_PARTICLE_PIXEL,
        .layer_mask = layer_mask,
        .softness = softness
    };
}

/* ---- Shared core helpers implemented in particles_battle.c ---- */

SimParticle *bfx_alloc_pixel(uint8_t elem, uint8_t sub_type, uint8_t layer_mask);
bool bfx_fighter_pic_bounds(uint8_t fighter, float *x0, float *y0, float *w, float *h);
void bfx_emit_px(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                 float x, float y, float pw, float ph,
                 float r, float g, float b, float a, float add,
                 uint8_t layer_mask, bool dither);
void bfx_emit_floor_px(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                       float x, float y, float pw, float ph,
                       float r, float g, float b, float a, float add, bool dither);
void bfx_emit_curved_lobe(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                          const BattlePixelLobe *lb, float pad_x, float pad_y,
                          int bands, float r, float g, float b, float alpha, float add,
                          bool dither, bool top_rim, float rim_r, float rim_g,
                          float rim_b, float rim_a);

/* ---- Ice module (particles_battle_ice.c) ---- */

void bfx_ice_reset(void);
bool bfx_ice_has_active(void);
int  bfx_ice_sprite_shake_dx(uint8_t fighter);
void bfx_ice_step_overlays(const ParticleStepCtx *ctx);
bool bfx_ice_render_particle(const SimParticle *pt, float px, float py,
                             float u, int tick, bool big, nshvc_particle *out);
void bfx_ice_emit_bg_frost(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                           int shake_x, int shake_y);
void bfx_ice_emit_residue(const BattleGroundResidue *res, int primary_count,
                          nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                          int shake_x, int shake_y);
void bfx_ice_emit_debris_and_sprites(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                                     int shake_x, int shake_y);

/* ---- Fire module (particles_battle_fire.c) ---- */

float bfx_fire_patch_life(uint8_t surface);
void  bfx_fire_spawn_smoke(float x, float y, uint8_t smoke_mode,
                           float base_alpha, bool back_layer);
void  bfx_fire_step_residue(const ParticleStepCtx *ctx, BattleGroundResidue *res);
bool  bfx_fire_render_particle(const SimParticle *pt, float px, float py,
                               float u, int tick, bool big, nshvc_particle *out);
void  bfx_fire_emit_residue(const BattleGroundResidue *res, int primary_count,
                            nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                            int shake_x, int shake_y);

/* ---- Lightning module (particles_battle_lightning.c) ---- */

void  bfx_lightning_reset(void);
bool  bfx_lightning_has_active(void);
float bfx_lightning_patch_life(uint8_t surface);
void  bfx_lightning_sprite_shake(uint8_t fighter, int *out_dx, int *out_dy);
void  bfx_lightning_step_residue(const ParticleStepCtx *ctx, BattleGroundResidue *res);
void  bfx_lightning_step_overlays(const ParticleStepCtx *ctx);
bool  bfx_lightning_render_particle(const SimParticle *pt, float px, float py,
                                    float u, int tick, bool big, nshvc_particle *out);
void  bfx_lightning_emit_residue(const BattleGroundResidue *residues, int res_idx,
                                 int primary_count, nshvc_particle *out,
                                 uint32_t *out_count, uint32_t max_count,
                                 int shake_x, int shake_y);
void  bfx_lightning_emit_sprites(nshvc_particle *out, uint32_t *out_count, uint32_t max_count);

/* ---- Water module (particles_battle_water.c) ---- */

void  bfx_water_reset(void);
bool  bfx_water_has_active(void);
float bfx_water_patch_life(uint8_t surface);
void  bfx_water_step_particle(SimParticle *pt);
void  bfx_water_step_residue(const ParticleStepCtx *ctx, BattleGroundResidue *res);
void  bfx_water_step_overlays(const ParticleStepCtx *ctx);
bool  bfx_water_render_particle(const SimParticle *pt, float px, float py,
                                float u, int tick, bool big, nshvc_particle *out);
void  bfx_water_emit_residue(const BattleGroundResidue *res, int primary_count,
                             nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                             int shake_x, int shake_y);
void  bfx_water_emit_sprites(nshvc_particle *out, uint32_t *out_count, uint32_t max_count);

/* ---- Shadow module (particles_battle_shadow.c) ---- */

void  bfx_shadow_reset(void);
bool  bfx_shadow_has_active(void);
float bfx_shadow_patch_life(uint8_t surface);
void  bfx_shadow_step_residue(const ParticleStepCtx *ctx, BattleGroundResidue *res);
void  bfx_shadow_step_overlays(const ParticleStepCtx *ctx);
bool  bfx_shadow_render_particle(const SimParticle *pt, float px, float py,
                                 float u, int tick, bool big, nshvc_particle *out);
void  bfx_shadow_emit_residue(const BattleGroundResidue *res, int primary_count,
                              nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                              int shake_x, int shake_y);
void  bfx_shadow_emit_sprites(nshvc_particle *out, uint32_t *out_count, uint32_t max_count);

#endif
