/*
 * lighting_config.h: TOML-backed global, preset, and per-scene lighting configuration.
 *
 * Designed for self-contained per-scene TOML configs and live in-game tuning:
 *   lighting/global.toml              - Master multipliers & fallback default preset
 *   lighting/presets.toml             - Reusable curated mood presets
 *   lighting/scenes/0xNNN_*.toml      - Per-scene overrides, light sources, placed lights & prop shadows
 *
 * Every loaded value is strictly clamped by guardrails, malformed files never crash, and built-in
 * immutable factory defaults guarantee [RESET] can always recover cleanly.
 * Kept out of gameplay state (NOT_STATE in CMakeLists.txt).
 */
#ifndef CT_LIGHTING_CONFIG_H
#define CT_LIGHTING_CONFIG_H

#include "nshvc/nshvc.h"
#include "system/types.h"

enum {
    LIGHT_PRESETS_MAX      = 32,
    LIGHT_GROUPS_MAX       = 16,
    LIGHT_PLACED_MAX       = 32,
    LIGHT_TILE_RULES_MAX   = 12,
    LIGHT_PROP_SHADOWS_MAX = 24,
    LIGHT_STATES_MAX       = 8,
    LIGHT_EMITTERS_MAX       = 12,
    LIGHT_BLOCKERS_MAX       = 24,
    LIGHT_TEMPLATES_MAX      = 96,
    LIGHT_SHAFT_PROFILES_MAX = 16,
    LIGHT_SHAFT_SPANS_MAX    = 12,
    LIGHT_GOBOS_MAX          = NSHVC_GOBOS_MAX,
    LIGHT_GOBO_KIND_GRID     = 0,
    LIGHT_GOBO_KIND_MOSAIC   = 1,
    LIGHT_GOBO_PALETTE_MAX   = 16,
    LIGHT_GOBO_ROWS_MAX      = 32,
    LIGHT_GOBO_COLS_MAX      = 32
};

/* Live tilemap / sprite capture source for dynamic projected gobos. */
enum {
    LIGHT_GOBO_CAP_NONE       = 0,
    LIGHT_GOBO_CAP_BG         = 1, /* enabled BG layers (1+2+3 composited in Mode 1 priority order) */
    LIGHT_GOBO_CAP_BG1        = 2,
    LIGHT_GOBO_CAP_BG2        = 3,
    LIGHT_GOBO_CAP_BG3        = 4,
    LIGHT_GOBO_CAP_SPRITES    = 5, /* active sprites in picture.sprites[] */
    LIGHT_GOBO_CAP_BG_SPRITES = 6  /* active sprites composited over enabled BG layers */
};

/* Declarative 2D RGBA projected gobo pattern loaded from lighting/shaft_profiles.toml (slot 0 = none). */
typedef struct GoboDef {
    char id[24];
    char label[20];
    int kind;               /* LIGHT_GOBO_KIND_GRID or LIGHT_GOBO_KIND_MOSAIC */
    int cols, rows;         /* grid cell counts (GRID) */
    float arch;             /* 0..0.8 fraction of height tapered into a pointed Gothic arch */
    float mullion;          /* 0..0.5 vertical bar width fraction (GRID) */
    float transom;          /* 0..0.5 horizontal bar height fraction (GRID) */
    float border;           /* 0..0.4 outer frame width fraction (GRID) */
    float edge_softness;    /* 0..0.2 edge feathering */
    float r, g, b;          /* tint color (GRID) */
    int palette_count;
    char pal_key[LIGHT_GOBO_PALETTE_MAX];
    float pal_rgba[LIGHT_GOBO_PALETTE_MAX][4]; /* [a, r, g, b] */
    int row_count;
    char grid_rows[LIGHT_GOBO_ROWS_MAX][LIGHT_GOBO_COLS_MAX + 4];
} GoboDef;

enum {
    LIGHT_SHAFT_MOTION_AUTO = -1 /* use the selected shaft profile's default_motion */
};

/* One horizontal aperture span inside a declarative 1D shaft occluder profile. */
typedef struct ShaftProfileSpan {
    float u0, u1;           /* normalized [0..1] start and end across the beam */
    float alpha;            /* 0..1 light transmittance (1 = open gap, 0 = solid bar) */
    float r, g, b;          /* linear RGB filter tint (e.g. stained glass; [1,1,1] = clear) */
} ShaftProfileSpan;

