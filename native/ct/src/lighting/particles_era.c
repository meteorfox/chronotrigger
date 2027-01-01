/*
 * particles_era.c: 16-bit Era Ambient particle pass across all five Chrono Trigger eras
 * (1000 A.D. Fair/sunbeams, 600 A.D. woodland mist & 2-frame dew splashes, 2300 A.D.
 * wasteland grit & failing conduit sparks, 12,000 B.C. Zeal sky updrafts, and
 * 65,000,000 B.C. volcanic ash & thermal embers).
 */
#include <math.h>

#include "lighting/particles_internal.h"

static float auto_era_timer;
static float era_fx_timer;

void lp_era_reset(bool seed_timers)
{
    auto_era_timer = 0.0f;
    era_fx_timer = seed_timers ? lp_rand_range(40.0f, 105.0f) : 0.0f;
}

/* Verified outdoor field maps that receive subtle automatic Era Ambient particles
   when the scene does not declare custom [[particles]] blocks of its own. */
static int auto_era_ambient_kind(u16 place)
{
    switch (place) {
    /* 1000 A.D. Millennial Fair & Guardia Forest */
    case 0x005: case 0x006: case 0x007: case 0x008: case 0x014:
        return PARTICLE_ERA_FAIR;
    /* 600 A.D. Truce Canyon, Cursed Woods & Denadoro Mts */
    case 0x070: case 0x071: case 0x08C: case 0x091: case 0x092: case 0x093:
        return PARTICLE_ERA_WOODS;
    /* 2300 A.D. Bangor Dome, Site 16 Ruins & Proto Dome */
    case 0x0D0: case 0x0D1: case 0x0D2: case 0x0D5: case 0x0D6: case 0x0E3:
        return PARTICLE_ERA_FUTURE;
    /* 12,000 B.C. Enhasa, Zeal Skyway, Palace & Kajar */
    case 0x141: case 0x146: case 0x151: case 0x152: case 0x153:
        return PARTICLE_ERA_ZEAL;
    /* 65,000,000 B.C. Mystic Mts, Ioka & Prehistoric Woods */
    case 0x110: case 0x111: case 0x112: case 0x113: case 0x114:
        return PARTICLE_ERA_VOLCANIC;
    default:
        return -1;
    }
}

static bool is_fair_field_place(u16 place)
{
    return place >= 0x005 && place <= 0x008;
}

static uint8_t era_default_mask(int kind)
{
    if (kind == PARTICLE_ERA_ZEAL || kind == PARTICLE_ERA_FUTURE) {
        return (uint8_t)(NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BG3 | NSHVC_LIGHT_BACKDROP);
    }
    return (uint8_t)(NSHVC_LIGHT_BG1 | NSHVC_LIGHT_BG2 | NSHVC_LIGHT_BACKDROP);
}

