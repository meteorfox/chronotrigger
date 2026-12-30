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

/* Elemental/style classes for 16-bit pixel-art battle FX bursts. */
typedef enum BattleFxElem {
    BATTLE_FX_NONE = 0,
    BATTLE_FX_FIRE,
    BATTLE_FX_LIGHTNING,
    BATTLE_FX_ICE,
    BATTLE_FX_SHADOW,
    BATTLE_FX_HEAL,
    BATTLE_FX_PHYS_TECH,
    BATTLE_FX_PHYS_HIT
} BattleFxElem;

/* Parameters for a crisp 16-bit pixel-art battle particle burst or trail accent. */
typedef struct BattleFxBurst {
    float   x, y;               /* center in picture dots */
    float   spread;             /* initial scatter radius in dots (0 = auto) */
    uint8_t elem;               /* BattleFxElem */
    float   tier;               /* 0..1 drama weight (MP / single / dual / triple) */
    bool    impact;             /* true: impact pop; false: cast/flight trail accent */
    bool    critical;           /* true: extra gold glint accent */
    bool    directional;        /* true: directional impact spray cone along (dir_x, dir_y) */
    float   dir_x, dir_y;       /* unit impact direction (attacker -> target) */
    int     count;              /* explicit particle count (0 = auto from tier & impact) */
} BattleFxBurst;

/* Magic caster charge aura styles (classic 16-bit JRPG ground ki halo + 3D orbits). */
typedef enum BattleAuraStyle {
    BATTLE_AURA_NONE       = 0,
    BATTLE_AURA_PULSE_HALO = 1, /* low-MP magic: concentric pulsing ground ki halo */
    BATTLE_AURA_ORBIT      = 2, /* internal layer: multi-plane 3D orbiting elemental satellites */
    BATTLE_AURA_COMBO      = 3  /* high-MP / Dual / Triple magic: ground ki halo + 3D orbits */
} BattleAuraStyle;

/* Parameters for emitting a caster-aura step or release glint around a magic caster. */
typedef struct BattleCasterAura {
    float   body_x, body_y;     /* caster body/hands center in picture dots */
    float   foot_x, foot_y;     /* caster ground-base center in picture dots */
    uint8_t elem;               /* BattleFxElem */
    uint8_t style;              /* BattleAuraStyle */
    float   tier;               /* 0..1 drama weight */
    float   phase;              /* monotonically advancing caster animation phase (rad) */
    bool    release;            /* true: brief release glint right as spell launches */
} BattleCasterAura;

/* Footwork anime dust puff events for battle dashes, hops, landings, and skids. */
typedef enum BattleDustKind {
    BATTLE_DUST_DASH    = 0,
    BATTLE_DUST_TAKEOFF = 1,
    BATTLE_DUST_LAND    = 2,
    BATTLE_DUST_SKID    = 3
} BattleDustKind;

typedef struct BattleDustPuff {
    float   x, y;               /* fighter boot ground position in picture dots */
    float   dir_x, dir_y;       /* unit travel direction (dust kicks opposite) */
    uint8_t kind;               /* BattleDustKind */
} BattleDustPuff;

/* Clears all active simulated particles (e.g. on scene change or lighting toggle off). */
void lighting_particles_reset(void);

/* Spawns a burst of transient screen-space particles into the active pool. */
void lighting_particles_burst(const ParticleBurst *burst);

/* Spawns crisp 1:1 pixel-art stepped-palette battle particles into the active pool. */
void lighting_particles_battle_burst(const BattleFxBurst *burst);

/* Spawns subtle 16-bit magical caster aura particles around a spellcaster. */
void lighting_particles_battle_aura(const BattleCasterAura *aura);

/* Spawns subtle battle footwork dust puffs at a fighter's boots. */
void lighting_particles_battle_dust(const BattleDustPuff *dust);

/* Advances scene emitters and active particles by frame dt and submits them to nativeshvc. */
void lighting_particles_update_and_submit(const LightingScene *S,
                                          const float smooth_w[LIGHT_STATES_MAX],
                                          const nshvc_rect *clip_rects,
                                          uint32_t clip_rect_count,
                                          uint8_t style,
                                          double t,
                                          bool world,
                                          bool battle,
                                          int shake_x,
                                          int shake_y);

#endif
