/*
 * lighting_config_internal.h: private declarations shared across the lighting config modules
 * (lighting_config.c, lighting_defaults.c, lighting_toml.c).
 */
#ifndef CT_LIGHTING_CONFIG_INTERNAL_H
#define CT_LIGHTING_CONFIG_INTERNAL_H

#include <stddef.h>

#include "lighting/lighting_config.h"

enum {
    PLACE_CRONO_KITCHEN  = 0x001,
    PLACE_CRONO_BEDROOM  = 0x002,
    PLACE_FIONA_CAMPFIRE = 0x1B4,
    PLACE_MAGUS_SANCTUM  = 0x0AC,
    PLACE_MAGUS_GATE     = 0x0A5,
    PLACE_WORLD_1000AD   = 0x1F0,
    PLACE_WORLD_600AD    = 0x1F1,
    PLACE_WORLD_2300AD   = 0x1F2,
    PLACE_WORLD_65MBC    = 0x1F3,
    PLACE_WORLD_12000BC  = 0x1F4,
    PLACE_WORLD_ZEAL     = 0x1F5,
    PLACE_WORLD_FALL     = 0x1F6,
    PLACE_WORLD_1999AD   = 0x1F7
};

/* Runtime lighting config registry shared across lighting_config.c, lighting_defaults.c, and lighting_toml.c. */
typedef struct LightingConfigStore {
    char resolved_dir[1024];
    LightingGlobal live_global;
    int preset_count;
    LightingPreset presets[LIGHT_PRESETS_MAX];
    int light_template_count;
    LightTemplate light_templates[LIGHT_TEMPLATES_MAX];
    int shaft_profile_count;
    ShaftProfileDef shaft_profiles[LIGHT_SHAFT_PROFILES_MAX];
    int gobo_count;
    GoboDef gobos[LIGHT_GOBOS_MAX];
} LightingConfigStore;

extern LightingConfigStore lc_store;

/* Guardrail clamping, string, and sanitizer helpers (lighting_config.c) */
float lc_clampf_safe(float v, float lo, float hi, float fallback);
void lc_copy_str(char *dst, size_t cap, const char *src);
bool lc_str_ieq(const char *a, const char *b);
int lc_parse_era_index(const char *s);
void lc_sanitize_global(LightingGlobal *g);
void lc_sanitize_preset(LightingPreset *p);
void lc_sanitize_source(LightSourceTuning *s);
void lc_sanitize_light_template(LightTemplate *lt);
void lc_sanitize_shaft_profile(ShaftProfileDef *p);
void lc_upload_shaft_profiles(void);
void lc_sanitize_gobo(GoboDef *g);
void lc_upload_gobos(void);
void lc_sanitize_state(LightingState *st, int index);
void lc_sanitize_scene(LightingScene *sc);

/* Filesystem & directory watcher helpers (lighting_config.c) */
bool lc_has_dir_override(void);
void lc_ensure_dirs(void);
bool lc_find_scene_file(u16 place, char *out_path, size_t cap);
void lc_refresh_watch_sig(void);

/* Built-in immutable factory defaults (lighting_defaults.c) */
const LightingGlobal *lc_factory_global(void);
const LightingPreset *lc_factory_presets(int *out_count);
const LightTemplate *lc_factory_light_templates(int *out_count);
const ShaftProfileDef *lc_factory_shaft_profiles(int *out_count);

/* TOML loaders for global, mood preset, shaft profile, and era light catalogs (lighting_toml.c) */
void lc_load_global_toml(void);
void lc_load_presets_toml(void);
void lc_load_shaft_profiles_toml(void);
void lc_load_light_presets_toml(void);

#endif