static void spawn_era_particle(const ParticleStepCtx *ctx, int em_idx, const ParticleEmitter *em,
                               int kind, uint8_t variant, float speed, float alpha)
{
    float sp = speed > 0.1f ? speed : 1.0f;
    SimParticle *pt = lp_alloc();
    pt->screen_space = true;
    pt->emitter_idx = (int8_t)em_idx;
    pt->kind = (uint8_t)kind;
    pt->shape = NSHVC_PARTICLE_PIXEL;
    pt->layer_mask = lp_emitter_layer_mask(em, era_default_mask(kind));
    pt->variant = variant;
    pt->x = lp_rand_range(4.0f, ctx->pic_w - 4.0f);
    pt->y = lp_rand_range(6.0f, ctx->pic_h - 6.0f);
    pt->spawn_x = pt->x;
    pt->spawn_y = pt->y;
    pt->phase = lp_rand_range(0.0f, 6.2831853f);
    pt->size = 1.0f;
    pt->alpha = alpha;

    switch (kind) {
    case PARTICLE_ERA_FAIR: {
        if (!ctx->world && is_fair_field_place(ctx->place)) {
            float pick = lp_rand01();
            if (pick < 0.18f) {
                pt->variant = 1; /* festive rose petal speck */
            } else if (pick < 0.32f) {
                pt->variant = 2; /* festive sky-aqua confetti speck */
            } else {
                pt->variant = 0; /* sunlit gold/cream dust mote */
            }
        } else {
            pt->variant = 0;
        }
        pt->vx = lp_rand_range(0.16f, 0.26f) * 60.0f * sp;
        pt->vy = lp_rand_range(0.10f, 0.18f) * 60.0f * sp;
        pt->life = lp_rand_range(3.0f, 4.5f);
        pt->u.mote.glint_start = lp_rand_range(0.16f, 0.72f);
        pt->u.mote.jitter_timer = lp_rand_range(24.0f, 44.0f);
        break;
    }
    case PARTICLE_ERA_WOODS: {
        if (variant == 1) {
            /* Stationary 2-frame ground dew/rain splash (4f 1x1 -> 4f 2x1 -> gone). */
            pt->x = lp_rand_range(16.0f, ctx->pic_w - 16.0f);
            pt->y = lp_rand_range(36.0f, ctx->pic_h - 14.0f);
            pt->life = 8.0f / 60.0f;
        } else {
            pt->vx = -lp_rand_range(0.18f, 0.28f) * 60.0f * sp;
            pt->vy = lp_rand_range(0.10f, 0.16f) * 60.0f * sp;
            pt->life = lp_rand_range(3.0f, 4.2f);
            pt->u.mote.glint_start = lp_rand_range(0.20f, 0.74f);
            pt->u.mote.jitter_timer = lp_rand_range(28.0f, 48.0f);
        }
        break;
    }
    case PARTICLE_ERA_FUTURE: {
        /* Windblown wasteland rust-ash grit (1x1 or rare 2x1 streak). */
        pt->variant = (lp_rand01() < 0.25f) ? 1 : 0;
        pt->vx = -lp_rand_range(0.85f, 1.40f) * 60.0f * sp;
        pt->vy = lp_rand_range(0.06f, 0.14f) * 60.0f * sp;
        pt->life = lp_rand_range(1.6f, 2.6f);
        break;
    }
    case PARTICLE_ERA_ZEAL: {
        /* Luminous upward-drifting sky-updraft mote. */
        pt->vx = lp_rand_range(-0.05f, 0.05f) * 60.0f * sp;
        pt->vy = -lp_rand_range(0.38f, 0.68f) * 60.0f * sp;
        pt->life = lp_rand_range(2.8f, 4.0f);
        pt->u.mote.glint_start = lp_rand_range(0.56f, 0.76f);
        pt->u.mote.jitter_timer = lp_rand_range(20.0f, 34.0f);
        break;
    }
    case PARTICLE_ERA_VOLCANIC: {
        if (variant == 1) {
            pt->vx = lp_rand_range(-0.08f, 0.04f) * 60.0f * sp;
            pt->vy = -lp_rand_range(0.24f, 0.40f) * 60.0f * sp;
            pt->life = lp_rand_range(2.2f, 3.2f);
            pt->u.mote.jitter_timer = lp_rand_range(22.0f, 36.0f);
        } else {
            pt->vx = -lp_rand_range(0.24f, 0.40f) * 60.0f * sp;
            pt->vy = lp_rand_range(0.14f, 0.24f) * 60.0f * sp;
            pt->life = lp_rand_range(3.0f, 4.5f);
            pt->u.mote.jitter_timer = lp_rand_range(22.0f, 36.0f);
        }
        break;
    }
    case PARTICLE_ERA_SNOW: {
        /* 12,000 B.C. Dark Ages drifting glacial snow flurries (1x1 or wind-sheared 2x1). */
        pt->variant = (lp_rand01() < 0.22f) ? 1 : 0;
        pt->vx = -lp_rand_range(0.18f, 0.36f) * 60.0f * sp;
        pt->vy = lp_rand_range(0.22f, 0.44f) * 60.0f * sp;
        pt->life = lp_rand_range(2.8f, 4.4f);
        pt->u.mote.glint_start = lp_rand_range(0.20f, 0.72f);
        pt->u.mote.jitter_timer = lp_rand_range(16.0f, 32.0f);
        break;
    }
    default:
        break;
    }
}