/* Named 1D RGBA occluder profile loaded from lighting/shaft_profiles.toml (slot 0 = procedural fluted). */
typedef struct ShaftProfileDef {
    char id[24];
    char label[20];
    bool wrap;              /* true: seamless repeat for drifting canopy/overlays */
    float edge_softness;    /* 0..0.15 UV feather width around each span edge */
    int default_motion;     /* NSHVC_SHAFT_MOTION_* */
    char default_secondary[24];
    int span_count;
    ShaftProfileSpan spans[LIGHT_SHAFT_SPANS_MAX];
} ShaftProfileDef;

/* Atmospheric 2D particle emitter kinds ([[particles]] in scene TOMLs). */
enum {
    PARTICLE_EMBERS       = 0, /* integer-snapped rising campfire embers with 4-step color/size ramp */
    PARTICLE_FIREFLIES    = 1, /* rare perimeter 1x1 chartreuse fireflies with long dark pauses */
    PARTICLE_SPORES       = 2, /* slow floating cave/forest spores & mystical motes */
    PARTICLE_SPARKS       = 3, /* bright velocity-streaked rising/drifting sparks */
    PARTICLE_DUST         = 4, /* soft sunlit dust motes drifting in window shafts */
    PARTICLE_CANOPY       = 5, /* subtle 1x1 slate-blue canopy moon-motes tucked behind foliage */
    PARTICLE_BRAZIER      = 6, /* sequential blue brazier ignition pops + straight cold idle embers */
    PARTICLE_BLACK_WIND   = 7, /* intermittent 4x1/6x1 ground-plane violet-slate corridor wind gusts */
    PARTICLE_MANA_SIPHON  = 8, /* accelerating 1x1 ritual motes pulled inward toward summoning altar */
    PARTICLE_ALTAR_STATIC = 9,  /* brief 2x2 dark-magenta/white static ticks snapping on altar floor tiles */
    PARTICLE_TIME_GATE    = 10, /* 6-8 1x1 cyan/white pixels pulled inward along a spiral to a Time Gate rim */
    PARTICLE_ERA_FAIR     = 11, /* 1000 A.D. sunlit dust & occasional Millennial Fair petal/confetti motes */
    PARTICLE_ERA_WOODS    = 12, /* 600 A.D. cool woodland mist & rare 2-frame ground dew/rain splashes */
    PARTICLE_ERA_FUTURE   = 13, /* 2300 A.D. windswept wasteland grit & rare failing electrical spark pops */
    PARTICLE_ERA_ZEAL     = 14, /* 12,000 B.C. ethereal upward-drifting luminous sky-updraft motes */
    PARTICLE_ERA_VOLCANIC = 15, /* 65,000,000 B.C. drifting volcanic ash flakes & rare rising thermal embers */
    PARTICLE_GLIMMER      = 16, /* crisp 16-bit twinkle cross-glints over water, crystals, snow & glass */
    PARTICLE_ERA_SNOW     = 17  /* 12,000 B.C. Dark Ages drifting glacial snow flurries */
};

/* Plain-English Z-layer placement for [[particles]] emitters. */
enum {
    PARTICLE_Z_AUTO   = 0, /* archetype default */
    PARTICLE_Z_BEHIND = 1, /* behind scenery (BG2 + Backdrop, tucked behind BG1 foliage/props) */
    PARTICLE_Z_FLOOR  = 2, /* floor / under party (BG1 + BG2 + Backdrop, never crosses sprites) */
    PARTICLE_Z_FRONT  = 3  /* foreground / over sprites (all layers) */
};

/* Era categories for reusable light source presets (lighting/light_presets.toml). */
enum {
    LIGHT_ERA_COMMON = 0,
    LIGHT_ERA_1000AD = 1,
    LIGHT_ERA_600AD  = 2,
    LIGHT_ERA_2300AD = 3,
    LIGHT_ERA_65MBC  = 4,
    LIGHT_ERA_12KBC  = 5,
    LIGHT_ERA_EOT    = 6,
    LIGHT_ERA_COUNT  = 7
};

