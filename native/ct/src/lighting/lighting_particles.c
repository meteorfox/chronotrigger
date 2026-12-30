/*
 * lighting_particles.c: deterministic, run-ahead-safe 16-bit pixel-art 2D particle simulator
 * for Chrono Trigger scenes (integer-snapped campfire embers, rare perimeter fireflies,
 * low-contrast canopy moon-motes) and transient screen-space bursts (battle magic sparks).
 *
 * Every field particle respects strict 1:1 SNES dot scale, integer pixel snapping,
 * 12-15 FPS animation cadence, zero soft-alpha blur/bloom, and V_WHO layer occlusion
 * so outer particles naturally tuck behind foreground foliage and respect UI boxes.
 *
 * Keeps no gameplay state (excluded from state/run-ahead in CMakeLists.txt).
 */
#include <math.h>
#include <string.h>

#include "field/field_frame.h"
#include "field/field_map.h"
#include "field/field_objects.h"
#include "field/field_video.h"
#include "lighting/lighting_particles.h"
#include "lighting/lighting_scene_internal.h"
#include "system/game.h"
#include "video/picture.h"
#include "video/view.h"

enum {
    SIM_PARTICLES_MAX = NSHVC_PARTICLES_MAX,
    MAX_TRACKED_BRAZIERS = 32,
    MAX_TRACKED_GATES = 8
};

typedef struct TrackedTimeGate {
    bool  active;
    bool  expanded;         /* false: resting 0x97 orb (~7.5px); true: open 0x57 vortex */
    float cx, cy;           /* portal center in world dots */
    float rim_r;            /* live circular portal rim radius in dots */
    float spawn_timer;      /* frames until next 1x1 spiral mote */
    float angle_cursor;     /* golden-angle phase so 6-8 motes stay evenly spaced */
} TrackedTimeGate;

typedef struct TrackedBrazier {
    bool active;
    u8   layer;
    u16  col, row;
    float wx, wy;
    float idle_timer;       /* frames until next idle cold ember from this brazier */
} TrackedBrazier;

enum {
    FF_OFF = 0,
    FF_RISE_DIM = 1,
    FF_PEAK = 2,
    FF_FALL_DIM = 3
};

typedef struct SimParticle {
    bool  active;
    bool  screen_space;     /* false: map world-space; true: picture-dot screen-space */
    int8_t emitter_idx;     /* owning scene emitter index, or -1 for burst */
    uint8_t kind;           /* PARTICLE_EMBERS..PARTICLE_CANOPY, or 0xFF for burst */
    uint8_t shape;          /* NSHVC_PARTICLE_SOFT, SPARK, or PIXEL */
    uint8_t layer_mask;     /* NSHVC_LIGHT_* visibility mask (0 = all) */
    uint8_t variant;        /* e.g. 0 = 2x2 ignition ember, 1 = 1x2 ignition ember */
    float x, y;
    float spawn_x, spawn_y;
    float vx, vy;
    float vy_end;           /* target decelerated vy for embers (px/s) */
    float ax, ay;
    float drag;
    float swirl_amp;        /* ember horizontal sine sway amplitude (dots) */
    float swirl_omega;      /* radians per second */
    float phase;
    float age, life;        /* seconds */
    float max_rise;         /* hard vertical travel ceiling (dots, embers) */
    float size;
    float r, g, b;
    float alpha;
    float additivity;
    float softness;
    bool  cool_color;       /* for burst fire sparks */

    /* Firefly blink & wander state (60 Hz frame counters) */
    uint8_t ff_state;       /* FF_OFF..FF_FALL_DIM */
    float ff_timer;         /* remaining frames in current blink state */
    float ff_peak_len;      /* peak duration (16..24 frames) */
    float ff_dir_timer;     /* frames until next gentle direction update (~60f) */
    bool  ff_dying;         /* crossed into campfire exclusion zone: step down & despawn */
    float excl_x, excl_y;   /* campfire exclusion center (world dots) */
    float excl_r;           /* circular exclusion radius (68 dots) */

    /* Canopy moon-mote glint window & horizontal jitter */
    float glint_start;      /* normalized lifespan [0..1] when brief glint starts */
    float jitter_timer;     /* frames until next +/-1px horizontal nudge (~45f) */
} SimParticle;

static SimParticle pool[SIM_PARTICLES_MAX];
static float emit_timer[LIGHT_EMITTERS_MAX];
static bool wind_gust_active[LIGHT_EMITTERS_MAX];
static float wind_gust_timer[LIGHT_EMITTERS_MAX];
static float song28_elapsed;
static bool song28_was_playing;
static bool black_wind_cue_prev;
static bool black_wind_dlg_prev;
static TrackedBrazier tracked_braziers[MAX_TRACKED_BRAZIERS];
static TrackedTimeGate tracked_gates[MAX_TRACKED_GATES];
static bool braziers_primed;
static u16 last_place = 0xFFFF;
static bool last_world;
static bool last_battle;
static double last_t = -1.0;
static u32 rng_state = 0x9E3779B9u;

static float rand01(void)
{
    u32 x = rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_state = x ? x : 0xA5A5A5A5u;
    return (float)(rng_state & 0x00FFFFFFu) * (1.0f / 16777216.0f);
}

static float rand_range(float lo, float hi)
{
    return lo + (hi - lo) * rand01();
}

static SimParticle *alloc_slot(void)
{
    int oldest = 0;
    float best_frac = -1.0f;
    for (int i = 0; i < SIM_PARTICLES_MAX; i++) {
        if (!pool[i].active) {
            return &pool[i];
        }
        float frac = pool[i].life > 0.001f ? (pool[i].age / pool[i].life) : 1.0f;
        if (frac > best_frac) {
            best_frac = frac;
            oldest = i;
        }
    }
    return &pool[oldest];
}

static int count_emitter_active(int em_idx)
{
    int n = 0;
    for (int i = 0; i < SIM_PARTICLES_MAX; i++) {
        if (pool[i].active && pool[i].emitter_idx == em_idx) {
            n++;
        }
    }
    return n;
}

static int count_lit_fireflies(void)
{
    int n = 0;
    for (int i = 0; i < SIM_PARTICLES_MAX; i++) {
        if (pool[i].active && pool[i].kind == PARTICLE_FIREFLIES && pool[i].ff_state != FF_OFF) {
            n++;
        }
    }
    return n;
}

static void find_exclusion_anchor(const LightingScene *S, const ParticleEmitter *em,
                                  float *out_x, float *out_y)
{
    if (S != NULL && S->light_count > 0) {
        *out_x = S->lights[0].wx;
        *out_y = S->lights[0].wy;
        return;
    }
    *out_x = em->wx;
    *out_y = em->wy;
}

void lighting_particles_reset(void)
{
    memset(pool, 0, sizeof pool);
    memset(emit_timer, 0, sizeof emit_timer);
    memset(wind_gust_active, 0, sizeof wind_gust_active);
    memset(wind_gust_timer, 0, sizeof wind_gust_timer);
    song28_elapsed = 0.0f;
    song28_was_playing = false;
    black_wind_cue_prev = false;
    black_wind_dlg_prev = false;
    memset(tracked_braziers, 0, sizeof tracked_braziers);
    memset(tracked_gates, 0, sizeof tracked_gates);
    braziers_primed = false;
    last_place = 0xFFFF;
    last_t = -1.0;
}

void lighting_particles_burst(const ParticleBurst *burst)
{
    if (burst == NULL || burst->count <= 0) {
        return;
    }
    int n = burst->count;
    if (n > 96) n = 96;
    for (int i = 0; i < n; i++) {
        SimParticle *pt = alloc_slot();
        memset(pt, 0, sizeof *pt);
        float ang = burst->full_circle
                  ? rand_range(0.0f, 6.2831853f)
                  : (burst->angle_center + rand_range(-burst->angle_spread, burst->angle_spread));
        float sp = rand_range(burst->speed_min, burst->speed_max);
        float rad = rand01() * burst->spread;
        float pos_ang = rand_range(0.0f, 6.2831853f);

        pt->active = true;
        pt->screen_space = true;
        pt->emitter_idx = -1;
        pt->kind = 0xFF;
        pt->shape = burst->shape;
        pt->layer_mask = NSHVC_LIGHT_ALL;
        pt->x = burst->x + cosf(pos_ang) * rad;
        pt->y = burst->y + sinf(pos_ang) * rad;
        pt->vx = cosf(ang) * sp;
        pt->vy = sinf(ang) * sp;
        pt->ax = 0.0f;
        pt->ay = burst->gravity;
        pt->drag = burst->drag > 0.0f ? burst->drag : 1.8f;
        pt->swirl_amp = (burst->shape == NSHVC_PARTICLE_SOFT) ? 6.0f : 0.0f;
        pt->swirl_omega = rand_range(3.0f, 6.5f);
        pt->phase = rand_range(0.0f, 6.2831853f);
        pt->age = 0.0f;
        pt->life = rand_range(burst->life_min, burst->life_max);
        pt->size = rand_range(burst->size_min, burst->size_max);
        pt->r = burst->r;
        pt->g = burst->g;
        pt->b = burst->b;
        pt->alpha = burst->alpha;
        pt->additivity = burst->additivity;
        pt->softness = (burst->shape == NSHVC_PARTICLE_SPARK) ? 0.45f : 0.72f;
        pt->cool_color = (burst->r > 0.85f && burst->g > 0.30f && burst->b < 0.35f);
    }
}