static void spawn_future_spark_burst(const ParticleStepCtx *ctx, int em_idx,
                                     const ParticleEmitter *em, float speed, float alpha)
{
    float cx = lp_rand_range(24.0f, ctx->pic_w - 24.0f);
    float cy = lp_rand_range(34.0f, ctx->pic_h - 24.0f);
    float sp = speed > 0.1f ? speed : 1.0f;
    int count = 2 + (lp_rand01() < 0.50f ? 1 : 0);

    for (int k = 0; k < count; k++) {
        SimParticle *pt = lp_alloc();
        pt->screen_space = true;
        pt->emitter_idx = (int8_t)em_idx;
        pt->kind = PARTICLE_ERA_FUTURE;
        pt->shape = NSHVC_PARTICLE_PIXEL;
        pt->layer_mask = lp_emitter_layer_mask(em, era_default_mask(PARTICLE_ERA_FUTURE));
        pt->variant = 2; /* electrical conduit spark */
        pt->x = cx + lp_rand_range(-1.5f, 1.5f);
        pt->y = cy + lp_rand_range(-1.5f, 1.5f);
        pt->spawn_x = pt->x;
        pt->spawn_y = pt->y;
        pt->vx = lp_rand_range(-0.65f, 0.65f) * 60.0f * sp;
        pt->vy = lp_rand_range(-0.75f, -0.20f) * 60.0f * sp;
        pt->life = 10.0f / 60.0f;
        pt->size = 1.0f;
        pt->alpha = alpha;
        pt->u.burst.ay = 0.08f * 60.0f * 60.0f;
    }
}

static void step_era_driver(const ParticleStepCtx *ctx, int em_idx, const ParticleEmitter *em,
                            int kind, float rate, float speed, float alpha, float *timer_ptr)
{
    if (ctx->world && ls_world_tilted()) {
        return;
    }

    int cap = (int)roundf(rate);
    if (cap < 1) cap = 1;
    if (cap > 7) cap = 7;

    *timer_ptr -= ctx->dt_frames;
    if (*timer_ptr <= 0.0f) {
        if (kind == PARTICLE_ERA_WOODS) {
            int mist_cap = ctx->world ? (cap > 5 ? 5 : cap) : (cap > 4 ? 4 : cap);
            if (lp_count_kind_variant(em_idx, PARTICLE_ERA_WOODS, 0) < mist_cap) {
                spawn_era_particle(ctx, em_idx, em, kind, 0, speed, alpha);
            }
            *timer_ptr = lp_rand_range(20.0f, 44.0f);
        } else if (kind == PARTICLE_ERA_FUTURE) {
            int grit_cap = cap > 5 ? 5 : cap;
            int active_grit = lp_count_kind_variant(em_idx, PARTICLE_ERA_FUTURE, 0)
                            + lp_count_kind_variant(em_idx, PARTICLE_ERA_FUTURE, 1);
            if (active_grit < grit_cap) {
                spawn_era_particle(ctx, em_idx, em, kind, 0, speed, alpha);
            }
            *timer_ptr = lp_rand_range(12.0f, 26.0f);
        } else if (kind == PARTICLE_ERA_VOLCANIC) {
            int ash_cap = cap > 5 ? 5 : cap;
            int ember_cap = (cap >= 6) ? 2 : 1;
            int active_ash = lp_count_kind_variant(em_idx, PARTICLE_ERA_VOLCANIC, 0);
            int active_embers = lp_count_kind_variant(em_idx, PARTICLE_ERA_VOLCANIC, 1);
            if (active_ash < ash_cap && (active_embers >= ember_cap || lp_rand01() < 0.72f)) {
                spawn_era_particle(ctx, em_idx, em, kind, 0, speed, alpha);
            } else if (active_embers < ember_cap) {
                spawn_era_particle(ctx, em_idx, em, kind, 1, speed, alpha);
            }
            *timer_ptr = lp_rand_range(16.0f, 36.0f);
        } else {
            if (lp_count_emitter(em_idx) < cap) {
                spawn_era_particle(ctx, em_idx, em, kind, 0, speed, alpha);
            }
            *timer_ptr = lp_rand_range(18.0f, 40.0f);
        }
    }

    /* Field-only micro accents: 600 A.D. 2-frame ground dew/rain splashes & 2300 A.D. sparks. */
    if (!ctx->world && ctx->allow_pop) {
        if (kind == PARTICLE_ERA_WOODS) {
            era_fx_timer -= ctx->dt_frames;
            if (era_fx_timer <= 0.0f) {
                if (lp_count_kind_variant(em_idx, PARTICLE_ERA_WOODS, 1) < 2) {
                    spawn_era_particle(ctx, em_idx, em, kind, 1, speed, alpha);
                }
                era_fx_timer = lp_rand_range(45.0f, 95.0f);
            }
        } else if (kind == PARTICLE_ERA_FUTURE) {
            era_fx_timer -= ctx->dt_frames;
            if (era_fx_timer <= 0.0f) {
                if (lp_count_kind_variant(em_idx, PARTICLE_ERA_FUTURE, 2) == 0) {
                    spawn_future_spark_burst(ctx, em_idx, em, speed, alpha);
                }
                era_fx_timer = lp_rand_range(150.0f, 270.0f);
            }
        }
    }
}