/* Bitmask of scene/sprite mood properties overridden by a [[states]] block. */
enum {
    LIGHT_MOOD_AMBIENT         = 1u << 0,
    LIGHT_MOOD_DIR_COLOR       = 1u << 1,
    LIGHT_MOOD_DIR_INTENSITY   = 1u << 2,
    LIGHT_MOOD_DIR_ANGLE       = 1u << 3,
    LIGHT_MOOD_DIR_SHADOW_SCL  = 1u << 4,
    LIGHT_MOOD_WARMTH_LIFT     = 1u << 5,
    LIGHT_MOOD_SHADOW_STYLE    = 1u << 6,
    LIGHT_MOOD_SHADOW_OPACITY  = 1u << 7,
    LIGHT_MOOD_SHADOW_LENGTH   = 1u << 8,
    LIGHT_MOOD_SHADOW_SOFTNESS = 1u << 9,
    LIGHT_MOOD_RIM_STRENGTH    = 1u << 10,
    LIGHT_MOOD_BODY_SHADE      = 1u << 11,
    LIGHT_MOOD_CONTACT_AO      = 1u << 12,
    LIGHT_MOOD_CLOUD_SHADOW    = 1u << 13,
    LIGHT_MOOD_WATER_SHIMMER   = 1u << 14,
    LIGHT_MOOD_CANOPY_DAPPLE   = 1u << 15
};

/* Lighting TOML config schema version (decoupled from app SemVer tags). */
#define LIGHTING_SCHEMA_VERSION "1.0"

/* Global master settings & fallback defaults (lighting/global.toml). */
typedef struct LightingGlobal {
    char schema_version[16]; /* config schema version, e.g. "1.0" */
    int shadow_style;       /* NSHVC_SHADOW_OVAL (0) or NSHVC_SHADOW_SPRITE (1) */
    float shadow_strength;  /* 0.0 .. 2.0 master shadow opacity multiplier */
    float rim_scale;        /* 0.0 .. 2.0 master rim highlight multiplier */
    float light_scale;      /* 0.0 .. 2.0 master point light intensity multiplier */
    float ambient_lift;     /* -0.25 .. 0.50 global shadow floor lift */
    char default_preset[32];
} LightingGlobal;

/* Named light source tuning group (e.g. CAMPFIRE, BLUE FLAMES, STATUE FIRE, KITCHEN WINDOW). */
typedef struct LightSourceTuning {
    char name[20];
    char preset_id[32];     /* optional live reference to [light.<id>] in light_presets.toml (empty = custom/detached) */
    int shape;              /* NSHVC_LIGHT_POINT (0), NSHVC_LIGHT_SPOT (1), NSHVC_LIGHT_AREA (2) */
    float r, g, b;
    float core_r, core_g, core_b;
    float radius;
    float inner_radius;
    float intensity;
    float falloff;
    float flicker_amt;
    float core_intensity;
    float dir_angle;        /* SPOT/AREA emit direction in degrees (0=+X, 90=+Y down, 180=-X, 270=-Y) */
    float cone_deg;         /* SPOT/AREA half-angle spread in degrees (10..85) */
    float width;            /* AREA aperture width in picture dots (4..120) */
    bool floor_up;          /* NSHVC_PLIGHT_FLOOR_UP: floor-level up-lighting on sprites */
    bool sigil_glow;        /* NSHVC_PLIGHT_SIGIL_GLOW: LED-style emissive floor rune glow */
    bool bg_only;           /* NSHVC_PLIGHT_BG_ONLY: illuminates floor/BG only, keeping silhouettes sharp */
    float shaft_strength;   /* 0..1 volumetric god-ray light shaft strength (SPOT/AREA) */
    float shaft_contrast;   /* 0..1 darker shadow-streak depth inside the shaft (default 0.72) */
    float shaft_streaks;    /* 2..10 fluted ray/streak count for slot 0 (default 4.0) */
    char shaft_profile[24]; /* "" or "fluted" = slot 0 procedural; else id in shaft_profiles.toml */
    char shaft_secondary[24]; /* optional secondary profile id for dual_sway/overlay_drift */
    int shaft_motion;       /* LIGHT_SHAFT_MOTION_AUTO (-1) or NSHVC_SHAFT_MOTION_* (0..3) */
    float shaft_blur;       /* 0..1 distance-driven penumbra softening rate along beam travel */
    float shaft_gobo;       /* 0..1 floor & sprite gobo projection coupling strength */
    float shaft_uv_scale;   /* 0.25..4.0 horizontal profile UV scale (default 1.0) */
    float shaft_uv_offset;  /* 0..1 horizontal profile UV offset */
    bool shaft_mirror;      /* true: horizontally mirror 1D profile UV */
    char gobo_profile[24];  /* "" or "none" = slot 0 / 1D fallback; else [gobo.<id>] in shaft_profiles.toml */
    float gobo_start;       /* 0..0.98 normalized start distance along beam for 2D gobo */
    float gobo_end;         /* 0..1.0 normalized end distance along beam for 2D gobo */
    float gobo_width;       /* 0.25..4.0 horizontal landing width scale (default 1.0) */
    float gobo_angle;       /* -90..90 deg projection angle offset relative to dir_angle */
    float gobo_offset_x;    /* -128..128 dots lateral shift of projected gobo patch */
    int gobo_capture_source;/* LIGHT_GOBO_CAP_* (defaults to BG when rect w,h > 0) */
    float gobo_capture_x;   /* world-dot rect X for live BG/sprite gobo capture */
    float gobo_capture_y;   /* world-dot rect Y */
    float gobo_capture_w;   /* world-dot rect width (<= 0 disables capture) */
    float gobo_capture_h;   /* world-dot rect height (<= 0 disables capture) */
    float gobo_capture_threshold; /* 0..0.90 dark occluder cutoff (default 0.22) */
    bool has_particles;     /* true: auto-spawn beam-aligned atmospheric particles for this source */
    int particle_kind;      /* PARTICLE_DUST, PARTICLE_GLIMMER, PARTICLE_EMBERS, etc. */
    float particle_rate;    /* attached particle spawn rate per second (0.3..15.0, calm default 2.4) */
    float particle_alpha;   /* attached particle peak opacity (0.1..1.0) */
    float particle_swirl;   /* 0..2.5 soft turbulent circling/floating speed (default 1.0) */
    float particle_pulse;   /* 0..1.0 pop-in / pop-out visibility modulation depth (default 0.75) */
} LightSourceTuning;

