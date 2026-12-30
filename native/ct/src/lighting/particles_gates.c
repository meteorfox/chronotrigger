/*
 * particles_gates.c: automatic Time Gate portal tracking and inward 15 FPS
 * spiral-mote + tangential rim-shear particle effects.
 */
#include <math.h>
#include <string.h>

#include "lighting/particles_internal.h"

enum {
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

static TrackedTimeGate tracked_gates[MAX_TRACKED_GATES];

void lp_gates_reset(void)
{
    memset(tracked_gates, 0, sizeof tracked_gates);
}

static int count_gate_motes(int gate_slot)
{
    int count = 0;
    const SimParticle *pool = lp_pool(&count);
    int n = 0;
    for (int i = 0; i < count; i++) {
        const SimParticle *pt = &pool[i];
        if (pt->kind == PARTICLE_TIME_GATE && pt->emitter_idx == -2) {
            if (gate_slot < 0 || (int)pt->u.gate.slot == gate_slot) {
                n++;
            }
        }
    }
    return n;
}

static void spawn_auto_gate_mote(int gate_slot, TrackedTimeGate *g)
{
    SimParticle *pt = lp_alloc();
    g->angle_cursor += 2.3999632f; /* golden angle (~137.5 deg) */
    if (g->angle_cursor > 6.2831853f) {
        g->angle_cursor -= 6.2831853f;
    }
    float ang = g->angle_cursor + lp_rand_range(-0.42f, 0.42f);
    float ring_lo = g->expanded ? 9.0f : 7.0f;
    float ring_hi = g->expanded ? 19.0f : 15.0f;
    float r_start = g->rim_r + lp_rand_range(ring_lo, ring_hi);

    pt->screen_space = false;
    pt->emitter_idx = -2; /* auto-tracked Time Gate particle */
    pt->kind = PARTICLE_TIME_GATE;
    pt->shape = NSHVC_PARTICLE_PIXEL;
    /* Exclude BG3 (vortex interior) and SPRITES (gate orb & party) so pixels vanish cleanly at the rim. */
    pt->layer_mask = (uint8_t)(NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP);
    pt->phase = ang;
    pt->x = g->cx + cosf(ang) * r_start;
    pt->y = g->cy + sinf(ang) * r_start;
    pt->life = lp_rand_range(40.0f, 58.0f) / 60.0f;
    pt->size = 1.0f;
    pt->alpha = 1.0f;
    pt->u.gate.slot = (uint8_t)gate_slot;
    pt->u.gate.violet = g->expanded && (lp_rand01() < 0.30f);
    pt->u.gate.cx = g->cx;
    pt->u.gate.cy = g->cy;
    pt->u.gate.rim_r = g->rim_r;
    pt->u.gate.start_r = r_start;
    pt->u.gate.omega = g->expanded ? lp_rand_range(0.55f, 0.90f) : lp_rand_range(0.60f, 0.95f);
}

void lp_gates_step_auto(const ParticleStepCtx *ctx)
{
    if (ctx->battle || ctx->world) {
        return;
    }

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
                .spawn_timer = lp_rand_range(2.0f, 7.0f),
                .angle_cursor = lp_rand_range(0.0f, 6.2831853f)
            };
            seen[free_slot] = true;
        }
    }

    int global_active = count_gate_motes(-1);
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
        tracked_gates[g].spawn_timer -= ctx->dt_frames;
        if (tracked_gates[g].spawn_timer <= 0.0f) {
            if (global_active < GLOBAL_CAP && count_gate_motes(g) < cap) {
                spawn_auto_gate_mote(g, &tracked_gates[g]);
                global_active++;
            }
            tracked_gates[g].spawn_timer = tracked_gates[g].expanded
                                         ? lp_rand_range(4.0f, 8.0f)
                                         : lp_rand_range(5.0f, 10.0f);
        }
    }
}

/* ---- Manual TOML / FX-tab stamped PARTICLE_TIME_GATE emitter ---- */