void lp_era_step_auto(const ParticleStepCtx *ctx)
{
    if (ctx->battle || ctx->world || ctx->scene == NULL || ctx->scene->emitter_count > 0) {
        return;
    }
    int auto_kind = auto_era_ambient_kind(ctx->place);
    if (auto_kind < 0) {
        return;
    }
    float auto_rate = (auto_kind == PARTICLE_ERA_FAIR || auto_kind == PARTICLE_ERA_WOODS) ? 6.0f : 7.0f;
    float auto_alpha = (auto_kind == PARTICLE_ERA_ZEAL) ? 0.90f : 0.85f;
    step_era_driver(ctx, -3, NULL, auto_kind, auto_rate, 1.0f, auto_alpha, &auto_era_timer);
}

static void era_step_emitter(const ParticleStepCtx *ctx, int em_idx,
                             const ParticleEmitter *em, float fade)
{
    step_era_driver(ctx, em_idx, em, em->kind, em->rate, em->speed,
                    em->alpha * fade, lp_emit_timer(em_idx));
}

static bool era_step_particle(const ParticleStepCtx *ctx, SimParticle *pt)
{
    /* Couple screen-space Era Ambient particles to map camera scrolling. */
    pt->x -= ctx->cam_dx;
    pt->y -= ctx->cam_dy;

    if (pt->kind == PARTICLE_ERA_WOODS && pt->variant == 1) {
        return true;
    }
    if (pt->kind == PARTICLE_ERA_FUTURE && pt->variant == 2) {
        pt->vy += pt->u.burst.ay * ctx->dt;
        pt->x += pt->vx * ctx->dt;
        pt->y += pt->vy * ctx->dt;
        return true;
    }

    pt->x += pt->vx * ctx->dt;
    pt->y += pt->vy * ctx->dt;
    if (pt->u.mote.jitter_timer > 0.0f) {
        pt->u.mote.jitter_timer -= ctx->dt_frames;
        if (pt->u.mote.jitter_timer <= 0.0f) {
            pt->x += (lp_rand01() < 0.5f) ? -1.0f : 1.0f;
            pt->u.mote.jitter_timer = lp_rand_range(26.0f, 44.0f);
        }
    }
    if (pt->x < -2.0f) pt->x += ctx->pic_w + 4.0f;
    else if (pt->x > ctx->pic_w + 2.0f) pt->x -= ctx->pic_w + 4.0f;
    if (pt->y < -2.0f) pt->y += ctx->pic_h + 4.0f;
    else if (pt->y > ctx->pic_h + 2.0f) pt->y -= ctx->pic_h + 4.0f;
    return true;
}