/* World-space placed point light belonging to a scene. */
typedef struct PlacedLight {
    char source_name[20];
    float wx, wy;
    float radius_scale;
    float intensity_scale;
    float phase;
    float fade_scroll_y0;   /* if > fade_scroll_y1: fades 0 at y0 -> 1 at y1; equal means always 1 */
    float fade_scroll_y1;
    bool casts_shadows;
    bool jitter;
    char only_when[32];     /* optional state condition: "", "state_id", or "!state_id" */
    bool has_angle;         /* true: override source dir_angle for this placed light (keeps live [P] preset) */
    float dir_angle;        /* per-placed-light SPOT/AREA emit direction in degrees when has_angle is true */
    bool has_shaft_mirror;  /* true: override source shaft_mirror for this placed light */
    bool shaft_mirror;
    bool has_shaft_offset;  /* true: override source shaft_uv_offset for this placed light */
    float shaft_uv_offset;
    bool has_gobo_capture;  /* true: override source gobo_capture_rect for this placed light */
    float gobo_capture_x;
    float gobo_capture_y;
    float gobo_capture_w;
    float gobo_capture_h;
    bool has_gobo_angle;    /* true: override source gobo_angle for this placed light */
    float gobo_angle;
    bool has_gobo_offset;   /* true: override source gobo_offset_x for this placed light */
    float gobo_offset_x;
} PlacedLight;

/* Dynamic tile-detected light rule (automatically illuminates matching live map tiles). */
typedef struct TileLightRule {
    char source_name[20];
    u8 layer;               /* 0=LAYER_1, 1=LAYER_2, 2=LAYER_3 */
    u16 tile_id;
    float offset_x, offset_y;
    float scale;
    u8 min_row;
    bool casts_shadows;
    char only_when[32];     /* optional state condition: "", "state_id", or "!state_id" */
} TileLightRule;

/* Conditional scene state ([[states]]): triggers on map tiles, story flags, or camera scroll,
   smoothly blending mood overrides and gating lights via only_when. */
