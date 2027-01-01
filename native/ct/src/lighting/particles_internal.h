/*
 * particles_internal.h: private shared types, dense pool helpers, and per-kind
 * dispatch interface for the modular 16-bit 2D particle simulator.
 *
 * All files under src/lighting/ are excluded from gameplay state (NOT_STATE)
 * and stripped cleanly when CT_LIGHTING=OFF.
 */
#ifndef CT_PARTICLES_INTERNAL_H
#define CT_PARTICLES_INTERNAL_H

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "lighting/lighting_config.h"
#include "lighting/lighting_scene_internal.h"
#include "nshvc/nshvc.h"
#include "system/types.h"

enum {
    SIM_PARTICLES_MAX    = NSHVC_PARTICLES_MAX,
    PARTICLE_KIND_COUNT  = 18,
    PARTICLE_KIND_BATTLE = 0xFE,
    PARTICLE_KIND_BURST  = 0xFF
};

enum {
    FF_OFF      = 0,
    FF_RISE_DIM = 1,
    FF_PEAK     = 2,
    FF_FALL_DIM = 3
};

typedef struct SimParticle {
    bool    screen_space;   /* false: map world-space; true: picture-dot screen-space */
    int8_t  emitter_idx;    /* scene emitter index, -1 burst, -2 auto gate, -3 auto era */
    uint8_t kind;           /* PARTICLE_EMBERS..PARTICLE_ERA_VOLCANIC, or PARTICLE_KIND_BURST */
    uint8_t shape;          /* NSHVC_PARTICLE_SOFT, SPARK, or PIXEL */
    uint8_t layer_mask;     /* NSHVC_LIGHT_* visibility mask (0 = all) */
    uint8_t variant;        /* archetype-specific sub-variant */

    float x, y;
    float spawn_x, spawn_y;
    float vx, vy;
    float phase;
    float age, life;        /* seconds */
    float size;
    float r, g, b;
    float alpha;
    float additivity;
    float softness;

    union {
        struct {
            float vy_end;
            float max_rise;
            float swirl_amp;
            float swirl_omega;
        } ember;
        struct {
            uint8_t state;  /* FF_OFF..FF_FALL_DIM */
            bool    dying;
            float   timer;
            float   peak_len;
            float   dir_timer;
            float   excl_x, excl_y, excl_r;
        } firefly;
        struct {
            float glint_start;
            float jitter_timer;
            float swirl_amp;
            float swirl_omega;
            float pulse_freq;
            float pulse_depth;
            float excl_x, excl_y, excl_r;
        } mote;
        struct {
            uint8_t slot;
            float   max_rise;
            float   swirl_amp;
            float   swirl_omega;
        } brazier;
        struct {
            float target_x, target_y;
            bool  right_hand;
        } siphon;
        struct {
            uint8_t slot;
            bool    violet;
            float   cx, cy, rim_r;
            float   start_r;
            float   omega;
        } gate;
        struct {
            float ax, ay;
            float drag;
            float swirl_amp;
            float swirl_omega;
            bool  cool_color;
        } burst;
        struct {
            uint8_t elem;       /* BattleFxElem */
            uint8_t sub_type;   /* 0: crisp spark/glint, 1: trail ember/mote */
            float   ax, ay;
            float   drag;
            float   swirl_amp;
            float   swirl_omega;
        } battle;
    } u;
} SimParticle;

typedef struct ParticleStepCtx {
    const LightingScene *scene;
    const float *smooth_w;
    float dt;
    float dt_frames;
    float pic_w;
    float pic_h;
    float cam_dx;
    float cam_dy;
    u16   place;
    bool  world;
    bool  battle;
    bool  allow_pop;
} ParticleStepCtx;

typedef struct ParticleRenderCtx {
    bool world;
} ParticleRenderCtx;

typedef struct ParticleKindOps {
    void (*step_emitter)(const ParticleStepCtx *ctx, int em_idx,
                         const ParticleEmitter *em, float fade);
    bool (*step_particle)(const ParticleStepCtx *ctx, SimParticle *pt);
    bool (*render_particle)(const ParticleRenderCtx *ctx, const SimParticle *pt,
                            float px, float py, nshvc_particle *out);
} ParticleKindOps;

/* ---- Shared dense pool, RNG & helper functions (lighting_particles.c) ---- */

float lp_rand01(void);
float lp_rand_range(float lo, float hi);
SimParticle *lp_alloc(void);
const SimParticle *lp_pool(int *out_count);
float *lp_emit_timer(int em_idx);
int lp_count_emitter(int em_idx);
int lp_count_kind_variant(int em_idx, uint8_t kind, uint8_t variant);
uint8_t lp_emitter_layer_mask(const ParticleEmitter *em, uint8_t default_mask);
void lp_find_exclusion_anchor(const LightingScene *S, const ParticleEmitter *em,
                              float *out_x, float *out_y, float *out_r);
bool lp_step_ballistic(const ParticleStepCtx *ctx, SimParticle *pt);
bool lp_render_soft_spark(const ParticleRenderCtx *ctx, const SimParticle *pt,
                          float px, float py, nshvc_particle *out);

static inline float lp_tick15_frac(float age, float life, int *out_tick)
{
    int tick = (int)floorf(age * 15.0f);
    if (out_tick != NULL) {
        *out_tick = tick;
    }
    if (life <= 0.001f) {
        return 1.0f;
    }
    return ls_clampf(((float)tick / 15.0f) / life, 0.0f, 1.0f);
}

static inline void lp_emit_pixel(nshvc_particle *out, float px, float py,
                                 float pw, float ph, float r, float g, float b,
                                 float alpha, uint8_t layer_mask)
{
    *out = (nshvc_particle){
        .x = floorf(px),
        .y = floorf(py),
        .size = 1.0f,
        .r = r, .g = g, .b = b,
        .alpha = alpha,
        .additivity = 0.0f,
        .vx = pw,
        .vy = ph,
        .shape = NSHVC_PARTICLE_PIXEL,
        .layer_mask = layer_mask,
        .softness = 0.0f
    };
}

/* ---- Domain ops tables & lifecycle hooks ---- */

extern const ParticleKindOps lp_ops_embers;
extern const ParticleKindOps lp_ops_fireflies;
extern const ParticleKindOps lp_ops_canopy;
extern const ParticleKindOps lp_ops_spores;
extern const ParticleKindOps lp_ops_sparks;
extern const ParticleKindOps lp_ops_dust;
extern const ParticleKindOps lp_ops_glimmer;

extern const ParticleKindOps lp_ops_brazier;
extern const ParticleKindOps lp_ops_black_wind;
extern const ParticleKindOps lp_ops_mana_siphon;
extern const ParticleKindOps lp_ops_altar_static;
void lp_sanctum_reset(bool seed_timers);

extern const ParticleKindOps lp_ops_time_gate;
void lp_gates_reset(void);
void lp_gates_step_auto(const ParticleStepCtx *ctx);

extern const ParticleKindOps lp_ops_era;
void lp_era_reset(bool seed_timers);
void lp_era_step_auto(const ParticleStepCtx *ctx);

extern const ParticleKindOps lp_ops_battle;
void lp_battle_reset(void);
void lp_battle_step(const ParticleStepCtx *ctx);
void lp_battle_emit_residues(nshvc_particle *out, uint32_t *out_count, uint32_t max_count,
                             int shake_x, int shake_y);

#endif
