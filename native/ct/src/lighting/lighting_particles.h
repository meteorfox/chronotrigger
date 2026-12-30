/*
 * lighting_particles.h: atmospheric 2D particle emitters (embers, fireflies, spores, sparks,
 * sunlit dust) and transient screen-space spark bursts (used by battle spells).
 *
 * Keeps no gameplay state (excluded from state/run-ahead in CMakeLists.txt).
 */
#ifndef CT_LIGHTING_PARTICLES_H
#define CT_LIGHTING_PARTICLES_H

#include "lighting/lighting_config.h"
#include "nshvc/nshvc.h"

/* Parameters for an immediate screen-space burst of sparks/motes (in picture dots). */
typedef struct ParticleBurst {
    float x, y;                 /* center in picture dots */
    float spread;               /* initial radial scatter in dots */
    float r, g, b;              /* base RGB tint */
    float speed_min, speed_max; /* initial speed in dots/sec */
    float angle_center;         /* emit direction in radians (ignored if full_circle) */
    float angle_spread;         /* half-cone spread in radians */
    bool  full_circle;          /* true: 360-degree radial burst */
    float gravity;              /* +Y downward acceleration (dots/sec^2); negative rises */
    float drag;                 /* exponential velocity damping per second */
    float size_min, size_max;   /* radius range in picture dots */
    float life_min, life_max;   /* lifetime range in seconds */
    float alpha;                /* peak brightness/opacity */
    float additivity;           /* 0 = alpha blend, 1 = additive glow */
    uint8_t shape;              /* NSHVC_PARTICLE_SOFT or NSHVC_PARTICLE_SPARK */
    int count;                  /* number of particles to spawn */
} ParticleBurst;

/* Clears all active simulated particles (e.g. on scene change or lighting toggle off). */
void lighting_particles_reset(void);

/* Spawns a burst of transient screen-space particles into the active pool. */
void lighting_particles_burst(const ParticleBurst *burst);

/* Advances scene emitters and active particles by frame dt and submits them to nativeshvc. */
void lighting_particles_update_and_submit(const LightingScene *S,
                                          const float smooth_w[LIGHT_STATES_MAX],
                                          const nshvc_rect *clip_rects,
                                          uint32_t clip_rect_count,
                                          uint8_t style,
                                          double t,
                                          bool world,
                                          bool battle);

#endif