typedef struct LightingState {
    char id[32];
    char label[24];
    char preset_id[32];
    float transition;       /* crossfade duration in seconds (0.0 = instant, up to 10.0) */

    /* Composable triggers (all enabled triggers must match) */
    bool has_when_tile;
    u8 tile_layer;          /* 0=LAYER_1, 1=LAYER_2, 2=LAYER_3 */
    u16 tile_id;
    u8 tile_min_row;
    int8_t tile_col;        /* -1 = any visible column on screen, else exact map column 0..63 */
    int8_t tile_row;        /* -1 = any visible row on screen, else exact map row 0..63 */
    bool tile_absent;       /* true = triggers when matching tile is NOT visible */

    bool has_when_flag;
    u16 flag_addr;          /* index into game.story[0..511] */
    u8 flag_mask;           /* bitmask (default 0xFF) */
    bool has_flag_equals;
    u8 flag_equals;         /* exact masked value when has_flag_equals is true */
    bool flag_clear;        /* true = triggers when (story[addr] & mask) == 0 */
    bool has_flag_min;
    u8 flag_min;            /* minimum threshold: (story[addr] & mask) >= flag_min */
    bool has_flag_max;
    u8 flag_max;            /* maximum threshold: (story[addr] & mask) <= flag_max */

    bool has_when_scroll_x;
    float scroll_x_min, scroll_x_max;
    bool has_when_scroll_y;
    float scroll_y_min, scroll_y_max;

    /* Partial mood overrides (applied according to mood_mask) */
    u32 mood_mask;
    float ambient_r, ambient_g, ambient_b;
    float dir_r, dir_g, dir_b;
    float dir_intensity;
    float dir_angle;
    float dir_shadow_scale;
    float warmth_lift;
    int shadow_style;
    float shadow_opacity;
    float shadow_length;
    float shadow_softness;
    float rim_strength;
    float body_shade;
    float contact_ao;
    float cloud_shadow;
    float water_shimmer;
    float canopy_dapple;
} LightingState;

/* World-space 2D wall segment that masks/occludes local lights & shafts ([[blockers]]). */
typedef struct LightBlocker {
    char name[20];
    float x0, y0;           /* world-space segment start (dots) */
    float x1, y1;           /* world-space segment end (dots) */
    float opacity;          /* 0.0 .. 1.0 shadow opacity (default 1.0) */
    float softness;         /* 0.5 .. 32.0 penumbra softness in dots (default 6.0) */
    char only_when[32];     /* optional state condition: "", "state_id", or "!state_id" */
} LightBlocker;

/* World-space prop/tree/pillar/landmark shadow caster belonging to a scene. */
typedef struct PropShadow {
    float wx, wy;
    float rx, ry;
    float height;
    float opacity_scale;
    char only_when[32];     /* optional state condition: "", "state_id", or "!state_id" */
} PropShadow;

/* World-space atmospheric 2D particle emitter belonging to a scene ([[particles]]). */
typedef struct ParticleEmitter {
    int kind;               /* PARTICLE_EMBERS..PARTICLE_DUST */
    float wx, wy;           /* world-space spawn center (dots) */
    float spread_x, spread_y; /* half-width & half-height of spawn box (dots) */
    float r, g, b;          /* base colour tint */
    float rate;             /* particles spawned per second */
    float size;             /* base radius in picture dots */
    float speed;            /* velocity multiplier */
    float life;             /* mean lifetime in seconds */
    float alpha;            /* peak opacity / brightness */
    float fade_scroll_y0;   /* if > fade_scroll_y1: fades 0 at y0 -> 1 at y1 */
    float fade_scroll_y1;
    char only_when[32];     /* optional state condition: "", "state_id", or "!state_id" */
    int z_layer;            /* PARTICLE_Z_AUTO..PARTICLE_Z_FRONT */
    float ceiling;          /* hard vertical rise ceiling above wy in dots (0 = default) */
    float excl_x, excl_y;   /* circular no-fly exclusion center (world dots) */
    float excl_r;           /* circular exclusion radius in dots (0 = disabled / archetype default) */
} ParticleEmitter;

/* Reusable light source preset grouped by era (lighting/light_presets.toml). */
typedef struct LightTemplate {
    char id[32];
    char era[16];           /* "common", "1000ad", "600ad", "2300ad", "65mbc", "12000bc", "eot" */
    int era_index;          /* LIGHT_ERA_* */
    LightSourceTuning tuning;
    bool casts_shadows;
    bool jitter;
} LightTemplate;

/* Reusable mood preset (lighting/presets.toml). */
typedef struct LightingPreset {
    char id[32];
    char label[24];
    bool indoor;
    float ambient_r, ambient_g, ambient_b;
    float dir_r, dir_g, dir_b;
    float dir_intensity;
    float dir_angle;
    float dir_shadow_scale;
    float warmth_lift;
    int shadow_style;
    float shadow_opacity;
    float shadow_length;
    float shadow_softness;
    float rim_strength;
    float body_shade;
    float contact_ao;
    float canopy_dapple;
} LightingPreset;