static bool era_render_particle(const ParticleRenderCtx *ctx, const SimParticle *pt,
                                float px, float py, nshvc_particle *out)
{
    if (ctx->world && ls_world_tilted()) {
        return false;
    }
    int tick = 0;
    float step_frac = lp_tick15_frac(pt->age, pt->life, &tick);
    float r = 1.0f, g = 1.0f, b = 1.0f;
    float pw = 1.0f, ph = 1.0f;

    if (pt->kind == PARTICLE_ERA_FAIR) {
        bool glint = (step_frac >= pt->u.mote.glint_start && step_frac <= pt->u.mote.glint_start + 0.16f);
        if (step_frac >= 0.85f && (tick & 1) != 0) {
            return false;
        }
        if (pt->variant == 1) {
            /* Festive Millennial Fair rose petal */
            if (glint) {
                r = 255.0f / 255.0f; g = 208.0f / 255.0f; b = 228.0f / 255.0f;
            } else if (step_frac < 0.68f) {
                r = 240.0f / 255.0f; g = 136.0f / 255.0f; b = 184.0f / 255.0f;
            } else {
                r = 180.0f / 255.0f; g = 88.0f / 255.0f; b = 128.0f / 255.0f;
            }
        } else if (pt->variant == 2) {
            /* Festive Millennial Fair sky confetti */
            if (glint) {
                r = 208.0f / 255.0f; g = 244.0f / 255.0f; b = 255.0f / 255.0f;
            } else if (step_frac < 0.68f) {
                r = 120.0f / 255.0f; g = 200.0f / 255.0f; b = 240.0f / 255.0f;
            } else {
                r = 72.0f / 255.0f; g = 136.0f / 255.0f; b = 176.0f / 255.0f;
            }
        } else {
            /* Sunlit gold/cream dust mote */
            if (glint) {
                r = 255.0f / 255.0f; g = 246.0f / 255.0f; b = 204.0f / 255.0f;
            } else if (step_frac < 0.65f) {
                r = 248.0f / 255.0f; g = 216.0f / 255.0f; b = 120.0f / 255.0f;
            } else {
                r = 216.0f / 255.0f; g = 168.0f / 255.0f; b = 72.0f / 255.0f;
            }
        }
    } else if (pt->kind == PARTICLE_ERA_WOODS) {
        if (pt->variant == 1) {
            int fnum = (int)floorf(pt->age * 60.0f);
            if (fnum < 4) {
                r = 192.0f / 255.0f; g = 220.0f / 255.0f; b = 255.0f / 255.0f;
            } else {
                pw = 2.0f;
                r = 104.0f / 255.0f; g = 132.0f / 255.0f; b = 164.0f / 255.0f;
            }
        } else {
            bool glint = (step_frac >= pt->u.mote.glint_start && step_frac <= pt->u.mote.glint_start + 0.16f);
            if (step_frac >= 0.85f && (tick & 1) != 0) {
                return false;
            }
            if (glint) {
                r = 168.0f / 255.0f; g = 200.0f / 255.0f; b = 232.0f / 255.0f;
            } else if (step_frac < 0.62f) {
                r = 104.0f / 255.0f; g = 132.0f / 255.0f; b = 164.0f / 255.0f;
            } else {
                r = 68.0f / 255.0f; g = 88.0f / 255.0f; b = 112.0f / 255.0f;
            }
        }
    } else if (pt->kind == PARTICLE_ERA_FUTURE) {
        if (pt->variant == 2) {
            int fnum = (int)floorf(pt->age * 60.0f);
            if (fnum < 2) {
                r = 1.0f; g = 1.0f; b = 1.0f;
            } else if (fnum < 6) {
                r = 255.0f / 255.0f; g = 224.0f / 255.0f; b = 104.0f / 255.0f;
            } else {
                r = 200.0f / 255.0f; g = 104.0f / 255.0f; b = 32.0f / 255.0f;
            }
        } else {
            pw = (pt->variant == 1) ? 2.0f : 1.0f;
            if (step_frac >= 0.85f && (tick & 1) != 0) {
                return false;
            }
            if (step_frac < 0.55f) {
                r = 152.0f / 255.0f; g = 139.0f / 255.0f; b = 126.0f / 255.0f;
            } else if (step_frac < 0.85f) {
                r = 104.0f / 255.0f; g = 94.0f / 255.0f; b = 86.0f / 255.0f;
            } else {
                r = 72.0f / 255.0f; g = 64.0f / 255.0f; b = 60.0f / 255.0f;
            }
        }
    } else if (pt->kind == PARTICLE_ERA_ZEAL) {
        bool glint = (step_frac >= pt->u.mote.glint_start && step_frac <= pt->u.mote.glint_start + 0.12f);
        if (step_frac >= 0.86f && (tick & 1) != 0) {
            return false;
        }
        if (glint) {
            r = 1.0f; g = 1.0f; b = 1.0f;
        } else if (step_frac < 0.25f) {
            r = 104.0f / 255.0f; g = 168.0f / 255.0f; b = 248.0f / 255.0f;
        } else if (step_frac < 0.58f) {
            r = 184.0f / 255.0f; g = 228.0f / 255.0f; b = 255.0f / 255.0f;
        } else if (step_frac < 0.86f) {
            r = 228.0f / 255.0f; g = 204.0f / 255.0f; b = 255.0f / 255.0f;
        } else {
            r = 104.0f / 255.0f; g = 168.0f / 255.0f; b = 248.0f / 255.0f;
        }
    } else if (pt->kind == PARTICLE_ERA_SNOW) {
        bool glint = (step_frac >= pt->u.mote.glint_start && step_frac <= pt->u.mote.glint_start + 0.14f);
        if (step_frac >= 0.85f && (tick & 1) != 0) {
            return false;
        }
        pw = (pt->variant == 1) ? 2.0f : 1.0f;
        if (glint) {
            r = 1.0f; g = 1.0f; b = 1.0f;
        } else if (step_frac < 0.62f) {
            r = 216.0f / 255.0f; g = 236.0f / 255.0f; b = 255.0f / 255.0f;
        } else {
            r = 152.0f / 255.0f; g = 184.0f / 255.0f; b = 224.0f / 255.0f;
        }
    } else { /* PARTICLE_ERA_VOLCANIC */
        if (pt->variant == 1) {
            if (step_frac >= 0.72f && (tick & 1) != 0) {
                return false;
            }
            if (step_frac < 0.25f) {
                r = 255.0f / 255.0f; g = 224.0f / 255.0f; b = 128.0f / 255.0f;
            } else if (step_frac < 0.72f) {
                r = 255.0f / 255.0f; g = 120.0f / 255.0f; b = 40.0f / 255.0f;
            } else {
                r = 152.0f / 255.0f; g = 40.0f / 255.0f; b = 24.0f / 255.0f;
            }
        } else {
            if (step_frac >= 0.82f && (tick & 1) != 0) {
                return false;
            }
            if (step_frac < 0.45f) {
                r = 168.0f / 255.0f; g = 154.0f / 255.0f; b = 136.0f / 255.0f;
            } else if (step_frac < 0.82f) {
                r = 116.0f / 255.0f; g = 102.0f / 255.0f; b = 92.0f / 255.0f;
            } else {
                r = 78.0f / 255.0f; g = 68.0f / 255.0f; b = 62.0f / 255.0f;
            }
        }
    }

    lp_emit_pixel(out, px, py, pw, ph, r, g, b, pt->alpha, pt->layer_mask);
    return true;
}

const ParticleKindOps lp_ops_era = {
    .step_emitter    = era_step_emitter,
    .step_particle   = era_step_particle,
    .render_particle = era_render_particle
};