/* Picks an outer-viewport position strictly outside the campfire circular exclusion zone. */
static bool pick_perimeter_point(const ParticleEmitter *em, float excl_x, float excl_y, float excl_r,
                                 bool canopy_zone, float *out_x, float *out_y)
{
    for (int tries = 0; tries < 24; tries++) {
        float x, y;
        if (canopy_zone) {
            x = em->wx + rand_range(-em->spread_x, em->spread_x);
            y = em->wy + rand_range(-em->spread_y, em->spread_y);
        } else {
            /* Concentrate spawns in the outer 25% framing band: left/right trees, bushes, upper canopy. */
            float zone = rand01();
            if (zone < 0.36f) {
                /* Left tree perimeter */
                x = em->wx - rand_range(em->spread_x * 0.56f, em->spread_x);
                y = em->wy + rand_range(-em->spread_y, em->spread_y * 0.45f);
            } else if (zone < 0.72f) {
                /* Right tree perimeter */
                x = em->wx + rand_range(em->spread_x * 0.56f, em->spread_x);
                y = em->wy + rand_range(-em->spread_y, em->spread_y * 0.45f);
            } else {
                /* Upper canopy & far background gaps */
                x = em->wx + rand_range(-em->spread_x * 0.92f, em->spread_x * 0.92f);
                y = em->wy - rand_range(em->spread_y * 0.68f, em->spread_y);
            }
        }
        float dx = x - excl_x;
        float dy = y - excl_y;
        if (dx * dx + dy * dy >= excl_r * excl_r) {
            *out_x = x;
            *out_y = y;
            return true;
        }
    }
    return false;
}

static void spawn_from_emitter(const LightingScene *S, int em_idx, const ParticleEmitter *em, float fade)
{
    float excl_x = em->wx, excl_y = em->wy;
    find_exclusion_anchor(S, em, &excl_x, &excl_y);
    const float excl_r = 68.0f;

    float sx = em->wx + rand_range(-em->spread_x, em->spread_x);
    float sy = em->wy + rand_range(-em->spread_y, em->spread_y);

    if (em->kind == PARTICLE_FIREFLIES) {
        if (!pick_perimeter_point(em, excl_x, excl_y, excl_r + 6.0f, false, &sx, &sy)) {
            return;
        }
    } else if (em->kind == PARTICLE_CANOPY) {
        if (!pick_perimeter_point(em, excl_x, excl_y, excl_r, true, &sx, &sy)) {
            return;
        }
    }

    SimParticle *pt = alloc_slot();
    memset(pt, 0, sizeof *pt);
    pt->active = true;
    pt->screen_space = false;
    pt->emitter_idx = (int8_t)em_idx;
    pt->kind = (uint8_t)em->kind;
    pt->x = sx;
    pt->y = sy;
    pt->spawn_x = sx;
    pt->spawn_y = sy;
    pt->phase = rand_range(0.0f, 6.2831853f);
    pt->age = 0.0f;
    pt->r = em->r;
    pt->g = em->g;
    pt->b = em->b;
    pt->alpha = em->alpha * fade;
    pt->excl_x = excl_x;
    pt->excl_y = excl_y;
    pt->excl_r = excl_r;

    float sp = em->speed;
    switch (em->kind) {
    case PARTICLE_EMBERS: {
        /* 6x3 tight box, 50-85f life, 20-28px ceiling, integer-snapped gentle sine sway. */
        float life_frames = rand_range(50.0f, 85.0f);
        float period_frames = rand_range(90.0f, 120.0f);
        pt->shape = NSHVC_PARTICLE_PIXEL;
        pt->layer_mask = NSHVC_LIGHT_ALL;
        pt->variant = (rand01() < 0.50f) ? 1 : 0; /* 2x2 or 1x2 at ignition */
        pt->life = life_frames / 60.0f;
        pt->max_rise = rand_range(20.0f, 28.0f);
        pt->vx = 0.0f;
        pt->vy = -rand_range(0.35f, 0.50f) * 60.0f * sp;
        pt->vy_end = -0.15f * 60.0f * sp;
        pt->swirl_amp = rand_range(1.0f, 2.0f);
        pt->swirl_omega = (6.2831853f / period_frames) * 60.0f;
        pt->size = 1.0f;
        pt->additivity = 0.0f;
        pt->softness = 0.0f;
        break;
    }
    case PARTICLE_FIREFLIES: {
        /* 1x1 muted chartreuse pixel, long dark drift (150-300f), max 2 lit, >=50% behind BG1 foliage. */
        float ang = rand_range(0.0f, 6.2831853f);
        float spd = rand_range(0.08f, 0.15f) * 60.0f * sp;
        pt->shape = NSHVC_PARTICLE_PIXEL;
        pt->layer_mask = (rand01() < 0.60f)
                       ? (uint8_t)(NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP)
                       : (uint8_t)(NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP);
        pt->life = rand_range(18.0f, 30.0f);
        pt->vx = cosf(ang) * spd;
        pt->vy = sinf(ang) * spd;
        pt->size = 1.0f;
        pt->additivity = 0.0f;
        pt->softness = 0.0f;
        pt->ff_state = FF_OFF;
        pt->ff_timer = rand_range(150.0f, 300.0f);
        pt->ff_peak_len = rand_range(16.0f, 24.0f);
        pt->ff_dir_timer = rand_range(35.0f, 65.0f);
        pt->ff_dying = false;
        break;
    }
    case PARTICLE_CANOPY: {
        /* 1x1 low-contrast slate moon-mote tucked strictly behind BG1 foliage. */
        pt->shape = NSHVC_PARTICLE_PIXEL;
        pt->layer_mask = (uint8_t)(NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP);
        pt->life = em->life * rand_range(0.75f, 1.35f);
        pt->vx = 0.06f * 60.0f * sp;
        pt->vy = 0.08f * 60.0f * sp;
        pt->size = 1.0f;
        pt->additivity = 0.0f;
        pt->softness = 0.0f;
        pt->glint_start = rand_range(0.18f, 0.78f);
        pt->jitter_timer = rand_range(20.0f, 45.0f);
        break;
    }
    case PARTICLE_BLACK_WIND: {
        /* Razor-thin 4x1 or 6x1 horizontal floor wind streak strictly under sprites (Layer 2).
           Sweeps left-to-right across the corridor to match Song 0x28 stereo pan (0 -> 254)
           and Magus's billowing cape animation (0x22). */
        float pic_w = (float)(SCREEN_WIDTH + view.margin * 2);
        float pic_h = (float)(SCREEN_LINES + picture_rows_above() * 2);
        float y_lo = 74.0f;
        float y_hi = pic_h - 14.0f;
        if (dialogue_is_open()) {
            if (dialogue.place == DIALOGUE_BOTTOM) {
                y_hi = pic_h - 82.0f;
            } else if (dialogue.place == DIALOGUE_TOP) {
                y_lo = 84.0f;
            }
        }
        if (y_hi < y_lo + 16.0f) {
            y_hi = y_lo + 16.0f;
        }
        pt->screen_space = true;
        pt->shape = NSHVC_PARTICLE_PIXEL;
        pt->layer_mask = (uint8_t)(NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP);
        pt->variant = (rand01() < 0.50f) ? 4 : 6; /* 4x1 or 6x1 horizontal pixel line */
        pt->x = rand_range(-8.0f, pic_w - 48.0f);
        pt->y = rand_range(y_lo, y_hi);
        pt->spawn_x = pt->x;
        pt->spawn_y = pt->y;
        pt->vx = rand_range(2.5f, 3.5f) * 60.0f * sp;
        pt->vy = 0.0f;
        pt->life = rand_range(20.0f, 30.0f) / 60.0f;
        pt->size = 1.0f;
        pt->additivity = 0.0f;
        pt->softness = 0.0f;
        break;
    }
    case PARTICLE_MANA_SIPHON: {
        /* 1x1 ritual mote pulled inward along a tightening horizontal curve toward Magus's raised hands. */
        float side = (rand01() < 0.5f) ? -1.0f : 1.0f;
        float ang = rand_range(-0.85f, 0.85f);
        float rx = rand_range(em->spread_x * 0.66f, em->spread_x);
        float ry = rand_range(em->spread_y * 0.50f, em->spread_y);
        pt->shape = NSHVC_PARTICLE_PIXEL;
        pt->layer_mask = (uint8_t)(NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP);
        pt->x = em->wx + side * cosf(ang) * rx;
        pt->y = em->wy + sinf(ang) * ry;
        pt->spawn_x = pt->x;
        pt->spawn_y = pt->y;
        pt->excl_x = em->wx; /* siphon target X (Magus's raised hands) */
        pt->excl_y = em->wy; /* siphon target Y */
        pt->variant = (side > 0.0f) ? 1 : 0; /* curve handedness */
        pt->life = rand_range(40.0f, 60.0f) / 60.0f;
        pt->size = 1.0f;
        pt->additivity = 0.0f;
        pt->softness = 0.0f;
        break;
    }
    case PARTICLE_ALTAR_STATIC: {
        /* Rare 2x2 dark-magenta/white static tick snapping for 4 frames on stone tiles around the altar. */
        float ox = 0.0f, oy = 0.0f;
        for (int tries = 0; tries < 12; tries++) {
            ox = rand_range(-em->spread_x, em->spread_x);
            oy = rand_range(-em->spread_y, em->spread_y);
            if (ox * ox + oy * oy >= 16.0f * 16.0f) {
                break;
            }
        }
        pt->shape = NSHVC_PARTICLE_PIXEL;
        pt->layer_mask = (uint8_t)(NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP);
        pt->x = em->wx + ox;
        pt->y = em->wy + oy;
        pt->spawn_x = pt->x;
        pt->spawn_y = pt->y;
        pt->vx = 0.0f;
        pt->vy = 0.0f;
        pt->life = 4.0f / 60.0f;
        pt->size = 2.0f;
        pt->additivity = 0.0f;
        pt->softness = 0.0f;
        break;
    }
    case PARTICLE_TIME_GATE: {
        /* 1x1 cyan/white pixel spawned in a loose ring just outside a Time Gate's rim,
           pulled inward along a subtle clockwise spiral and vanishing at the rim. */
        float rim_r = em->spread_x > 8.0f ? em->spread_x : 22.0f;
        float r_start = rim_r + rand_range(10.0f, 20.0f);
        float ang = rand_range(0.0f, 6.2831853f);
        pt->shape = NSHVC_PARTICLE_PIXEL;
        pt->layer_mask = (uint8_t)(NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP);
        pt->variant = 0xFF; /* manual TOML emitter (not bound to a tracked gate slot) */
        pt->excl_x = em->wx;
        pt->excl_y = em->wy;
        pt->excl_r = rim_r;
        pt->spawn_x = r_start;
        pt->phase = ang;
        pt->swirl_omega = rand_range(0.55f, 0.90f) * sp;
        pt->x = em->wx + cosf(ang) * r_start;
        pt->y = em->wy + sinf(ang) * r_start;
        pt->life = rand_range(44.0f, 64.0f) / 60.0f;
        pt->size = 1.0f;
        pt->additivity = 0.0f;
        pt->softness = 0.0f;
        break;
    }
    case PARTICLE_SPORES:
        pt->shape = NSHVC_PARTICLE_PIXEL;
        pt->layer_mask = (uint8_t)(NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP);
        pt->life = em->life * rand_range(0.75f, 1.25f);
        pt->vx = rand_range(-3.0f, 3.0f) * sp;
        pt->vy = rand_range(-4.5f, -1.5f) * sp;
        pt->size = 1.0f;
        pt->additivity = 0.0f;
        pt->softness = 0.0f;
        break;
    case PARTICLE_SPARKS:
        pt->shape = NSHVC_PARTICLE_SPARK;
        pt->layer_mask = NSHVC_LIGHT_ALL;
        pt->life = em->life * rand_range(0.68f, 1.35f);
        pt->size = em->size * rand_range(0.75f, 1.25f);
        pt->vx = rand_range(-16.0f, 16.0f) * sp;
        pt->vy = rand_range(-34.0f, -14.0f) * sp;
        pt->ay = -5.0f * sp;
        pt->drag = 1.15f;
        pt->swirl_amp = rand_range(6.0f, 14.0f) * sp;
        pt->swirl_omega = rand_range(3.5f, 6.0f);
        pt->additivity = 1.0f;
        pt->softness = 0.45f;
        break;
    default: /* PARTICLE_DUST */
        pt->shape = NSHVC_PARTICLE_PIXEL;
        pt->layer_mask = NSHVC_LIGHT_ALL;
        pt->life = em->life * rand_range(0.75f, 1.25f);
        pt->vx = rand_range(-2.0f, 3.0f) * sp;
        pt->vy = rand_range(1.8f, 4.2f) * sp;
        pt->size = 1.0f;
        pt->additivity = 0.0f;
        pt->softness = 0.0f;
        break;
    }
}