/* Complete live lighting configuration for a scene (place 0x000..0x1FF). */
typedef struct LightingScene {
    u16 place;
    char name[40];
    char preset_id[32];
    bool shadow_bg2_only;   /* true: receive shadows on BG2+Backdrop only (tuck behind BG1 canopy) */
    bool indoor;            /* true: mask pitch-black exterior room void without excluding BACKDROP */

    /* Scene mood & sprite shadow sliders */
    float ambient_r, ambient_g, ambient_b;
    float dir_r, dir_g, dir_b;
    float dir_intensity;
    float dir_angle;
    float dir_shadow_scale;
    float warmth_lift;
    int shadow_style;
    float shadow_opacity;
    float shadow_length;
    float shadow_softness;
    float rim_strength;
    float body_shade;
    float contact_ao;
    float cloud_shadow;     /* 0.0 .. 1.0 drifting soft cloud shadow density (overworld) */
    float water_shimmer;    /* 0.0 .. 1.0 subtle sunlit specular shimmer on ocean tiles (overworld) */
    float canopy_dapple;    /* 0.0 .. 1.0 world-space swaying forest canopy dapple (komorebi) */

    /* Light sources, placed world lights, tile rules, prop shadows, blockers, states & emitters */
    int source_count;
    LightSourceTuning sources[LIGHT_GROUPS_MAX];
    int light_count;
    PlacedLight lights[LIGHT_PLACED_MAX];
    int tile_rule_count;
    TileLightRule tile_rules[LIGHT_TILE_RULES_MAX];
    int prop_shadow_count;
    PropShadow prop_shadows[LIGHT_PROP_SHADOWS_MAX];
    int blocker_count;
    LightBlocker blockers[LIGHT_BLOCKERS_MAX];
    int state_count;
    LightingState states[LIGHT_STATES_MAX];
    int emitter_count;
    ParticleEmitter emitters[LIGHT_EMITTERS_MAX];
} LightingScene;

/* Startup & CLI helpers */
void lighting_config_set_dir_override(const char *path);
void lighting_config_set_editor_mode(bool on);
bool lighting_config_editor_mode(void);
const char *lighting_config_dir(void);

/* Load / hot-reload global.toml, presets.toml, and current scene TOML */
void lighting_config_init(void);
void lighting_config_reload_all(void);
/* Polls lighting/ (global.toml, presets.toml, and .toml files in scenes/) for external edits.
   Returns true when a change was detected and global/presets were hot-reloaded. */
bool lighting_config_poll_changes(void);

/* Global settings access & persistence */
LightingGlobal *lighting_config_global(void);
void lighting_config_reset_global(void);
bool lighting_config_save_global(void);

/* Curated mood presets */
int lighting_config_preset_count(void);
const LightingPreset *lighting_config_preset_at(int index);
int lighting_config_find_preset(const char *id);
void lighting_scene_apply_preset(LightingScene *scene, int preset_index);

/* Reusable era light source presets (lighting/light_presets.toml) */
int lighting_config_light_template_count(void);
const LightTemplate *lighting_config_light_template_at(int index);
int lighting_config_find_light_template(const char *id);
const char *lighting_config_era_label(int era_index);
int lighting_config_guess_era_for_place(u16 place);

/* Declarative 1D RGBA shaft occluder profiles (lighting/shaft_profiles.toml; slot 0 = fluted) */
int lighting_config_shaft_profile_count(void);
const ShaftProfileDef *lighting_config_shaft_profile_at(int slot);
int lighting_config_find_shaft_profile(const char *id);
void lighting_config_resolve_shaft(const LightSourceTuning *src,
                                   uint8_t *out_prof, uint8_t *out_sec, uint8_t *out_motion);

/* Declarative 2D RGBA projected gobos (lighting/shaft_profiles.toml; slot 0 = none) */
int lighting_config_gobo_count(void);
const GoboDef *lighting_config_gobo_at(int slot);
int lighting_config_find_gobo(const char *id);

/* Per-scene loading, factory reset, and TOML saving */
void lighting_config_load_scene(u16 place, LightingScene *out);
void lighting_config_factory_scene(u16 place, LightingScene *out);
bool lighting_config_save_scene(const LightingScene *scene);

/* Helpers: lookup source group or state index by name/id (or -1), apply preset to state,
   and manage pure-reference/detach light source template bindings */
int lighting_scene_find_source(const LightingScene *scene, const char *name);
int lighting_scene_find_state(const LightingScene *scene, const char *id);
void lighting_state_apply_preset(LightingState *state, int preset_index);
bool lighting_source_matches_template(const LightSourceTuning *src, const LightTemplate *lt);
void lighting_source_apply_template(LightSourceTuning *dst, const LightTemplate *lt, bool keep_name);
void lighting_source_detach_if_modified(LightSourceTuning *src);

#endif