static void gate_step_emitter(const ParticleStepCtx *ctx, int em_idx,
                              const ParticleEmitter *em, float fade)
{
    int cap = (int)roundf(em->rate);
    if (cap < 6) cap = 6;
    if (cap > 8) cap = 8;

    float *timer = lp_emit_timer(em_idx);
    *timer -= ctx->dt_frames;
    if (*timer > 0.0f || lp_count_emitter(em_idx) >= cap) {
        return;
    }

    float rim_r = em->spread_x > 8.0f ? em->spread_x : 22.0f;
    float r_start = rim_r + lp_rand_range(10.0f, 20.0f);
    float ang = lp_rand_range(0.0f, 6.2831853f);

    SimParticle *pt = lp_alloc();
    pt->screen_space = false;
    pt->emitter_idx = (int8_t)em_idx;
    pt->kind = PARTICLE_TIME_GATE;
    pt->shape = NSHVC_PARTICLE_PIXEL;
    pt->layer_mask = lp_emitter_layer_mask(
        em, (uint8_t)(NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP));
    pt->phase = ang;
    pt->x = em->wx + cosf(ang) * r_start;
    pt->y = em->wy + sinf(ang) * r_start;
    pt->life = lp_rand_range(44.0f, 64.0f) / 60.0f;
    pt->size = 1.0f;
    pt->alpha = em->alpha * fade;
    pt->u.gate.slot = 0xFF; /* manual TOML emitter */
    pt->u.gate.violet = false;
    pt->u.gate.cx = em->wx;
    pt->u.gate.cy = em->wy;
    pt->u.gate.rim_r = rim_r;
    pt->u.gate.start_r = r_start;
    pt->u.gate.omega = lp_rand_range(0.55f, 0.90f) * em->speed;

    *timer = lp_rand_range(6.0f, 11.0f);
}

static bool gate_step_particle(const ParticleStepCtx *ctx, SimParticle *pt)
{
    (void)ctx;
    if (pt->emitter_idx == -2 && pt->u.gate.slot < MAX_TRACKED_GATES) {
        const TrackedTimeGate *g = &tracked_gates[pt->u.gate.slot];
        if (!g->active) {
            return false;
        }
        pt->u.gate.cx = g->cx;
        pt->u.gate.cy = g->cy;
        pt->u.gate.rim_r = g->rim_r;
        if (pt->u.gate.start_r < g->rim_r + 6.0f) {
            pt->u.gate.start_r = g->rim_r + 12.0f;
        }
    }

    float u = lp_tick15_frac(pt->age, pt->life, NULL);
    float pull = 0.35f * u + 0.65f * u * u;
    float cur_r = pt->u.gate.start_r - (pt->u.gate.start_r - (pt->u.gate.rim_r - 0.5f)) * pull;
    if (cur_r <= pt->u.gate.rim_r + 0.5f) {
        return false;
    }
    float cur_ang = pt->phase + pt->u.gate.omega * pull;
    pt->x = pt->u.gate.cx + cosf(cur_ang) * cur_r;
    pt->y = pt->u.gate.cy + sinf(cur_ang) * cur_r;
    return true;
}

static bool gate_render_particle(const ParticleRenderCtx *ctx, const SimParticle *pt,
                                 float px, float py, nshvc_particle *out)
{
    (void)ctx;
    /* SNES Time Gate palette ramp at 15 FPS:
       #218CFF (or #7858F0 outer accent when expanded) -> #4ACEFF -> #73FFFF -> #CEFFFF. */
    float step_frac = lp_tick15_frac(pt->age, pt->life, NULL);
    float r, g, b;
    if (step_frac < 0.22f) {
        if (pt->u.gate.violet) {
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
    if (pt->emitter_idx == -2 && pt->u.gate.slot < MAX_TRACKED_GATES &&
        tracked_gates[pt->u.gate.slot].expanded && step_frac >= 0.78f) {
        /* Crisp axis-aligned 2x1 / 1x2 tangential shear tick right before vanishing at the open rim. */
        float adx = fabsf(pt->x - pt->u.gate.cx);
        float ady = fabsf(pt->y - pt->u.gate.cy);
        if (ady > adx) {
            pw = 2.0f;
        } else {
            ph = 2.0f;
        }
    }

    lp_emit_pixel(out, px, py, pw, ph, r, g, b, pt->alpha, pt->layer_mask);
    return true;
}

const ParticleKindOps lp_ops_time_gate = {
    .step_emitter    = gate_step_emitter,
    .step_particle   = gate_step_particle,
    .render_particle = gate_render_particle
};