static int count_brazier_idle(int em_idx, int brazier_slot)
{
    int n = 0;
    for (int i = 0; i < SIM_PARTICLES_MAX; i++) {
        const SimParticle *pt = &pool[i];
        if (pt->active && pt->emitter_idx == em_idx && pt->kind == PARTICLE_BRAZIER && pt->variant == 0) {
            if (brazier_slot < 0 || (int)pt->ff_state == brazier_slot) {
                n++;
            }
        }
    }
    return n;
}

static void spawn_brazier_ignition_pop(int em_idx, const ParticleEmitter *em, float wx, float wy, float fade)
{
    /* One-shot ignition pop: 4..5 upward sparks (2x2 -> 1x1), dying in 14 frames. */
    int count = 4 + (rand01() < 0.50f ? 1 : 0);
    for (int k = 0; k < count; k++) {
        SimParticle *pt = alloc_slot();
        memset(pt, 0, sizeof *pt);
        pt->active = true;
        pt->screen_space = false;
        pt->emitter_idx = (int8_t)em_idx;
        pt->kind = PARTICLE_BRAZIER;
        pt->shape = NSHVC_PARTICLE_PIXEL;
        pt->layer_mask = NSHVC_LIGHT_ALL; /* Layer 3 */
        pt->variant = 1; /* 1 = ignition pop */
        pt->x = wx + rand_range(-2.0f, 2.0f);
        pt->y = wy - 4.0f + rand_range(-1.0f, 1.0f);
        pt->spawn_x = pt->x;
        pt->spawn_y = pt->y;
        pt->vx = rand_range(-0.30f, 0.30f) * 60.0f * em->speed;
        pt->vy = -rand_range(1.20f, 1.80f) * 60.0f * em->speed;
        pt->age = 0.0f;
        pt->life = 14.0f / 60.0f;
        pt->size = 2.0f;
        pt->alpha = em->alpha * fade;
    }
}

static void spawn_brazier_idle_ember(int em_idx, int brazier_slot, const ParticleEmitter *em,
                                     float wx, float wy, float fade)
{
    /* Straight cold idle ember: 1x1, faster straighter draft (-0.55 px/f), minimal 1px sway, 35..50f life. */
    SimParticle *pt = alloc_slot();
    memset(pt, 0, sizeof *pt);
    float period_frames = rand_range(80.0f, 110.0f);
    pt->active = true;
    pt->screen_space = false;
    pt->emitter_idx = (int8_t)em_idx;
    pt->kind = PARTICLE_BRAZIER;
    pt->shape = NSHVC_PARTICLE_PIXEL;
    pt->layer_mask = NSHVC_LIGHT_ALL; /* Layer 3 */
    pt->variant = 0; /* 0 = idle cold ember */
    pt->ff_state = (uint8_t)brazier_slot;
    pt->x = wx + rand_range(-2.0f, 2.0f);
    pt->y = wy - 5.0f + rand_range(-1.0f, 1.0f);
    pt->spawn_x = pt->x;
    pt->spawn_y = pt->y;
    pt->vx = 0.0f;
    pt->vy = -rand_range(0.48f, 0.62f) * 60.0f * em->speed;
    pt->swirl_amp = 1.0f;
    pt->swirl_omega = (6.2831853f / period_frames) * 60.0f;
    pt->phase = rand_range(0.0f, 6.2831853f);
    pt->age = 0.0f;
    pt->life = rand_range(35.0f, 50.0f) / 60.0f;
    pt->max_rise = rand_range(22.0f, 28.0f);
    pt->size = 1.0f;
    pt->alpha = em->alpha * fade;
}

