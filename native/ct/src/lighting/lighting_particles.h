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

/* Elemental ground residue decals lingering briefly on battle floor tiles after impact. */
typedef enum BattleResidueKind {
    BATTLE_RESIDUE_NONE      = 0,
    BATTLE_RESIDUE_ICE       = 1,
    BATTLE_RESIDUE_FIRE      = 2,
    BATTLE_RESIDUE_LIGHTNING = 3,
    BATTLE_RESIDUE_WATER     = 4,
    BATTLE_RESIDUE_SHADOW    = 5
} BattleResidueKind;

/* Physical battleground surface material used to adapt elemental ground reactions. */
typedef enum BattleSurfaceKind {
    BATTLE_SURFACE_GRASS    = 0,
    BATTLE_SURFACE_WOOD     = 1,
    BATTLE_SURFACE_DIRT     = 2,
    BATTLE_SURFACE_STONE    = 3,
    BATTLE_SURFACE_METAL    = 4,
    BATTLE_SURFACE_ICE_SNOW = 5,
    BATTLE_SURFACE_ETHEREAL = 6
} BattleSurfaceKind;

typedef struct BattleGroundResidueDesc {
    float   x, y;               /* ground contact center in picture dots */
    float   rx, ry;             /* footprint semi-axes in picture dots (0 = default) */
    uint8_t kind;               /* BattleResidueKind */
    uint8_t surface;            /* BattleSurfaceKind */
    float   tier;               /* 0..1 drama weight */
    float   delay;              /* seconds before ripple reaches this patch */
    bool    satellite;          /* true: smaller surrounding environmental terrain patch */
} BattleGroundResidueDesc;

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

/* Spawns or refreshes an elemental ground residue patch beneath a struck battle target. */
void lighting_particles_battle_residue(const BattleGroundResidueDesc *desc);

/* Spawns slow-drifting lingering environmental frost flakes over a chilled battle zone. */
void lighting_particles_battle_frost_mist(float x, float y, float rx, float ry, int count);

/* Spawns surface-adapted fire embers, sparks, and smoke/steam wisps over a battle zone. */
void lighting_particles_battle_fire_embers(float x, float y, float rx, float ry,
                                           int count, float tier, uint8_t surface);

/* Spawns surface-adapted residual lightning static sparks and brief ozone wisps. */
void lighting_particles_battle_lightning_sparks(float x, float y, float rx, float ry,
                                                int count, float tier, uint8_t surface);

/* Attaches transient crackling static arcs across a struck battle fighter's live sprite. */
void lighting_particles_battle_sprite_static(uint8_t fighter, float strength, float life,
                                             uint8_t surface);

/* Spawns surface-adapted arcing water splash droplets and mist spray across a battle zone. */
void lighting_particles_battle_water_splashes(float x, float y, float rx, float ry,
                                              int count, float tier, uint8_t surface);

/* Attaches transient wet specular glints and dripping droplets to a soaked fighter sprite. */
void lighting_particles_battle_sprite_wet(uint8_t fighter, float strength, float life,
                                          uint8_t surface);

/* Spawns surface-adapted rising dark shadow wisps and levitating void motes over a battle zone. */
void lighting_particles_battle_shadow_wisps(float x, float y, float rx, float ry,
                                            int count, float tier, uint8_t surface);

/* Attaches transient umbral shroud flecks and peeling dark miasma to a shadow-struck fighter. */
void lighting_particles_battle_sprite_shadow(uint8_t fighter, float strength, float life,
                                             uint8_t surface);

/* Coats background scenery (cliffs, walls, trees, floor) in crisp 16-bit white frost rime. */
void lighting_particles_battle_bg_frost(float cx, float cy, float rx, float ry,
                                        float tier, bool wide);

/* Coats a battle fighter's live sprite silhouette (OBJ-masked) in crisp white frost/ice.
   When encased is true, the fighter micro-shakes briefly before ice chunks break off them. */
void lighting_particles_battle_sprite_frost(uint8_t fighter, float strength, float life, bool encased);

/* Applies transient visual-only micro-shake offsets to frosted battle fighter sprites. */
void lighting_particles_battle_adjust_sprites(nshvc_sprite *list, uint32_t count);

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