static void step_brazier_emitter(const LightingScene *S, const float smooth_w[LIGHT_STATES_MAX],
                                 int em_idx, const ParticleEmitter *em, float fade,
                                 float dt_frames, bool allow_pop)
{
    if (S == NULL || S->tile_rule_count <= 0) {
        return;
    }
    bool still_lit[MAX_TRACKED_BRAZIERS];
    memset(still_lit, 0, sizeof still_lit);

    bool layer_used[3] = { false, false, false };
    for (int ri = 0; ri < S->tile_rule_count; ri++) {
        if (S->tile_rules[ri].layer < 3) {
            layer_used[S->tile_rules[ri].layer] = true;
        }
    }

    for (unsigned layer = 0; layer < 3; layer++) {
        if (!layer_used[layer]) {
            continue;
        }
        const MapLayer *ml = &field_map.layers[layer];
        for (unsigned r = 0; r < ml->rows && r < MAP_SIDE; r++) {
            for (unsigned c = 0; c < ml->columns && c < MAP_SIDE; c++) {
                u16 tid = field_map.tiles[layer][r][c];
                if (tid == 0) {
                    continue;
                }
                for (int ri = 0; ri < S->tile_rule_count; ri++) {
                    const TileLightRule *tr = &S->tile_rules[ri];
                    if (tr->layer != layer || tr->tile_id != tid || r < tr->min_row) {
                        continue;
                    }
                    if (ls_eval_only_when_weight(S, tr->only_when, smooth_w) <= 0.001f) {
                        continue;
                    }
                    float wx = (float)(c * 16) + tr->offset_x;
                    float wy = (float)(r * 16) + tr->offset_y;

                    int slot = -1;
                    int free_slot = -1;
                    for (int b = 0; b < MAX_TRACKED_BRAZIERS; b++) {
                        if (tracked_braziers[b].active) {
                            if (tracked_braziers[b].layer == (u8)layer &&
                                tracked_braziers[b].col == (u16)c &&
                                tracked_braziers[b].row == (u16)r) {
                                slot = b;
                                break;
                            }
                        } else if (free_slot < 0) {
                            free_slot = b;
                        }
                    }
                    if (slot >= 0) {
                        still_lit[slot] = true;
                        tracked_braziers[slot].wx = wx;
                        tracked_braziers[slot].wy = wy;
                    } else if (free_slot >= 0) {
                        tracked_braziers[free_slot] = (TrackedBrazier){
                            .active = true,
                            .layer = (u8)layer,
                            .col = (u16)c,
                            .row = (u16)r,
                            .wx = wx,
                            .wy = wy,
                            .idle_timer = rand_range(12.0f, 32.0f)
                        };
                        still_lit[free_slot] = true;
                        if (allow_pop && braziers_primed) {
                            spawn_brazier_ignition_pop(em_idx, em, wx, wy, fade);
                        }
                    }
                    break;
                }
            }
        }
    }

    int global_cap = (int)roundf(em->rate);
    if (global_cap < 1) global_cap = 1;
    if (global_cap > 12) global_cap = 12;

    float pic_w = (float)(SCREEN_WIDTH + view.margin * 2);
    float pic_h = (float)(SCREEN_LINES + picture_rows_above() * 2);
    int global_active = count_brazier_idle(em_idx, -1);

    for (int b = 0; b < MAX_TRACKED_BRAZIERS; b++) {
        if (!tracked_braziers[b].active) {
            continue;
        }
        if (!still_lit[b]) {
            tracked_braziers[b].active = false;
            continue;
        }
        float lx = ls_layer_world_to_pic_x(tracked_braziers[b].layer, tracked_braziers[b].wx);
        float ly = ls_layer_world_to_pic_y(tracked_braziers[b].layer, tracked_braziers[b].wy);
        if (lx < -4.0f || lx > pic_w + 4.0f || ly < -4.0f || ly > pic_h + 4.0f) {
            continue;
        }
        tracked_braziers[b].idle_timer -= dt_frames;
        if (tracked_braziers[b].idle_timer <= 0.0f) {
            if (global_active < global_cap && count_brazier_idle(em_idx, b) < 2) {
                spawn_brazier_idle_ember(em_idx, b, em, tracked_braziers[b].wx, tracked_braziers[b].wy, fade);
                global_active++;
            }
            tracked_braziers[b].idle_timer = rand_range(18.0f, 36.0f);
        }
    }
    braziers_primed = true;
}

static int count_time_gate_motes(int gate_slot)
{
    int n = 0;
    for (int i = 0; i < SIM_PARTICLES_MAX; i++) {
        const SimParticle *pt = &pool[i];
        if (pt->active && pt->kind == PARTICLE_TIME_GATE && pt->emitter_idx == -2) {
            if (gate_slot < 0 || (int)pt->variant == gate_slot) {
                n++;
            }
        }
    }
    return n;
}

static void spawn_time_gate_mote(int gate_slot, TrackedTimeGate *g)
{
    /* Spawn 1x1 cyan/white pixel in a loose ring just outside the Gate's live rim,
       using a golden-angle progression with jitter so 6-8 motes stay evenly distributed. */
    SimParticle *pt = alloc_slot();
    memset(pt, 0, sizeof *pt);
    g->angle_cursor += 2.3999632f; /* golden angle (~137.5 deg) */
    if (g->angle_cursor > 6.2831853f) {
        g->angle_cursor -= 6.2831853f;
    }
    float ang = g->angle_cursor + rand_range(-0.42f, 0.42f);
    float ring_lo = g->expanded ? 9.0f : 7.0f;
    float ring_hi = g->expanded ? 19.0f : 15.0f;
    float r_start = g->rim_r + rand_range(ring_lo, ring_hi);

    pt->active = true;
    pt->screen_space = false;
    pt->emitter_idx = -2; /* auto-tracked Time Gate particle */
    pt->kind = PARTICLE_TIME_GATE;
    pt->shape = NSHVC_PARTICLE_PIXEL;
    /* Exclude BG3 (vortex interior) and SPRITES (gate orb & party) so pixels vanish cleanly at the rim. */
    pt->layer_mask = (uint8_t)(NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP);
    pt->variant = (uint8_t)gate_slot;
    pt->excl_x = g->cx;
    pt->excl_y = g->cy;
    pt->excl_r = g->rim_r;
    pt->spawn_x = r_start;
    pt->phase = ang;
    pt->swirl_omega = g->expanded ? rand_range(0.55f, 0.90f) : rand_range(0.60f, 0.95f);
    pt->x = g->cx + cosf(ang) * r_start;
    pt->y = g->cy + sinf(ang) * r_start;
    pt->age = 0.0f;
    pt->life = (g->expanded ? rand_range(40.0f, 58.0f) : rand_range(40.0f, 58.0f)) / 60.0f;
    pt->size = 1.0f;
    pt->alpha = 1.0f;
    pt->cool_color = g->expanded && (rand01() < 0.30f); /* subtle violet outer accent when expanded */
}

/* Automatically drives crisp 1x1 cyan/white spiral-inward motes (plus 2x1 rim-shear ticks
   when expanded) around every live Time Gate detected by ls_collect_time_gates(). */
static void step_auto_time_gates(float dt_frames)
{
    enum { ORB_CAP = 7, OPEN_CAP = 10, GLOBAL_CAP = 20 };
    bool seen[MAX_TRACKED_GATES];
    memset(seen, 0, sizeof seen);

    LiveTimeGate gates[LS_TIME_GATES_MAX];
    int gate_count = ls_collect_time_gates(gates);

    for (int gi = 0; gi < gate_count; gi++) {
        const LiveTimeGate *lg = &gates[gi];
        int slot = -1;
        int free_slot = -1;
        for (int g = 0; g < MAX_TRACKED_GATES; g++) {
            if (tracked_gates[g].active) {
                float dx = tracked_gates[g].cx - lg->wx;
                float dy = tracked_gates[g].cy - lg->wy;
                if (dx * dx + dy * dy <= 24.0f * 24.0f) {
                    slot = g;
                    break;
                }
            } else if (free_slot < 0) {
                free_slot = g;
            }
        }
        if (slot >= 0) {
            seen[slot] = true;
            tracked_gates[slot].expanded = lg->expanded;
            tracked_gates[slot].cx = lg->wx;
            tracked_gates[slot].cy = lg->wy;
            tracked_gates[slot].rim_r = lg->rim_r;
        } else if (free_slot >= 0) {
            tracked_gates[free_slot] = (TrackedTimeGate){
                .active = true,
                .expanded = lg->expanded,
                .cx = lg->wx,
                .cy = lg->wy,
                .rim_r = lg->rim_r,
                .spawn_timer = rand_range(2.0f, 7.0f),
                .angle_cursor = rand_range(0.0f, 6.2831853f)
            };
            seen[free_slot] = true;
        }
    }

    int global_active = count_time_gate_motes(-1);
    for (int g = 0; g < MAX_TRACKED_GATES; g++) {
        if (!tracked_gates[g].active) {
            continue;
        }
        if (!seen[g]) {
            tracked_gates[g].active = false;
            continue;
        }
        if (tracked_gates[g].rim_r < 5.0f) {
            continue;
        }
        int cap = tracked_gates[g].expanded ? OPEN_CAP : ORB_CAP;
        tracked_gates[g].spawn_timer -= dt_frames;
        if (tracked_gates[g].spawn_timer <= 0.0f) {
            if (global_active < GLOBAL_CAP && count_time_gate_motes(g) < cap) {
                spawn_time_gate_mote(g, &tracked_gates[g]);
                global_active++;
            }
            tracked_gates[g].spawn_timer = tracked_gates[g].expanded
                                         ? rand_range(4.0f, 8.0f)
                                         : rand_range(5.0f, 10.0f);
        }
    }
}

/* Evaluates whether Magus's Inner Sanctum (0x0AC) black wind howl, cape-billow animation,
   or "The black wind begins to blow..." dialogue box is currently active. */
static bool sanctum_black_wind_cue(float dt, bool allow_pop, bool *out_dlg_open)
{
    enum {
        SONG_BATTLE_WITH_MAGUS = 0x28,
        MAGUS_DIALOGUE_LIST    = 10,
        MAGUS_BLACK_WIND_TEXT  = 0x5B,
        MAGUS_CAPE_WIND_ANIM   = 0x22
    };

    if (!allow_pop) {
        *out_dlg_open = false;
        return false;
    }

    if (game.song == SONG_BATTLE_WITH_MAGUS) {
        if (!song28_was_playing) {
            song28_was_playing = true;
            song28_elapsed = 0.0f;
        } else {
            song28_elapsed += dt;
        }
    } else {
        song28_was_playing = false;
        song28_elapsed = 0.0f;
    }

    /* Song 0x28 Tracks 4 & 5 play the PMOD howling wind intro from ~8.0s to ~21.5s. */
    bool howl_audio = (game.song == SONG_BATTLE_WITH_MAGUS &&
                       song28_elapsed >= 7.8f && song28_elapsed <= 21.5f);

    /* Magus's billowing cape animation (AA 22) plays during the wind buildup & dialogue. */
    bool magus_cape_wind = false;
    for (unsigned oi = 0; oi < object_count && oi < FIELD_OBJECTS; oi++) {
        const FieldObject *o = &field_objects[oi];
        if (o->type == 3 && o->kind == 0x06 && o->drawing_state > 0 && o->in_picture != 0) {
            if (o->animation_kind == ANIMATE_LOOP && o->animation == MAGUS_CAPE_WIND_ANIM) {
                magus_cape_wind = true;
            }
            break;
        }
    }

    /* "Magus: The black wind begins to blow... / Okay...give me your best shot..." */
    bool wind_dlg = (dialogue_is_open() && !dialogue.own_text &&
                     dialogue.list == MAGUS_DIALOGUE_LIST &&
                     dialogue.text == MAGUS_BLACK_WIND_TEXT);
    *out_dlg_open = wind_dlg;

    return howl_audio || magus_cape_wind || wind_dlg;
}

static void step_pool(const LightingScene *S, const float smooth_w[LIGHT_STATES_MAX],
                      float dt, bool world, bool battle, bool allow_pop)
{
    float dt_frames = dt * 60.0f;

    /* Spawn from scene TOML emitters with strict active caps and jittered timing. */
    if (!battle && S != NULL && S->emitter_count > 0) {
        for (int i = 0; i < S->emitter_count && i < LIGHT_EMITTERS_MAX; i++) {
            const ParticleEmitter *em = &S->emitters[i];
            float fade = ls_eval_only_when_weight(S, em->only_when, smooth_w);
            if (!world && em->fade_scroll_y0 > em->fade_scroll_y1) {
                float sf = (em->fade_scroll_y0 - (float)MapLayerY(&field_map.layers[LAYER_1]))
                         / (em->fade_scroll_y0 - em->fade_scroll_y1);
                fade *= ls_clampf(sf, 0.0f, 1.0f);
            }
            if (fade <= 0.01f) {
                emit_timer[i] = 0.0f;
                continue;
            }

            if (em->kind == PARTICLE_EMBERS) {
                int cap = (int)roundf(em->rate);
                if (cap < 1) cap = 1;
                if (cap > 12) cap = 12;
                emit_timer[i] -= dt_frames;
                if (emit_timer[i] <= 0.0f) {
                    if (count_emitter_active(i) < cap) {
                        spawn_from_emitter(S, i, em, fade);
                    }
                    /* Jittered 18..40 frame spawn interval so embers never form a mechanical line. */
                    emit_timer[i] = rand_range(18.0f, 40.0f);
                }
            } else if (em->kind == PARTICLE_FIREFLIES || em->kind == PARTICLE_CANOPY) {
                int cap = (int)roundf(em->rate);
                if (cap < 1) cap = 1;
                if (cap > 8) cap = 8;
                emit_timer[i] -= dt_frames;
                if (emit_timer[i] <= 0.0f && count_emitter_active(i) < cap) {
                    spawn_from_emitter(S, i, em, fade);
                    emit_timer[i] = rand_range(24.0f, 60.0f);
                }
            } else if (em->kind == PARTICLE_BRAZIER) {
                if (!world) {
                    step_brazier_emitter(S, smooth_w, i, em, fade, dt_frames, allow_pop);
                }
            } else if (em->kind == PARTICLE_BLACK_WIND) {
                int cap = (int)roundf(em->rate);
                if (cap < 4) cap = 4;
                if (cap > 6) cap = 6;
                if (!world && S->place == 0x0AC) {
                    /* In Magus's Inner Sanctum, stay completely still until the black wind
                       howl (Song 0x28 intro), Magus's cape billow (anim 0x22), or the
                       "The black wind begins to blow..." dialogue box is active. */
                    bool wind_dlg = false;
                    bool cue = sanctum_black_wind_cue(dt, allow_pop, &wind_dlg);
                    bool edge = (cue && !black_wind_cue_prev) || (wind_dlg && !black_wind_dlg_prev);
                    black_wind_cue_prev = cue;
                    black_wind_dlg_prev = wind_dlg;

                    if (!cue) {
                        wind_gust_active[i] = false;
                        wind_gust_timer[i] = 0.0f;
                    } else {
                        if (edge) {
                            /* Immediate gust wave the exact frame the howl or dialogue begins. */
                            wind_gust_active[i] = true;
                            wind_gust_timer[i] = 38.0f;
                            emit_timer[i] = 0.0f;
                        } else {
                            wind_gust_timer[i] -= dt_frames;
                            if (wind_gust_timer[i] <= 0.0f) {
                                wind_gust_active[i] = !wind_gust_active[i];
                                if (wind_gust_active[i]) {
                                    wind_gust_timer[i] = rand_range(32.0f, 42.0f);
                                    emit_timer[i] = 0.0f;
                                } else {
                                    wind_gust_timer[i] = rand_range(18.0f, 30.0f);
                                }
                            }
                        }
                        if (wind_gust_active[i]) {
                            emit_timer[i] -= dt_frames;
                            if (emit_timer[i] <= 0.0f && count_emitter_active(i) < cap) {
                                spawn_from_emitter(S, i, em, fade);
                                emit_timer[i] = rand_range(4.0f, 7.0f);
                            }
                        }
                    }
                } else {
                    /* Fallback for other maps: quiet 120..180f, then 30f gust of 4..6 streaks. */
                    wind_gust_timer[i] -= dt_frames;
                    if (wind_gust_timer[i] <= 0.0f) {
                        wind_gust_active[i] = !wind_gust_active[i];
                        if (wind_gust_active[i]) {
                            wind_gust_timer[i] = 30.0f;
                            emit_timer[i] = 0.0f;
                        } else {
                            wind_gust_timer[i] = rand_range(120.0f, 180.0f);
                        }
                    }
                    if (wind_gust_active[i]) {
                        emit_timer[i] -= dt_frames;
                        if (emit_timer[i] <= 0.0f && count_emitter_active(i) < cap) {
                            spawn_from_emitter(S, i, em, fade);
                            emit_timer[i] = rand_range(4.0f, 7.0f);
                        }
                    }
                }
            } else if (em->kind == PARTICLE_MANA_SIPHON) {
                int cap = (int)roundf(em->rate);
                if (cap < 1) cap = 1;
                if (cap > 8) cap = 8;
                emit_timer[i] -= dt_frames;
                if (emit_timer[i] <= 0.0f && count_emitter_active(i) < cap) {
                    spawn_from_emitter(S, i, em, fade);
                    emit_timer[i] = rand_range(6.0f, 14.0f);
                }
            } else if (em->kind == PARTICLE_ALTAR_STATIC) {
                int cap = (int)roundf(em->rate);
                if (cap < 1) cap = 1;
                if (cap > 3) cap = 3;
                emit_timer[i] -= dt_frames;
                if (emit_timer[i] <= 0.0f && count_emitter_active(i) < cap) {
                    spawn_from_emitter(S, i, em, fade);
                    emit_timer[i] = rand_range(22.0f, 52.0f);
                }
            } else if (em->kind == PARTICLE_TIME_GATE) {
                int cap = (int)roundf(em->rate);
                if (cap < 6) cap = 6;
                if (cap > 8) cap = 8;
                emit_timer[i] -= dt_frames;
                if (emit_timer[i] <= 0.0f && count_emitter_active(i) < cap) {
                    spawn_from_emitter(S, i, em, fade);
                    emit_timer[i] = rand_range(6.0f, 11.0f);
                }
            } else {
                emit_timer[i] += em->rate * fade * dt;
                int spawns = 0;
                while (emit_timer[i] >= 1.0f && spawns < 8) {
                    emit_timer[i] -= 1.0f;
                    spawn_from_emitter(S, i, em, fade);
                    spawns++;
                }
                if (emit_timer[i] > 4.0f) {
                    emit_timer[i] = 0.0f;
                }
            }
        }
    }

    /* Automatically pull 6-8 crisp 1x1 cyan/white motes into any live, visible Time Gate. */
    if (!battle && !world) {
        step_auto_time_gates(dt_frames);
    }

    /* Integrate active particles. */
    for (int i = 0; i < SIM_PARTICLES_MAX; i++) {
        SimParticle *pt = &pool[i];
        if (!pt->active) {
            continue;
        }
        pt->age += dt;
        if (pt->age >= pt->life) {
            pt->active = false;
            continue;
        }

        if (pt->kind == PARTICLE_EMBERS) {
            float frac = ls_clampf(pt->age / pt->life, 0.0f, 1.0f);
            float cur_vy = pt->vy + (pt->vy_end - pt->vy) * frac;
            pt->y += cur_vy * dt;
            /* Hard vertical ceiling (20..28 px above flame) so embers never reach upper canopy/UI. */
            if (pt->spawn_y - pt->y >= pt->max_rise) {
                pt->active = false;
                continue;
            }
        } else if (pt->kind == PARTICLE_FIREFLIES) {
            pt->x += pt->vx * dt;
            pt->y += pt->vy * dt;

            /* Gentle aimless direction update every ~60 frames. */
            pt->ff_dir_timer -= dt_frames;
            if (pt->ff_dir_timer <= 0.0f) {
                float cur_ang = atan2f(pt->vy, pt->vx);
                float next_ang = cur_ang + rand_range(-1.05f, 1.05f);
                float spd = rand_range(0.08f, 0.15f) * 60.0f;
                pt->vx = cosf(next_ang) * spd;
                pt->vy = sinf(next_ang) * spd;
                pt->ff_dir_timer = rand_range(50.0f, 70.0f);
            }

            /* Enforce hard circular exclusion zone around the campfire (68 px). */
            float dx = pt->x - pt->excl_x;
            float dy = pt->y - pt->excl_y;
            if (!pt->ff_dying && (dx * dx + dy * dy < pt->excl_r * pt->excl_r)) {
                pt->ff_dying = true;
                if (pt->ff_state == FF_OFF) {
                    pt->active = false;
                    continue;
                }
                pt->ff_state = FF_FALL_DIM;
                pt->ff_timer = 4.0f;
            }

            /* Blink state machine: Off (150-300f) -> Dim (4f) -> Peak (16-24f) -> Dim (4f) -> Off. */
            pt->ff_timer -= dt_frames;
            if (pt->ff_timer <= 0.0f) {
                if (pt->ff_state == FF_OFF) {
                    if (count_lit_fireflies() < 2) {
                        pt->ff_state = FF_RISE_DIM;
                        pt->ff_timer = 4.0f;
                    } else {
                        pt->ff_timer = rand_range(24.0f, 60.0f);
                    }
                } else if (pt->ff_state == FF_RISE_DIM) {
                    pt->ff_state = FF_PEAK;
                    pt->ff_timer = pt->ff_peak_len;
                } else if (pt->ff_state == FF_PEAK) {
                    pt->ff_state = FF_FALL_DIM;
                    pt->ff_timer = 4.0f;
                } else {
                    if (pt->ff_dying) {
                        pt->active = false;
                        continue;
                    }
                    pt->ff_state = FF_OFF;
                    pt->ff_timer = rand_range(150.0f, 300.0f);
                    pt->ff_peak_len = rand_range(16.0f, 24.0f);
                }
            }
        } else if (pt->kind == PARTICLE_CANOPY) {
            pt->x += pt->vx * dt;
            pt->y += pt->vy * dt;
            pt->jitter_timer -= dt_frames;
            if (pt->jitter_timer <= 0.0f) {
                pt->x += (rand01() < 0.5f) ? -1.0f : 1.0f;
                pt->jitter_timer = 45.0f;
            }
            /* Despawn early if a settling canopy mote ever drifts into the campfire exclusion zone. */
            float dx = pt->x - pt->excl_x;
            float dy = pt->y - pt->excl_y;
            if (dx * dx + dy * dy < pt->excl_r * pt->excl_r) {
                pt->active = false;
                continue;
            }
        } else if (pt->kind == PARTICLE_BRAZIER) {
            if (pt->variant == 1) {
                /* Ignition pop: fast upward pop with slight outward spread. */
                pt->x += pt->vx * dt;
                pt->y += pt->vy * dt;
                pt->vy *= expf(-2.6f * dt);
            } else {
                /* Idle cold ember: straighter rise, hard rise ceiling. */
                pt->y += pt->vy * dt;
                if (pt->spawn_y - pt->y >= pt->max_rise) {
                    pt->active = false;
                    continue;
                }
            }
        } else if (pt->kind == PARTICLE_BLACK_WIND) {
            /* Fast horizontal sweep across the stone corridor floor. */
            pt->x += pt->vx * dt;
        } else if (pt->kind == PARTICLE_MANA_SIPHON) {
            /* Accelerating inward pull (0.4 -> 1.8 px/f) along a tightening horizontal curve. */
            float dx = pt->excl_x - pt->x;
            float dy = pt->excl_y - pt->y;
            float dist = sqrtf(dx * dx + dy * dy);
            if (dist < 7.0f) {
                pt->active = false;
                continue;
            }
            float frac = ls_clampf(pt->age / pt->life, 0.0f, 1.0f);
            float spd = (0.40f + 1.40f * frac * frac) * 60.0f;
            float nx = dx / dist;
            float ny = dy / dist;
            float hand = pt->variant ? 1.0f : -1.0f;
            float swirl = 0.42f * (1.0f - frac);
            float dir_x = nx * 1.15f - ny * swirl * hand;
            float dir_y = ny * 0.85f + nx * swirl * hand;
            float dl = sqrtf(dir_x * dir_x + dir_y * dir_y);
            if (dl > 0.001f) {
                dir_x /= dl;
                dir_y /= dl;
            }
            pt->x += dir_x * spd * dt;
            pt->y += dir_y * spd * dt;
        } else if (pt->kind == PARTICLE_ALTAR_STATIC) {
            /* Stationary 4-frame stone floor snap. */
        } else if (pt->kind == PARTICLE_TIME_GATE) {
            /* Track live gate center & rim radius while it opens/stays open; vanish at rim. */
            if (pt->emitter_idx == -2 && pt->variant < MAX_TRACKED_GATES) {
                const TrackedTimeGate *g = &tracked_gates[pt->variant];
                if (!g->active) {
                    pt->active = false;
                    continue;
                }
                pt->excl_x = g->cx;
                pt->excl_y = g->cy;
                pt->excl_r = g->rim_r;
                if (pt->spawn_x < g->rim_r + 6.0f) {
                    pt->spawn_x = g->rim_r + 12.0f;
                }
            }
            /* Quantized 15 FPS inward spiral pull toward the Gate's circular rim. */
            int tick = (int)floorf(pt->age * 15.0f);
            float u = ls_clampf(((float)tick / 15.0f) / pt->life, 0.0f, 1.0f);
            float pull = 0.35f * u + 0.65f * u * u;
            float cur_r = pt->spawn_x - (pt->spawn_x - (pt->excl_r - 0.5f)) * pull;
            if (cur_r <= pt->excl_r + 0.5f) {
                pt->active = false;
                continue;
            }
            float cur_ang = pt->phase + pt->swirl_omega * pull;
            pt->x = pt->excl_x + cosf(cur_ang) * cur_r;
            pt->y = pt->excl_y + sinf(cur_ang) * cur_r;
        } else {
            float damp = expf(-pt->drag * dt);
            pt->vx = pt->vx * damp + pt->ax * dt;
            pt->vy = pt->vy * damp + pt->ay * dt;
            float swirl_vx = pt->swirl_amp * sinf(pt->age * pt->swirl_omega + pt->phase);
            pt->x += (pt->vx + swirl_vx) * dt;
            pt->y += pt->vy * dt;
        }
    }
}

void lighting_particles_update_and_submit(const LightingScene *S,
                                          const float smooth_w[LIGHT_STATES_MAX],
                                          const nshvc_rect *clip_rects,
                                          uint32_t clip_rect_count,
                                          uint8_t style,
                                          double t,
                                          bool world,
                                          bool battle)
{
    u16 cur_place = S != NULL ? S->place : 0xFFFF;
    bool mode_changed = (cur_place != last_place || world != last_world || battle != last_battle);
    float dt = (last_t >= 0.0 && t >= last_t) ? (float)(t - last_t) : (1.0f / 60.0f);
    if (dt > 0.10f) dt = 0.10f;
    last_t = t;

    if (mode_changed) {
        memset(pool, 0, sizeof pool);
        memset(emit_timer, 0, sizeof emit_timer);
        memset(wind_gust_active, 0, sizeof wind_gust_active);
        memset(wind_gust_timer, 0, sizeof wind_gust_timer);
        song28_elapsed = 0.0f;
        song28_was_playing = false;
        black_wind_cue_prev = false;
        black_wind_dlg_prev = false;
        memset(tracked_braziers, 0, sizeof tracked_braziers);
        memset(tracked_gates, 0, sizeof tracked_gates);
        braziers_primed = false;
        last_place = cur_place;
        last_world = world;
        last_battle = battle;
        rng_state = 0x9E3779B9u ^ ((u32)cur_place * 2654435761u) ^ (battle ? 0x517CC1B7u : 0u);
        if (rng_state == 0) rng_state = 0x12345678u;
        for (int i = 0; i < LIGHT_EMITTERS_MAX; i++) {
            wind_gust_timer[i] = rand_range(40.0f, 110.0f);
        }

        /* Pre-warm atmospheric emitters and any already-open Time Gates on scene entry. */
        if (!battle && S != NULL) {
            for (int w = 0; w < 300; w++) {
                step_pool(S, smooth_w, 1.0f / 60.0f, world, false, false);
            }
        }
    } else if (dt > 0.0001f) {
        step_pool(S, smooth_w, dt, world, battle, true);
    }

    float pic_w = (float)(SCREEN_WIDTH + view.margin * 2);
    float pic_h = (float)(SCREEN_LINES + picture_rows_above() * 2);

    nshvc_particle out[NSHVC_PARTICLES_MAX];
    uint32_t out_count = 0;

    for (int i = 0; i < SIM_PARTICLES_MAX && out_count < NSHVC_PARTICLES_MAX; i++) {
        const SimParticle *pt = &pool[i];
        if (!pt->active) {
            continue;
        }

        float wx = pt->x;
        float wy = pt->y;
        if (pt->kind == PARTICLE_EMBERS || (pt->kind == PARTICLE_BRAZIER && pt->variant == 0)) {
            /* Integer-snapped sine sway around base_x (campfire 1..2 px; brazier minimal 1 px). */
            wx = pt->spawn_x + roundf(sinf(pt->age * pt->swirl_omega + pt->phase) * pt->swirl_amp);
        }

        float px = pt->screen_space ? wx : ls_scene_world_to_pic_x(world, wx);
        float py = pt->screen_space ? wy : ls_scene_world_to_pic_y(world, wy);
        float pad = pt->size * 4.0f + 8.0f;
        if (px < -pad || px > pic_w + pad || py < -pad || py > pic_h + pad) {
            continue;
        }

        if (pt->kind == PARTICLE_EMBERS) {
            /* Strict 12-15 FPS stepped 4-stage color & size ramp (4-frame ticks). */
            int tick = (int)floorf(pt->age * 15.0f);
            float step_frac = ls_clampf(((float)tick / 15.0f) / pt->life, 0.0f, 1.0f);
            float pw = 1.0f, ph = 1.0f;
            float r, g, b;
            if (step_frac < 0.15f) {
                /* Stage 1: Ignition (#FFE699, 2x2 or 1x2) */
                pw = pt->variant ? 1.0f : 2.0f;
                ph = 2.0f;
                r = 255.0f / 255.0f; g = 230.0f / 255.0f; b = 153.0f / 255.0f;
            } else if (step_frac < 0.50f) {
                /* Stage 2: Drift (#FFA541, 1x1) */
                r = 255.0f / 255.0f; g = 165.0f / 255.0f; b = 65.0f / 255.0f;
            } else if (step_frac < 0.80f) {
                /* Stage 3: Cooling (#FF5514, 1x1) */
                r = 255.0f / 255.0f; g = 85.0f / 255.0f; b = 20.0f / 255.0f;
            } else {
                /* Stage 4: Burnout (#8A2410, 1x1 blinking every other 4-frame tick) */
                if ((tick & 1) != 0) {
                    continue;
                }
                r = 138.0f / 255.0f; g = 36.0f / 255.0f; b = 16.0f / 255.0f;
            }
            out[out_count++] = (nshvc_particle){
                .x = floorf(px),
                .y = floorf(py),
                .size = 1.0f,
                .r = r, .g = g, .b = b,
                .alpha = pt->alpha,
                .additivity = 0.0f,
                .vx = pw,
                .vy = ph,
                .shape = NSHVC_PARTICLE_PIXEL,
                .layer_mask = pt->layer_mask,
                .softness = 0.0f
            };
        } else if (pt->kind == PARTICLE_FIREFLIES) {
            if (pt->ff_state == FF_OFF) {
                continue;
            }
            float r, g, b;
            if (pt->ff_state == FF_PEAK) {
                /* Peak muted chartreuse: #9EC46B */
                r = 158.0f / 255.0f; g = 196.0f / 255.0f; b = 107.0f / 255.0f;
            } else {
                /* Dim step-on / step-off: #3B5238 */
                r = 59.0f / 255.0f; g = 82.0f / 255.0f; b = 56.0f / 255.0f;
            }
            out[out_count++] = (nshvc_particle){
                .x = floorf(px),
                .y = floorf(py),
                .size = 1.0f,
                .r = r, .g = g, .b = b,
                .alpha = pt->alpha,
                .additivity = 0.0f,
                .vx = 1.0f,
                .vy = 1.0f,
                .shape = NSHVC_PARTICLE_PIXEL,
                .layer_mask = pt->layer_mask,
                .softness = 0.0f
            };
        } else if (pt->kind == PARTICLE_CANOPY) {
            float frac = pt->life > 0.001f ? ls_clampf(pt->age / pt->life, 0.0f, 1.0f) : 1.0f;
            bool glint = (frac >= pt->glint_start && frac <= pt->glint_start + 0.10f);
            /* Low-contrast slate (#2B3B5C) with optional 10% glint (#4A628A). */
            float r = glint ? (74.0f / 255.0f) : (43.0f / 255.0f);
            float g = glint ? (98.0f / 255.0f) : (59.0f / 255.0f);
            float b = glint ? (138.0f / 255.0f) : (92.0f / 255.0f);
            out[out_count++] = (nshvc_particle){
                .x = floorf(px),
                .y = floorf(py),
                .size = 1.0f,
                .r = r, .g = g, .b = b,
                .alpha = pt->alpha,
                .additivity = 0.0f,
                .vx = 1.0f,
                .vy = 1.0f,
                .shape = NSHVC_PARTICLE_PIXEL,
                .layer_mask = pt->layer_mask,
                .softness = 0.0f
            };
        } else if (pt->kind == PARTICLE_BRAZIER) {
            /* 4-Step Cold Flame Ramp at 15 FPS: #FFFFFF -> #8CE8FF -> #3068D8 -> #1C1854 (blinking). */
            float r, g, b;
            float pw = 1.0f, ph = 1.0f;
            if (pt->variant == 1) {
                /* One-shot 14f ignition pop: 2x2 #FFFFFF (0..20%) -> 1x1 #8CE8FF -> #3068D8 -> #1C1854 */
                float frac = pt->life > 0.001f ? ls_clampf(pt->age / pt->life, 0.0f, 1.0f) : 1.0f;
                int fnum = (int)floorf(pt->age * 60.0f);
                if (frac < 0.20f) {
                    pw = 2.0f; ph = 2.0f;
                    r = 1.0f; g = 1.0f; b = 1.0f;
                } else if (frac < 0.55f) {
                    r = 140.0f / 255.0f; g = 232.0f / 255.0f; b = 255.0f / 255.0f;
                } else if (frac < 0.85f) {
                    r = 48.0f / 255.0f; g = 104.0f / 255.0f; b = 216.0f / 255.0f;
                } else {
                    if ((fnum & 1) != 0) {
                        continue;
                    }
                    r = 28.0f / 255.0f; g = 24.0f / 255.0f; b = 84.0f / 255.0f;
                }
            } else {
                /* Idle cold ember: 1x1 at 15 FPS cadence (#8CE8FF -> #3068D8 -> #1C1854 blinking). */
                int tick = (int)floorf(pt->age * 15.0f);
                float step_frac = ls_clampf(((float)tick / 15.0f) / pt->life, 0.0f, 1.0f);
                if (step_frac < 0.45f) {
                    r = 140.0f / 255.0f; g = 232.0f / 255.0f; b = 255.0f / 255.0f;
                } else if (step_frac < 0.80f) {
                    r = 48.0f / 255.0f; g = 104.0f / 255.0f; b = 216.0f / 255.0f;
                } else {
                    if ((tick & 1) != 0) {
                        continue;
                    }
                    r = 28.0f / 255.0f; g = 24.0f / 255.0f; b = 84.0f / 255.0f;
                }
            }
            out[out_count++] = (nshvc_particle){
                .x = floorf(px),
                .y = floorf(py),
                .size = 1.0f,
                .r = r, .g = g, .b = b,
                .alpha = pt->alpha,
                .additivity = 0.0f,
                .vx = pw,
                .vy = ph,
                .shape = NSHVC_PARTICLE_PIXEL,
                .layer_mask = pt->layer_mask,
                .softness = 0.0f
            };
        } else if (pt->kind == PARTICLE_BLACK_WIND) {
            /* 4x1 or 6x1 low-contrast horizontal floor wind streak: #4A3E6E -> #2E264A -> gone. */
            int tick = (int)floorf(pt->age * 15.0f);
            float step_frac = ls_clampf(((float)tick / 15.0f) / pt->life, 0.0f, 1.0f);
            float r, g, b;
            if (step_frac < 0.55f) {
                r = 74.0f / 255.0f; g = 62.0f / 255.0f; b = 110.0f / 255.0f;
            } else {
                r = 46.0f / 255.0f; g = 38.0f / 255.0f; b = 74.0f / 255.0f;
            }
            out[out_count++] = (nshvc_particle){
                .x = floorf(px),
                .y = floorf(py),
                .size = 1.0f,
                .r = r, .g = g, .b = b,
                .alpha = pt->alpha,
                .additivity = 0.0f,
                .vx = (float)(pt->variant ? pt->variant : 4),
                .vy = 1.0f,
                .shape = NSHVC_PARTICLE_PIXEL,
                .layer_mask = pt->layer_mask,
                .softness = 0.0f
            };
        } else if (pt->kind == PARTICLE_MANA_SIPHON) {
            /* #382068 (outer) -> #8E54E8 (mid) -> #E4C8FF (final 3 frames before vanishing). */
            float dx = pt->excl_x - pt->x;
            float dy = pt->excl_y - pt->y;
            float dist = sqrtf(dx * dx + dy * dy);
            float rem_frames = (pt->life - pt->age) * 60.0f;
            int tick = (int)floorf(pt->age * 15.0f);
            float step_frac = ls_clampf(((float)tick / 15.0f) / pt->life, 0.0f, 1.0f);
            float r, g, b;
            if (rem_frames <= 3.5f || dist < 13.0f) {
                r = 228.0f / 255.0f; g = 200.0f / 255.0f; b = 255.0f / 255.0f;
            } else if (step_frac >= 0.45f) {
                r = 142.0f / 255.0f; g = 84.0f / 255.0f; b = 232.0f / 255.0f;
            } else {
                r = 56.0f / 255.0f; g = 32.0f / 255.0f; b = 104.0f / 255.0f;
            }
            out[out_count++] = (nshvc_particle){
                .x = floorf(px),
                .y = floorf(py),
                .size = 1.0f,
                .r = r, .g = g, .b = b,
                .alpha = pt->alpha,
                .additivity = 0.0f,
                .vx = 1.0f,
                .vy = 1.0f,
                .shape = NSHVC_PARTICLE_PIXEL,
                .layer_mask = pt->layer_mask,
                .softness = 0.0f
            };
        } else if (pt->kind == PARTICLE_ALTAR_STATIC) {
            /* 2x2 dark-magenta (#D860FF) / white (#FFFFFF) 4-frame floor snap. */
            int fnum = (int)floorf(pt->age * 60.0f);
            bool flash = (fnum == 2);
            float r = flash ? 1.0f : (216.0f / 255.0f);
            float g = flash ? 1.0f : (96.0f / 255.0f);
            float b = 1.0f;
            out[out_count++] = (nshvc_particle){
                .x = floorf(px),
                .y = floorf(py),
                .size = 2.0f,
                .r = r, .g = g, .b = b,
                .alpha = pt->alpha,
                .additivity = 0.0f,
                .vx = 2.0f,
                .vy = 2.0f,
                .shape = NSHVC_PARTICLE_PIXEL,
                .layer_mask = pt->layer_mask,
                .softness = 0.0f
            };
        } else if (pt->kind == PARTICLE_TIME_GATE) {
            /* Exact SNES Time Gate palette ramp at 15 FPS:
               #218CFF (or #7858F0 outer shear accent on expanded portals) -> #4ACEFF -> #73FFFF -> #CEFFFF. */
            int tick = (int)floorf(pt->age * 15.0f);
            float step_frac = ls_clampf(((float)tick / 15.0f) / pt->life, 0.0f, 1.0f);
            float r, g, b;
            if (step_frac < 0.22f) {
                if (pt->cool_color) {
                    r = 120.0f / 255.0f; g = 88.0f / 255.0f; b = 240.0f / 255.0f;
                } else {
                    r = 33.0f / 255.0f; g = 140.0f / 255.0f; b = 1.0f;
                }
            } else if (step_frac < 0.62f) {
                r = 74.0f / 255.0f; g = 206.0f / 255.0f; b = 1.0f;
            } else if (step_frac < 0.84f) {
                r = 115.0f / 255.0f; g = 1.0f; b = 1.0f;
            } else {
                r = 206.0f / 255.0f; g = 1.0f; b = 1.0f;
            }
            float pw = 1.0f, ph = 1.0f;
            if (pt->emitter_idx == -2 && pt->variant < MAX_TRACKED_GATES &&
                tracked_gates[pt->variant].expanded && step_frac >= 0.78f) {
                /* Crisp axis-aligned 2x1 / 1x2 tangential shear tick right before vanishing at the open rim. */
                float adx = fabsf(pt->x - pt->excl_x);
                float ady = fabsf(pt->y - pt->excl_y);
                if (ady > adx) {
                    pw = 2.0f;
                } else {
                    ph = 2.0f;
                }
            }
            out[out_count++] = (nshvc_particle){
                .x = floorf(px),
                .y = floorf(py),
                .size = 1.0f,
                .r = r, .g = g, .b = b,
                .alpha = pt->alpha,
                .additivity = 0.0f,
                .vx = pw,
                .vy = ph,
                .shape = NSHVC_PARTICLE_PIXEL,
                .layer_mask = pt->layer_mask,
                .softness = 0.0f
            };
        } else if (pt->shape == NSHVC_PARTICLE_PIXEL) {
            out[out_count++] = (nshvc_particle){
                .x = floorf(px),
                .y = floorf(py),
                .size = 1.0f,
                .r = pt->r, .g = pt->g, .b = pt->b,
                .alpha = pt->alpha,
                .additivity = 0.0f,
                .vx = 1.0f,
                .vy = 1.0f,
                .shape = NSHVC_PARTICLE_PIXEL,
                .layer_mask = pt->layer_mask,
                .softness = 0.0f
            };
        } else {
            /* Transient battle spell sparks / general soft or streak bursts. */
            float frac = pt->life > 0.001f ? ls_clampf(pt->age / pt->life, 0.0f, 1.0f) : 1.0f;
            float env_in = (pt->kind == 0xFF) ? ls_clampf(frac / 0.06f, 0.0f, 1.0f)
                                              : ls_clampf(frac / 0.16f, 0.0f, 1.0f);
            float env_out = 1.0f - ls_clampf((frac - 0.55f) / 0.45f, 0.0f, 1.0f);
            float env = env_in * env_out * env_out;
            float a = ls_clampf(pt->alpha * env, 0.0f, 1.0f);
            if (a <= 0.005f) {
                continue;
            }
            float r = pt->r, g = pt->g, b = pt->b;
            if (pt->cool_color) {
                float cool = ls_clampf(frac * 1.15f, 0.0f, 1.0f);
                float hot = (1.0f - cool) * (1.0f - cool);
                r = ls_clampf(r + hot * 0.20f, 0.0f, 1.0f);
                g = ls_clampf(g * (1.0f - cool * 0.62f) + hot * 0.28f, 0.0f, 1.0f);
                b = ls_clampf(b * (1.0f - cool * 0.85f) + hot * 0.16f, 0.0f, 1.0f);
            }
            float sz = pt->size * (1.0f - 0.42f * frac);
            float eff_vx = pt->vx + pt->swirl_amp * sinf(pt->age * pt->swirl_omega + pt->phase);
            out[out_count++] = (nshvc_particle){
                .x = px,
                .y = py,
                .size = sz,
                .r = r, .g = g, .b = b,
                .alpha = a,
                .additivity = pt->additivity,
                .vx = eff_vx,
                .vy = pt->vy,
                .shape = pt->shape,
                .layer_mask = pt->layer_mask,
                .softness = pt->softness
            };
        }
    }

    if (out_count == 0) {
        nshvc_particles_set(NULL);
        return;
    }

    nshvc_particles P2 = {
        .items = out,
        .count = out_count,
        .style = style,
        .clip_rects = clip_rects,
        .clip_rect_count = clip_rect_count
    };
    nshvc_particles_set(&P2);
}
