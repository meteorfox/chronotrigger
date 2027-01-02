/*
 * lighting_toml.c: lightweight guardrailed TOML parser and serializer for global,
 * mood preset, era light template, and per-scene lighting configs.
 */
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <nshvc/nshvc.h>

#include "lighting/lighting_config_internal.h"

/* ---- Cross-Platform TOML Reader (Disk Priority + Bundled Asset Fallback) ---- */

typedef struct {
    FILE *fp;
    char *mem;
    size_t len;
    size_t pos;
} TomlReader;

static bool toml_reader_open(TomlReader *r, const char *disk_path, const char *asset_rel)
{
    memset(r, 0, sizeof *r);
    if (disk_path != NULL && disk_path[0] != '\0') {
        r->fp = fopen(disk_path, "r");
        if (r->fp != NULL) {
            return true;
        }
    }
    if (asset_rel != NULL && asset_rel[0] != '\0' && !lc_has_dir_override()) {
        nshvc_asset a = nshvc_asset_open(asset_rel);
        if (a.id != 0) {
            size_t cap = 4096;
            char *buf = (char *)malloc(cap);
            if (buf != NULL) {
                size_t len = 0;
                for (;;) {
                    if (len + 1024 >= cap) {
                        size_t ncap = cap * 2;
                        if (ncap > 512 * 1024) {
                            break;
                        }
                        char *nb = (char *)realloc(buf, ncap);
                        if (nb == NULL) {
                            free(buf);
                            buf = NULL;
                            break;
                        }
                        buf = nb;
                        cap = ncap;
                    }
                    uint32_t got = nshvc_asset_read(a, buf + len, (uint32_t)(cap - len - 1));
                    if (got == 0) {
                        break;
                    }
                    len += got;
                }
                if (buf != NULL) {
                    buf[len] = '\0';
                    r->mem = buf;
                    r->len = len;
                }
            }
            nshvc_asset_close(a);
            if (r->mem != NULL) {
                return true;
            }
        }
    }
    return false;
}

static char *toml_reader_gets(TomlReader *r, char *out, int cap)
{
    if (r->fp != NULL) {
        return fgets(out, cap, r->fp);
    }
    if (r->mem == NULL || r->pos >= r->len || cap <= 1) {
        return NULL;
    }
    int i = 0;
    while (r->pos < r->len && i < cap - 1) {
        char c = r->mem[r->pos++];
        out[i++] = c;
        if (c == '\n') {
            break;
        }
    }
    out[i] = '\0';
    return out;
}

static void toml_reader_close(TomlReader *r)
{
    if (r->fp != NULL) {
        fclose(r->fp);
    }
    if (r->mem != NULL) {
        free(r->mem);
    }
    memset(r, 0, sizeof *r);
}

/* ---- TOML Lexical & Value Parsers ---- */

/* Strips leading UTF-8 BOM (common on Windows editors) if present. */
static char *skip_bom(char *s)
{
    if ((unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) {
        return s + 3;
    }
    return s;
}

static char *trim_ws(char *s)
{
    while (*s && isspace((unsigned char)*s)) s++;
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) {
        s[--len] = '\0';
    }
    return s;
}

/* Strips # comments that are outside double quotes. */
static void strip_comment(char *s)
{
    const char *start = s;
    bool in_str = false;
    for (; *s; s++) {
        if (*s == '"' && (s == start || s[-1] != '\\')) {
            in_str = !in_str;
        } else if (*s == '#' && !in_str) {
            *s = '\0';
            return;
        }
    }
}

static bool parse_string(const char *val, char *out, size_t cap)
{
    while (*val && isspace((unsigned char)*val)) val++;
    if (*val != '"') {
        lc_copy_str(out, cap, val);
        return out[0] != '\0';
    }
    val++;
    size_t n = 0;
    while (*val && *val != '"') {
        if (*val == '\\' && val[1] != '\0') {
            val++;
        }
        if (n + 1 < cap) {
            out[n++] = *val;
        }
        val++;
    }
    out[n] = '\0';
    return true;
}

static bool parse_float(const char *val, float *out)
{
    char *end = NULL;
    float v = strtof(val, &end);
    if (end == val || !isfinite(v)) {
        return false;
    }
    *out = v;
    return true;
}

static bool parse_int(const char *val, int *out)
{
    char *end = NULL;
    errno = 0;
    long v = strtol(val, &end, 0);
    if (end == val || errno == ERANGE || v < -1000000L || v > 1000000L) {
        return false;
    }
    *out = (int)v;
    return true;
}

static bool parse_bool(const char *val, bool *out)
{
    if (lc_str_ieq(val, "true") || strcmp(val, "1") == 0) {
        *out = true;
        return true;
    }
    if (lc_str_ieq(val, "false") || strcmp(val, "0") == 0) {
        *out = false;
        return true;
    }
    return false;
}

static int parse_float_array(const char *val, float *out, int max_n)
{
    const char *p = strchr(val, '[');
    if (p == NULL) {
        return 0;
    }
    p++;
    int count = 0;
    while (*p && *p != ']' && count < max_n) {
        while (*p && (isspace((unsigned char)*p) || *p == ',')) p++;
        if (*p == ']' || *p == '\0') break;
        char *end = NULL;
        float v = strtof(p, &end);
        if (end == p || !isfinite(v)) break;
        out[count++] = v;
        p = end;
    }
    return count;
}

/* Extracts the raw value string for a key inside a TOML inline table `{ k = v, ... }`. */
static bool parse_inline_table_kv(const char *table_str, const char *key, char *out, size_t cap)
{
    const char *lb = strchr(table_str, '{');
    if (lb == NULL) {
        return false;
    }
    const char *rb = strchr(lb + 1, '}');
    if (rb == NULL) {
        return false;
    }
    const char *p = lb + 1;
    while (p < rb) {
        while (p < rb && (isspace((unsigned char)*p) || *p == ',')) p++;
        if (p >= rb) break;
        const char *kstart = p;
        while (p < rb && *p != '=' && *p != ',') p++;
        if (p >= rb || *p != '=') {
            while (p < rb && *p != ',') p++;
            continue;
        }
        const char *kend = p;
        while (kend > kstart && isspace((unsigned char)kend[-1])) kend--;
        p++; /* skip '=' */
        while (p < rb && isspace((unsigned char)*p)) p++;
        const char *vstart = p;
        bool in_str = false;
        while (p < rb && (in_str || *p != ',')) {
            if (*p == '"' && (p == vstart || p[-1] != '\\')) {
                in_str = !in_str;
            }
            p++;
        }
        const char *vend = p;
        while (vend > vstart && isspace((unsigned char)vend[-1])) vend--;

        size_t klen = (size_t)(kend - kstart);
        if (strlen(key) == klen) {
            bool eq = true;
            for (size_t i = 0; i < klen; i++) {
                if (tolower((unsigned char)kstart[i]) != tolower((unsigned char)key[i])) {
                    eq = false;
                    break;
                }
            }
            if (eq) {
                size_t vlen = (size_t)(vend - vstart);
                if (vlen >= cap) vlen = cap - 1;
                memcpy(out, vstart, vlen);
                out[vlen] = '\0';
                return true;
            }
        }
    }
    return false;
}

static int parse_shadow_style(const char *val, int fallback)
{
    char buf[32];
    if (!parse_string(val, buf, sizeof buf)) {
        return fallback;
    }
    if (lc_str_ieq(buf, "oval")) return NSHVC_SHADOW_OVAL;
    if (lc_str_ieq(buf, "sprite")) return NSHVC_SHADOW_SPRITE;
    return fallback;
}

static int parse_shaft_motion(const char *val, int fallback)
{
    char buf[32];
    if (!parse_string(val, buf, sizeof buf)) {
        return fallback;
    }
    if (lc_str_ieq(buf, "auto")) return LIGHT_SHAFT_MOTION_AUTO;
    if (lc_str_ieq(buf, "none") || lc_str_ieq(buf, "static")) return NSHVC_SHAFT_MOTION_NONE;
    if (lc_str_ieq(buf, "dual_sway") || lc_str_ieq(buf, "sway") || lc_str_ieq(buf, "canopy_sway")) {
        return NSHVC_SHAFT_MOTION_DUAL_SWAY;
    }
    if (lc_str_ieq(buf, "overlay_drift") || lc_str_ieq(buf, "drift") || lc_str_ieq(buf, "window_foliage")) {
        return NSHVC_SHAFT_MOTION_OVERLAY_DRIFT;
    }
    if (lc_str_ieq(buf, "swell") || lc_str_ieq(buf, "cloud_swell")) return NSHVC_SHAFT_MOTION_SWELL;
    return fallback;
}

static const char *shaft_motion_name(int motion)
{
    switch (motion) {
    case NSHVC_SHAFT_MOTION_NONE:          return "static";
    case NSHVC_SHAFT_MOTION_DUAL_SWAY:     return "dual_sway";
    case NSHVC_SHAFT_MOTION_OVERLAY_DRIFT: return "overlay_drift";
    case NSHVC_SHAFT_MOTION_SWELL:         return "swell";
    default:                               return "auto";
    }
}

static int parse_light_shape(const char *val, int fallback)
{
    char buf[32];
    if (!parse_string(val, buf, sizeof buf)) {
        return fallback;
    }
    if (lc_str_ieq(buf, "point") || lc_str_ieq(buf, "radial") || lc_str_ieq(buf, "bulb")) {
        return NSHVC_LIGHT_POINT;
    }
    if (lc_str_ieq(buf, "spot") || lc_str_ieq(buf, "cone") || lc_str_ieq(buf, "directional")) {
        return NSHVC_LIGHT_SPOT;
    }
    if (lc_str_ieq(buf, "area") || lc_str_ieq(buf, "window") || lc_str_ieq(buf, "panel")) {
        return NSHVC_LIGHT_AREA;
    }
    return fallback;
}

static const char *light_shape_name(int shape)
{
    if (shape == NSHVC_LIGHT_SPOT) return "spot";
    if (shape == NSHVC_LIGHT_AREA) return "area";
    return "point";
}

static int parse_particle_kind(const char *val, int fallback)
{
    char buf[32];
    if (!parse_string(val, buf, sizeof buf)) {
        return fallback;
    }
    if (lc_str_ieq(buf, "embers") || lc_str_ieq(buf, "ember")) return PARTICLE_EMBERS;
    if (lc_str_ieq(buf, "fireflies") || lc_str_ieq(buf, "firefly")) return PARTICLE_FIREFLIES;
    if (lc_str_ieq(buf, "spores") || lc_str_ieq(buf, "spore")) return PARTICLE_SPORES;
    if (lc_str_ieq(buf, "sparks") || lc_str_ieq(buf, "spark")) return PARTICLE_SPARKS;
    if (lc_str_ieq(buf, "dust") || lc_str_ieq(buf, "motes")) return PARTICLE_DUST;
    if (lc_str_ieq(buf, "canopy_motes") || lc_str_ieq(buf, "canopy")) return PARTICLE_CANOPY;
    if (lc_str_ieq(buf, "blue_brazier") || lc_str_ieq(buf, "brazier")) return PARTICLE_BRAZIER;
    if (lc_str_ieq(buf, "black_wind")) return PARTICLE_BLACK_WIND;
    if (lc_str_ieq(buf, "mana_siphon")) return PARTICLE_MANA_SIPHON;
    if (lc_str_ieq(buf, "altar_static")) return PARTICLE_ALTAR_STATIC;
    if (lc_str_ieq(buf, "time_gate")) return PARTICLE_TIME_GATE;
    if (lc_str_ieq(buf, "fair_motes") || lc_str_ieq(buf, "era_fair")) return PARTICLE_ERA_FAIR;
    if (lc_str_ieq(buf, "woods_mist") || lc_str_ieq(buf, "era_woods")) return PARTICLE_ERA_WOODS;
    if (lc_str_ieq(buf, "future_grit") || lc_str_ieq(buf, "era_future")) return PARTICLE_ERA_FUTURE;
    if (lc_str_ieq(buf, "zeal_updraft") || lc_str_ieq(buf, "era_zeal")) return PARTICLE_ERA_ZEAL;
    if (lc_str_ieq(buf, "volcanic_ash") || lc_str_ieq(buf, "era_volcanic")) return PARTICLE_ERA_VOLCANIC;
    if (lc_str_ieq(buf, "glimmer") || lc_str_ieq(buf, "glimmers")) return PARTICLE_GLIMMER;
    if (lc_str_ieq(buf, "snow_flurries") || lc_str_ieq(buf, "era_snow") || lc_str_ieq(buf, "snow")) return PARTICLE_ERA_SNOW;
    return fallback;
}

static const char *particle_kind_name(int kind)
{
    switch (kind) {
    case PARTICLE_FIREFLIES:    return "fireflies";
    case PARTICLE_SPORES:       return "spores";
    case PARTICLE_SPARKS:       return "sparks";
    case PARTICLE_DUST:         return "dust";
    case PARTICLE_CANOPY:       return "canopy_motes";
    case PARTICLE_BRAZIER:      return "blue_brazier";
    case PARTICLE_BLACK_WIND:   return "black_wind";
    case PARTICLE_MANA_SIPHON:  return "mana_siphon";
    case PARTICLE_ALTAR_STATIC: return "altar_static";
    case PARTICLE_TIME_GATE:    return "time_gate";
    case PARTICLE_ERA_FAIR:     return "fair_motes";
    case PARTICLE_ERA_WOODS:    return "woods_mist";
    case PARTICLE_ERA_FUTURE:   return "future_grit";
    case PARTICLE_ERA_ZEAL:     return "zeal_updraft";
    case PARTICLE_ERA_VOLCANIC: return "volcanic_ash";
    case PARTICLE_GLIMMER:      return "glimmer";
    case PARTICLE_ERA_SNOW:     return "snow_flurries";
    default:                    return "embers";
    }
}

static void apply_particle_kind_defaults(ParticleEmitter *em, int kind)
{
    em->kind = kind;
    switch (kind) {
    case PARTICLE_FIREFLIES:
        em->r = 0.620f; em->g = 0.769f; em->b = 0.420f; /* #9EC46B */
        em->rate = 4.0f; em->size = 1.0f; em->speed = 1.0f; em->life = 8.0f; em->alpha = 1.0f;
        break;
    case PARTICLE_SPORES:
        em->r = 0.52f; em->g = 0.78f; em->b = 1.00f;
        em->rate = 6.0f; em->size = 1.0f; em->speed = 1.0f; em->life = 4.6f; em->alpha = 0.80f;
        break;
    case PARTICLE_SPARKS:
        em->r = 0.50f; em->g = 0.82f; em->b = 1.00f;
        em->rate = 10.0f; em->size = 1.5f; em->speed = 1.0f; em->life = 1.3f; em->alpha = 0.88f;
        break;
    case PARTICLE_DUST:
        em->r = 1.00f; em->g = 0.94f; em->b = 0.76f;
        em->rate = 4.5f; em->size = 1.0f; em->speed = 1.0f; em->life = 4.2f; em->alpha = 0.85f;
        break;
    case PARTICLE_GLIMMER:
        em->r = 0.88f; em->g = 0.96f; em->b = 1.00f;
        em->rate = 3.5f; em->size = 1.0f; em->speed = 1.0f; em->life = 1.2f; em->alpha = 0.95f;
        break;
    case PARTICLE_CANOPY:
        em->r = 0.169f; em->g = 0.231f; em->b = 0.361f; /* #2B3B5C */
        em->rate = 5.0f; em->size = 1.0f; em->speed = 1.0f; em->life = 7.5f; em->alpha = 1.0f;
        break;
    case PARTICLE_BRAZIER:
        em->r = 0.549f; em->g = 0.910f; em->b = 1.000f; /* #8CE8FF */
        em->rate = 8.0f; em->size = 1.0f; em->speed = 1.0f; em->life = 0.75f; em->alpha = 1.0f;
        break;
    case PARTICLE_BLACK_WIND:
        em->r = 0.290f; em->g = 0.243f; em->b = 0.431f; /* #4A3E6E */
        em->rate = 5.0f; em->size = 1.0f; em->speed = 1.0f; em->life = 0.45f; em->alpha = 1.0f;
        break;
    case PARTICLE_MANA_SIPHON:
        em->r = 0.557f; em->g = 0.329f; em->b = 0.910f; /* #8E54E8 */
        em->rate = 7.0f; em->size = 1.0f; em->speed = 1.0f; em->life = 0.85f; em->alpha = 1.0f;
        break;
    case PARTICLE_ALTAR_STATIC:
        em->r = 0.847f; em->g = 0.376f; em->b = 1.000f; /* #D860FF */
        em->rate = 2.0f; em->size = 2.0f; em->speed = 1.0f; em->life = 0.07f; em->alpha = 1.0f;
        break;
    case PARTICLE_TIME_GATE:
        em->r = 0.290f; em->g = 0.808f; em->b = 1.000f; /* #4ACEFF */
        em->rate = 7.0f; em->size = 1.0f; em->speed = 1.0f; em->life = 0.85f; em->alpha = 1.0f;
        break;
    case PARTICLE_ERA_FAIR:
        em->r = 1.000f; em->g = 0.965f; em->b = 0.800f; /* #FFF6CC */
        em->rate = 6.0f; em->size = 1.0f; em->speed = 1.0f; em->life = 3.6f; em->alpha = 0.85f;
        break;
    case PARTICLE_ERA_WOODS:
        em->r = 0.659f; em->g = 0.784f; em->b = 0.910f; /* #A8C8E8 */
        em->rate = 6.0f; em->size = 1.0f; em->speed = 1.0f; em->life = 3.2f; em->alpha = 0.80f;
        break;
    case PARTICLE_ERA_FUTURE:
        em->r = 0.518f; em->g = 0.471f; em->b = 0.424f; /* #84786C */
        em->rate = 7.0f; em->size = 1.0f; em->speed = 1.0f; em->life = 2.0f; em->alpha = 0.85f;
        break;
    case PARTICLE_ERA_ZEAL:
        em->r = 0.722f; em->g = 0.894f; em->b = 1.000f; /* #B8E4FF */
        em->rate = 7.0f; em->size = 1.0f; em->speed = 1.0f; em->life = 3.4f; em->alpha = 0.90f;
        break;
    case PARTICLE_ERA_VOLCANIC:
        em->r = 0.612f; em->g = 0.557f; em->b = 0.494f; /* #9C8E7E */
        em->rate = 7.0f; em->size = 1.0f; em->speed = 1.0f; em->life = 3.2f; em->alpha = 0.85f;
        break;
    case PARTICLE_ERA_SNOW:
        em->r = 0.860f; em->g = 0.930f; em->b = 1.000f; /* #DBEDFF */
        em->rate = 7.0f; em->size = 1.0f; em->speed = 1.0f; em->life = 3.6f; em->alpha = 0.90f;
        break;
    default: /* PARTICLE_EMBERS */
        em->r = 1.000f; em->g = 0.647f; em->b = 0.255f; /* #FFA541 */
        em->rate = 5.0f; em->size = 1.0f; em->speed = 1.0f; em->life = 1.15f; em->alpha = 1.0f;
        break;
    }
}

/* ---- Load global.toml ---- */

void lc_load_global_toml(void)
{
    lc_store.live_global = *lc_factory_global();
    char path[1100];
    snprintf(path, sizeof path, "%s/global.toml", lc_store.resolved_dir);
    TomlReader tr;
    if (!toml_reader_open(&tr, path, "lighting/global.toml")) {
        return;
    }

    char line[512];
    bool in_global = true;
    bool first_line = true;
    while (toml_reader_gets(&tr, line, sizeof line) != NULL) {
        char *p = first_line ? skip_bom(line) : line;
        first_line = false;
        strip_comment(p);
        char *s = trim_ws(p);
        if (*s == '\0') continue;
        if (*s == '[') {
            in_global = lc_str_ieq(s, "[global]");
            continue;
        }
        if (!in_global) continue;
        char *eq = strchr(s, '=');
        if (eq == NULL) continue;
        *eq = '\0';
        char *k = trim_ws(s);
        char *v = trim_ws(eq + 1);
        float fv;
        if (lc_str_ieq(k, "schema_version")) {
            parse_string(v, lc_store.live_global.schema_version, sizeof lc_store.live_global.schema_version);
        } else if (lc_str_ieq(k, "shadow_style")) {
            lc_store.live_global.shadow_style = parse_shadow_style(v, lc_store.live_global.shadow_style);
        } else if (lc_str_ieq(k, "shadow_strength") && parse_float(v, &fv)) {
            lc_store.live_global.shadow_strength = fv;
        } else if (lc_str_ieq(k, "rim_scale") && parse_float(v, &fv)) {
            lc_store.live_global.rim_scale = fv;
        } else if (lc_str_ieq(k, "light_scale") && parse_float(v, &fv)) {
            lc_store.live_global.light_scale = fv;
        } else if (lc_str_ieq(k, "ambient_lift") && parse_float(v, &fv)) {
            lc_store.live_global.ambient_lift = fv;
        } else if (lc_str_ieq(k, "default_preset")) {
            parse_string(v, lc_store.live_global.default_preset, sizeof lc_store.live_global.default_preset);
        }
    }
    toml_reader_close(&tr);
    lc_sanitize_global(&lc_store.live_global);
}

/* ---- Load presets.toml ---- */

static void load_factory_presets(void)
{
    int count = 0;
    const LightingPreset *src = lc_factory_presets(&count);
    if (count > LIGHT_PRESETS_MAX) {
        count = LIGHT_PRESETS_MAX;
    }
    lc_store.preset_count = count;
    for (int i = 0; i < count; i++) {
        lc_store.presets[i] = src[i];
        lc_sanitize_preset(&lc_store.presets[i]);
    }
}

static void apply_preset_kv(LightingPreset *p, const char *k, const char *v)
{
    float arr[3], fv;
    if (lc_str_ieq(k, "label")) {
        parse_string(v, p->label, sizeof p->label);
    } else if (lc_str_ieq(k, "ambient") && parse_float_array(v, arr, 3) == 3) {
        p->ambient_r = arr[0]; p->ambient_g = arr[1]; p->ambient_b = arr[2];
    } else if (lc_str_ieq(k, "dir_color") && parse_float_array(v, arr, 3) == 3) {
        p->dir_r = arr[0]; p->dir_g = arr[1]; p->dir_b = arr[2];
    } else if (lc_str_ieq(k, "dir_intensity") && parse_float(v, &fv)) {
        p->dir_intensity = fv;
    } else if (lc_str_ieq(k, "dir_angle") && parse_float(v, &fv)) {
        p->dir_angle = fv;
    } else if (lc_str_ieq(k, "dir_shadow_scale") && parse_float(v, &fv)) {
        p->dir_shadow_scale = fv;
    } else if (lc_str_ieq(k, "warmth_lift") && parse_float(v, &fv)) {
        p->warmth_lift = fv;
    } else if (lc_str_ieq(k, "shadow_style")) {
        p->shadow_style = parse_shadow_style(v, p->shadow_style);
    } else if (lc_str_ieq(k, "shadow_opacity") && parse_float(v, &fv)) {
        p->shadow_opacity = fv;
    } else if (lc_str_ieq(k, "shadow_length") && parse_float(v, &fv)) {
        p->shadow_length = fv;
    } else if (lc_str_ieq(k, "shadow_softness") && parse_float(v, &fv)) {
        p->shadow_softness = fv;
    } else if (lc_str_ieq(k, "rim_strength") && parse_float(v, &fv)) {
        p->rim_strength = fv;
    } else if (lc_str_ieq(k, "body_shade") && parse_float(v, &fv)) {
        p->body_shade = fv;
    } else if (lc_str_ieq(k, "contact_ao") && parse_float(v, &fv)) {
        p->contact_ao = fv;
    } else if (lc_str_ieq(k, "indoor")) {
        bool bv = false;
        if (parse_bool(v, &bv)) {
            p->indoor = bv;
        }
    } else if (lc_str_ieq(k, "canopy_dapple") && parse_float(v, &fv)) {
        p->canopy_dapple = fv;
    }
}

void lc_load_presets_toml(void)
{
    load_factory_presets();
    char path[1100];
    snprintf(path, sizeof path, "%s/presets.toml", lc_store.resolved_dir);
    TomlReader tr;
    if (!toml_reader_open(&tr, path, "lighting/presets.toml")) {
        return;
    }

    const LightingPreset *base = lc_factory_presets(NULL);
    char line[512];
    LightingPreset *cur = NULL;
    bool first_line = true;
    while (toml_reader_gets(&tr, line, sizeof line) != NULL) {
        char *p = first_line ? skip_bom(line) : line;
        first_line = false;
        strip_comment(p);
        char *s = trim_ws(p);
        if (*s == '\0') continue;
        if (*s == '[') {
            cur = NULL;
            if (strncmp(s, "[preset.", 8) == 0) {
                char *end = strchr(s + 8, ']');
                if (end != NULL) {
                    *end = '\0';
                    const char *id = s + 8;
                    int idx = lighting_config_find_preset(id);
                    if (idx >= 0) {
                        cur = &lc_store.presets[idx];
                    } else if (lc_store.preset_count < LIGHT_PRESETS_MAX) {
                        cur = &lc_store.presets[lc_store.preset_count++];
                        *cur = base[0];
                        lc_copy_str(cur->id, sizeof cur->id, id);
                        lc_copy_str(cur->label, sizeof cur->label, id);
                    }
                }
            }
            continue;
        }
        if (cur == NULL) continue;
        char *eq = strchr(s, '=');
        if (eq == NULL) continue;
        *eq = '\0';
        apply_preset_kv(cur, trim_ws(s), trim_ws(eq + 1));
    }
    toml_reader_close(&tr);
    for (int i = 0; i < lc_store.preset_count; i++) {
        lc_sanitize_preset(&lc_store.presets[i]);
    }
}

/* ---- Load shaft_profiles.toml (Declarative 1D RGBA Occluder Profiles) ---- */

static void load_factory_shaft_profiles(void)
{
    int count = 0;
    const ShaftProfileDef *src = lc_factory_shaft_profiles(&count);
    if (count > LIGHT_SHAFT_PROFILES_MAX) {
        count = LIGHT_SHAFT_PROFILES_MAX;
    }
    lc_store.shaft_profile_count = count;
    for (int i = 0; i < count; i++) {
        lc_store.shaft_profiles[i] = src[i];
        if (i > 0) {
            lc_sanitize_shaft_profile(&lc_store.shaft_profiles[i]);
        }
    }
}

static int parse_shaft_spans_text(const char *text, ShaftProfileSpan *out, int max_spans)
{
    int count = 0;
    const char *p = text;
    while (*p != '\0' && count < max_spans) {
        while (*p != '\0' && *p != '[') p++;
        if (*p == '\0') break;
        p++;
        float vals[6];
        int nv = 0;
        while (*p != '\0' && *p != ']' && nv < 6) {
            while (*p != '\0' && (isspace((unsigned char)*p) || *p == ',')) p++;
            if (*p == ']' || *p == '\0') break;
            char *end = NULL;
            float fv = strtof(p, &end);
            if (end == p) {
                p++;
                continue;
            }
            vals[nv++] = fv;
            p = end;
        }
        if (*p == ']') p++;
        if (nv >= 3) {
            ShaftProfileSpan sp;
            sp.u0 = vals[0];
            sp.u1 = vals[1];
            sp.alpha = vals[2];
            if (nv >= 6) {
                sp.r = vals[3];
                sp.g = vals[4];
                sp.b = vals[5];
            } else {
                sp.r = 1.0f;
                sp.g = 1.0f;
                sp.b = 1.0f;
            }
            out[count++] = sp;
        }
    }
    return count;
}

static void apply_shaft_profile_kv(ShaftProfileDef *sp, const char *k, const char *v)
{
    float fv;
    bool bv;
    if (lc_str_ieq(k, "label") || lc_str_ieq(k, "name")) {
        parse_string(v, sp->label, sizeof sp->label);
    } else if (lc_str_ieq(k, "wrap") && parse_bool(v, &bv)) {
        sp->wrap = bv;
    } else if (lc_str_ieq(k, "edge_softness") && parse_float(v, &fv)) {
        sp->edge_softness = fv;
    } else if (lc_str_ieq(k, "default_motion") || lc_str_ieq(k, "motion")) {
        int m = parse_shaft_motion(v, sp->default_motion);
        if (m >= NSHVC_SHAFT_MOTION_NONE && m <= NSHVC_SHAFT_MOTION_SWELL) {
            sp->default_motion = m;
        }
    } else if (lc_str_ieq(k, "default_secondary") || lc_str_ieq(k, "secondary")) {
        parse_string(v, sp->default_secondary, sizeof sp->default_secondary);
    } else if (lc_str_ieq(k, "spans")) {
        sp->span_count = parse_shaft_spans_text(v, sp->spans, LIGHT_SHAFT_SPANS_MAX);
    }
}

static void load_factory_gobos(void)
{
    memset(&lc_store.gobos[0], 0, sizeof lc_store.gobos[0]);
    lc_copy_str(lc_store.gobos[0].id, sizeof lc_store.gobos[0].id, "none");
    lc_copy_str(lc_store.gobos[0].label, sizeof lc_store.gobos[0].label, "NONE");
    lc_store.gobo_count = 1;
}

static void apply_gobo_kv(GoboDef *g, const char *k, const char *v)
{
    float fv;
    float arr[4];
    char sb[64];
    if (lc_str_ieq(k, "label") || lc_str_ieq(k, "name")) {
        parse_string(v, g->label, sizeof g->label);
    } else if (lc_str_ieq(k, "kind") || lc_str_ieq(k, "type")) {
        if (parse_string(v, sb, sizeof sb)) {
            g->kind = lc_str_ieq(sb, "mosaic") ? LIGHT_GOBO_KIND_MOSAIC : LIGHT_GOBO_KIND_GRID;
        }
    } else if (lc_str_ieq(k, "cols") && parse_float(v, &fv)) {
        g->cols = (int)lroundf(fv);
    } else if (lc_str_ieq(k, "rows") && parse_float(v, &fv)) {
        g->rows = (int)lroundf(fv);
    } else if (lc_str_ieq(k, "arch") && parse_float(v, &fv)) {
        g->arch = fv;
    } else if (lc_str_ieq(k, "mullion") && parse_float(v, &fv)) {
        g->mullion = fv;
    } else if (lc_str_ieq(k, "transom") && parse_float(v, &fv)) {
        g->transom = fv;
    } else if (lc_str_ieq(k, "border") && parse_float(v, &fv)) {
        g->border = fv;
    } else if (lc_str_ieq(k, "edge_softness") && parse_float(v, &fv)) {
        g->edge_softness = fv;
    } else if (lc_str_ieq(k, "color") && parse_float_array(v, arr, 3) == 3) {
        g->r = arr[0]; g->g = arr[1]; g->b = arr[2];
    }
}

static void add_gobo_palette_entry(GoboDef *g, const char *k, const char *v)
{
    float arr[4];
    if (k[0] == '\0' || k[1] != '\0') {
        return;
    }
    int n = parse_float_array(v, arr, 4);
    if (n != 4 && n != 3) {
        return;
    }
    float a = (n == 4) ? arr[0] : 1.0f;
    float r = (n == 4) ? arr[1] : arr[0];
    float gg = (n == 4) ? arr[2] : arr[1];
    float b = (n == 4) ? arr[3] : arr[2];
    int idx = -1;
    for (int i = 0; i < g->palette_count; i++) {
        if (g->pal_key[i] == k[0]) { idx = i; break; }
    }
    if (idx < 0 && g->palette_count < LIGHT_GOBO_PALETTE_MAX) {
        idx = g->palette_count++;
    }
    if (idx >= 0) {
        g->pal_key[idx] = k[0];
        g->pal_rgba[idx][0] = a;
        g->pal_rgba[idx][1] = r;
        g->pal_rgba[idx][2] = gg;
        g->pal_rgba[idx][3] = b;
    }
}

static int parse_gobo_rows_text(const char *text, char out[][LIGHT_GOBO_COLS_MAX + 4], int max_rows)
{
    int count = 0;
    const char *p = text;
    while (*p != '\0' && count < max_rows) {
        while (*p != '\0' && *p != '"') p++;
        if (*p == '\0') break;
        p++;
        int len = 0;
        while (*p != '\0' && *p != '"' && len < LIGHT_GOBO_COLS_MAX) {
            out[count][len++] = *p++;
        }
        out[count][len] = '\0';
        while (*p != '\0' && *p != '"') p++;
        if (*p == '"') p++;
        if (len > 0) count++;
    }
    return count;
}

void lc_load_shaft_profiles_toml(void)
{
    load_factory_shaft_profiles();
    load_factory_gobos();
    char path[1100];
    snprintf(path, sizeof path, "%s/shaft_profiles.toml", lc_store.resolved_dir);
    TomlReader tr;
    if (!toml_reader_open(&tr, path, "lighting/shaft_profiles.toml")) {
        return;
    }

    char line[512];
    char span_buf[2048];
    bool in_spans = false;
    bool in_gobo_rows = false;
    int span_depth = 0;
    ShaftProfileDef *cur = NULL;
    GoboDef *cur_gobo = NULL;
    bool in_gobo_pal = false;
    bool first_line = true;

    while (toml_reader_gets(&tr, line, sizeof line) != NULL) {
        char *p = first_line ? skip_bom(line) : line;
        first_line = false;
        strip_comment(p);
        char *s = trim_ws(p);
        if (*s == '\0') continue;

        if (in_spans && cur != NULL) {
            size_t cur_len = strlen(span_buf);
            size_t add_len = strlen(s);
            if (cur_len + add_len + 2 < sizeof span_buf) {
                span_buf[cur_len++] = ' ';
                memcpy(span_buf + cur_len, s, add_len + 1);
            }
            for (const char *c = s; *c != '\0'; c++) {
                if (*c == '[') span_depth++;
                else if (*c == ']') span_depth--;
            }
            if (span_depth <= 0) {
                in_spans = false;
                char *inner = span_buf;
                if (*inner == '[') inner++;
                size_t ilen = strlen(inner);
                if (ilen > 0 && inner[ilen - 1] == ']') inner[ilen - 1] = '\0';
                cur->span_count = parse_shaft_spans_text(inner, cur->spans, LIGHT_SHAFT_SPANS_MAX);
            }
            continue;
        }
        if (in_gobo_rows && cur_gobo != NULL) {
            size_t cur_len = strlen(span_buf);
            size_t add_len = strlen(s);
            if (cur_len + add_len + 2 < sizeof span_buf) {
                span_buf[cur_len++] = ' ';
                memcpy(span_buf + cur_len, s, add_len + 1);
            }
            if (strchr(s, ']') != NULL) {
                in_gobo_rows = false;
                cur_gobo->row_count = parse_gobo_rows_text(span_buf, cur_gobo->grid_rows, LIGHT_GOBO_ROWS_MAX);
            }
            continue;
        }

        if (*s == '[') {
            cur = NULL;
            cur_gobo = NULL;
            in_gobo_pal = false;
            if (strncmp(s, "[profile.", 9) == 0) {
                char *end = strchr(s + 9, ']');
                if (end != NULL) {
                    *end = '\0';
                    const char *id = s + 9;
                    if (!lc_str_ieq(id, "fluted")) {
                        int idx = -1;
                        for (int i = 1; i < lc_store.shaft_profile_count; i++) {
                            if (lc_str_ieq(lc_store.shaft_profiles[i].id, id)) {
                                idx = i;
                                break;
                            }
                        }
                        if (idx >= 0) {
                            cur = &lc_store.shaft_profiles[idx];
                        } else if (lc_store.shaft_profile_count < LIGHT_SHAFT_PROFILES_MAX) {
                            cur = &lc_store.shaft_profiles[lc_store.shaft_profile_count++];
                            memset(cur, 0, sizeof *cur);
                            lc_copy_str(cur->id, sizeof cur->id, id);
                            lc_copy_str(cur->label, sizeof cur->label, id);
                            cur->edge_softness = 0.015f;
                            cur->default_motion = NSHVC_SHAFT_MOTION_NONE;
                        }
                    }
                }
            } else if (strncmp(s, "[gobo.", 6) == 0) {
                char *end = strchr(s + 6, ']');
                if (end != NULL) {
                    *end = '\0';
                    char *id = s + 6;
                    char *dot = strchr(id, '.');
                    if (dot != NULL) {
                        if (lc_str_ieq(dot + 1, "palette")) {
                            *dot = '\0';
                            in_gobo_pal = true;
                        } else {
                            continue;
                        }
                    }
                    if (!lc_str_ieq(id, "none") && !lc_str_ieq(id, "off")) {
                        int idx = -1;
                        for (int i = 1; i < lc_store.gobo_count; i++) {
                            if (lc_str_ieq(lc_store.gobos[i].id, id)) {
                                idx = i;
                                break;
                            }
                        }
                        if (idx >= 0) {
                            cur_gobo = &lc_store.gobos[idx];
                        } else if (lc_store.gobo_count < LIGHT_GOBOS_MAX) {
                            cur_gobo = &lc_store.gobos[lc_store.gobo_count++];
                            memset(cur_gobo, 0, sizeof *cur_gobo);
                            lc_copy_str(cur_gobo->id, sizeof cur_gobo->id, id);
                            lc_copy_str(cur_gobo->label, sizeof cur_gobo->label, id);
                            cur_gobo->cols = 2;
                            cur_gobo->rows = 2;
                            cur_gobo->mullion = 0.12f;
                            cur_gobo->transom = 0.12f;
                            cur_gobo->border = 0.06f;
                            cur_gobo->edge_softness = 0.03f;
                            cur_gobo->r = cur_gobo->g = cur_gobo->b = 1.0f;
                        }
                    }
                }
            }
            continue;
        }
        char *eq = strchr(s, '=');
        if (eq == NULL) continue;
        *eq = '\0';
        char *k = trim_ws(s);
        char *v = trim_ws(eq + 1);
        if (cur_gobo != NULL) {
            if (in_gobo_pal) {
                add_gobo_palette_entry(cur_gobo, k, v);
            } else if (lc_str_ieq(k, "rows") && *v == '[') {
                if (strchr(v, ']') != NULL) {
                    cur_gobo->row_count = parse_gobo_rows_text(v, cur_gobo->grid_rows, LIGHT_GOBO_ROWS_MAX);
                } else {
                    lc_copy_str(span_buf, sizeof span_buf, v);
                    in_gobo_rows = true;
                }
            } else {
                apply_gobo_kv(cur_gobo, k, v);
            }
            continue;
        }
        if (cur == NULL) continue;
        if (lc_str_ieq(k, "spans") && *v == '[') {
            int depth = 0;
            for (const char *c = v; *c != '\0'; c++) {
                if (*c == '[') depth++;
                else if (*c == ']') depth--;
            }
            if (depth > 0) {
                lc_copy_str(span_buf, sizeof span_buf, v);
                in_spans = true;
                span_depth = depth;
                continue;
            }
            char *inner = v + 1;
            size_t ilen = strlen(inner);
            if (ilen > 0 && inner[ilen - 1] == ']') inner[ilen - 1] = '\0';
            cur->span_count = parse_shaft_spans_text(inner, cur->spans, LIGHT_SHAFT_SPANS_MAX);
            continue;
        }
        apply_shaft_profile_kv(cur, k, v);
    }
    toml_reader_close(&tr);
    for (int i = 1; i < lc_store.shaft_profile_count; i++) {
        lc_sanitize_shaft_profile(&lc_store.shaft_profiles[i]);
    }
    for (int i = 1; i < lc_store.gobo_count; i++) {
        lc_sanitize_gobo(&lc_store.gobos[i]);
    }
}

/* ---- Load light_presets.toml (Reusable Era Light Templates) ---- */

static void load_factory_light_templates(void)
{
    int count = 0;
    const LightTemplate *src = lc_factory_light_templates(&count);
    if (count > LIGHT_TEMPLATES_MAX) {
        count = LIGHT_TEMPLATES_MAX;
    }
    lc_store.light_template_count = count;
    for (int i = 0; i < count; i++) {
        lc_store.light_templates[i] = src[i];
        lc_sanitize_light_template(&lc_store.light_templates[i]);
    }
}

static int parse_gobo_capture_source(const char *v, int fallback)
{
    char buf[32];
    if (!parse_string(v, buf, sizeof buf)) return fallback;
    if (lc_str_ieq(buf, "none") || lc_str_ieq(buf, "off") || buf[0] == '\0') return LIGHT_GOBO_CAP_NONE;
    if (lc_str_ieq(buf, "bg")) return LIGHT_GOBO_CAP_BG;
    if (lc_str_ieq(buf, "bg1")) return LIGHT_GOBO_CAP_BG1;
    if (lc_str_ieq(buf, "bg2")) return LIGHT_GOBO_CAP_BG2;
    if (lc_str_ieq(buf, "bg3")) return LIGHT_GOBO_CAP_BG3;
    if (lc_str_ieq(buf, "sprites") || lc_str_ieq(buf, "sprite")) return LIGHT_GOBO_CAP_SPRITES;
    if (lc_str_ieq(buf, "bg+sprites") || lc_str_ieq(buf, "bg_sprites")) return LIGHT_GOBO_CAP_BG_SPRITES;
    return fallback;
}

static const char *gobo_capture_source_name(int src)
{
    switch (src) {
    case LIGHT_GOBO_CAP_BG:         return "bg";
    case LIGHT_GOBO_CAP_BG1:        return "bg1";
    case LIGHT_GOBO_CAP_BG2:        return "bg2";
    case LIGHT_GOBO_CAP_BG3:        return "bg3";
    case LIGHT_GOBO_CAP_SPRITES:    return "sprites";
    case LIGHT_GOBO_CAP_BG_SPRITES: return "bg+sprites";
    default:                        return "none";
    }
}

static void apply_light_template_kv(LightTemplate *lt, const char *k, const char *v)
{
    float arr[4], fv;
    bool bv;
    LightSourceTuning *src = &lt->tuning;
    if (lc_str_ieq(k, "name") || lc_str_ieq(k, "label")) {
        parse_string(v, src->name, sizeof src->name);
    } else if (lc_str_ieq(k, "era")) {
        parse_string(v, lt->era, sizeof lt->era);
        lt->era_index = lc_parse_era_index(lt->era);
    } else if (lc_str_ieq(k, "type") || lc_str_ieq(k, "shape")) {
        src->shape = parse_light_shape(v, src->shape);
    } else if (lc_str_ieq(k, "color") && parse_float_array(v, arr, 3) == 3) {
        src->r = arr[0]; src->g = arr[1]; src->b = arr[2];
    } else if (lc_str_ieq(k, "core_color") && parse_float_array(v, arr, 3) == 3) {
        src->core_r = arr[0]; src->core_g = arr[1]; src->core_b = arr[2];
    } else if (lc_str_ieq(k, "radius") && parse_float(v, &fv)) {
        src->radius = fv;
    } else if (lc_str_ieq(k, "inner_radius") && parse_float(v, &fv)) {
        src->inner_radius = fv;
    } else if (lc_str_ieq(k, "intensity") && parse_float(v, &fv)) {
        src->intensity = fv;
    } else if (lc_str_ieq(k, "falloff") && parse_float(v, &fv)) {
        src->falloff = fv;
    } else if (lc_str_ieq(k, "flicker_amt") && parse_float(v, &fv)) {
        src->flicker_amt = fv;
    } else if (lc_str_ieq(k, "core_intensity") && parse_float(v, &fv)) {
        src->core_intensity = fv;
    } else if (lc_str_ieq(k, "angle") && parse_float(v, &fv)) {
        src->dir_angle = fv;
    } else if (lc_str_ieq(k, "cone") && parse_float(v, &fv)) {
        src->cone_deg = fv;
    } else if (lc_str_ieq(k, "width") && parse_float(v, &fv)) {
        src->width = fv;
    } else if (lc_str_ieq(k, "shaft") && parse_float(v, &fv)) {
        src->shaft_strength = fv;
    } else if (lc_str_ieq(k, "shaft_contrast") && parse_float(v, &fv)) {
        src->shaft_contrast = fv;
    } else if (lc_str_ieq(k, "shaft_streaks") && parse_float(v, &fv)) {
        src->shaft_streaks = fv;
    } else if (lc_str_ieq(k, "shaft_profile")) {
        parse_string(v, src->shaft_profile, sizeof src->shaft_profile);
    } else if (lc_str_ieq(k, "shaft_secondary")) {
        parse_string(v, src->shaft_secondary, sizeof src->shaft_secondary);
    } else if (lc_str_ieq(k, "shaft_motion")) {
        src->shaft_motion = parse_shaft_motion(v, src->shaft_motion);
    } else if (lc_str_ieq(k, "shaft_blur") && parse_float(v, &fv)) {
        src->shaft_blur = fv;
    } else if (lc_str_ieq(k, "shaft_gobo") && parse_float(v, &fv)) {
        src->shaft_gobo = fv;
    } else if ((lc_str_ieq(k, "shaft_scale") || lc_str_ieq(k, "shaft_uv_scale")) && parse_float(v, &fv)) {
        src->shaft_uv_scale = fv;
    } else if ((lc_str_ieq(k, "shaft_offset") || lc_str_ieq(k, "shaft_uv_offset")) && parse_float(v, &fv)) {
        src->shaft_uv_offset = fv;
    } else if (lc_str_ieq(k, "shaft_mirror") && parse_bool(v, &bv)) {
        src->shaft_mirror = bv;
    } else if (lc_str_ieq(k, "gobo_profile")) {
        parse_string(v, src->gobo_profile, sizeof src->gobo_profile);
    } else if (lc_str_ieq(k, "gobo_start") && parse_float(v, &fv)) {
        src->gobo_start = fv;
    } else if (lc_str_ieq(k, "gobo_end") && parse_float(v, &fv)) {
        src->gobo_end = fv;
    } else if (lc_str_ieq(k, "gobo_width") && parse_float(v, &fv)) {
        src->gobo_width = fv;
    } else if (lc_str_ieq(k, "gobo_angle") && parse_float(v, &fv)) {
        src->gobo_angle = fv;
    } else if (lc_str_ieq(k, "gobo_offset_x") && parse_float(v, &fv)) {
        src->gobo_offset_x = fv;
    } else if (lc_str_ieq(k, "gobo_capture_source")) {
        src->gobo_capture_source = parse_gobo_capture_source(v, src->gobo_capture_source);
    } else if (lc_str_ieq(k, "gobo_capture_rect") && parse_float_array(v, arr, 4) == 4) {
        src->gobo_capture_x = arr[0];
        src->gobo_capture_y = arr[1];
        src->gobo_capture_w = arr[2];
        src->gobo_capture_h = arr[3];
    } else if (lc_str_ieq(k, "gobo_capture_threshold") && parse_float(v, &fv)) {
        src->gobo_capture_threshold = fv;
    } else if (lc_str_ieq(k, "particles")) {
        char pb[32];
        if (parse_string(v, pb, sizeof pb)) {
            if (pb[0] == '\0' || lc_str_ieq(pb, "none") || lc_str_ieq(pb, "off")) {
                src->has_particles = false;
            } else {
                int pk = parse_particle_kind(v, -1);
                if (pk >= 0) {
                    src->has_particles = true;
                    src->particle_kind = pk;
                    if (src->particle_rate <= 0.0f) src->particle_rate = 2.4f;
                    if (src->particle_alpha <= 0.0f) src->particle_alpha = 0.72f;
                    if (src->particle_swirl <= 0.0f) src->particle_swirl = 1.00f;
                    if (src->particle_pulse <= 0.0f) src->particle_pulse = 0.75f;
                }
            }
        }
    } else if (lc_str_ieq(k, "particle_rate") && parse_float(v, &fv)) {
        src->particle_rate = fv;
    } else if (lc_str_ieq(k, "particle_alpha") && parse_float(v, &fv)) {
        src->particle_alpha = fv;
    } else if (lc_str_ieq(k, "particle_swirl") && parse_float(v, &fv)) {
        src->particle_swirl = fv;
    } else if (lc_str_ieq(k, "particle_pulse") && parse_float(v, &fv)) {
        src->particle_pulse = fv;
    } else if (lc_str_ieq(k, "floor_up") && parse_bool(v, &bv)) {
        src->floor_up = bv;
    } else if (lc_str_ieq(k, "sigil_glow") && parse_bool(v, &bv)) {
        src->sigil_glow = bv;
    } else if (lc_str_ieq(k, "bg_only") && parse_bool(v, &bv)) {
        src->bg_only = bv;
    } else if (lc_str_ieq(k, "casts_shadows") && parse_bool(v, &bv)) {
        lt->casts_shadows = bv;
    } else if (lc_str_ieq(k, "jitter") && parse_bool(v, &bv)) {
        lt->jitter = bv;
    }
}

void lc_load_light_presets_toml(void)
{
    load_factory_light_templates();
    char path[1100];
    snprintf(path, sizeof path, "%s/light_presets.toml", lc_store.resolved_dir);
    TomlReader tr;
    if (!toml_reader_open(&tr, path, "lighting/light_presets.toml")) {
        return;
    }

    const LightTemplate *base = lc_factory_light_templates(NULL);
    char line[512];
    LightTemplate *cur = NULL;
    bool first_line = true;
    while (toml_reader_gets(&tr, line, sizeof line) != NULL) {
        char *p = first_line ? skip_bom(line) : line;
        first_line = false;
        strip_comment(p);
        char *s = trim_ws(p);
        if (*s == '\0') continue;
        if (*s == '[') {
            cur = NULL;
            if (strncmp(s, "[light.", 7) == 0) {
                char *end = strchr(s + 7, ']');
                if (end != NULL) {
                    *end = '\0';
                    const char *id = s + 7;
                    int idx = -1;
                    for (int i = 0; i < lc_store.light_template_count; i++) {
                        if (lc_str_ieq(lc_store.light_templates[i].id, id)) {
                            idx = i;
                            break;
                        }
                    }
                    if (idx >= 0) {
                        cur = &lc_store.light_templates[idx];
                    } else if (lc_store.light_template_count < LIGHT_TEMPLATES_MAX) {
                        cur = &lc_store.light_templates[lc_store.light_template_count++];
                        *cur = base[0];
                        cur->tuning.shaft_motion = LIGHT_SHAFT_MOTION_AUTO;
                        cur->tuning.shaft_blur = 0.45f;
                        cur->tuning.shaft_uv_scale = 1.0f;
                        lc_copy_str(cur->id, sizeof cur->id, id);
                        lc_copy_str(cur->tuning.name, sizeof cur->tuning.name, id);
                    }
                }
            }
            continue;
        }
        if (cur == NULL) continue;
        char *eq = strchr(s, '=');
        if (eq == NULL) continue;
        *eq = '\0';
        apply_light_template_kv(cur, trim_ws(s), trim_ws(eq + 1));
    }
    toml_reader_close(&tr);
    for (int i = 0; i < lc_store.light_template_count; i++) {
        lc_sanitize_light_template(&lc_store.light_templates[i]);
    }
}

/* ---- Load Scene TOML (Overlay over Factory Defaults) ---- */

enum {
    SEC_ROOT = 0,
    SEC_SCENE = 1,
    SEC_SOURCE = 2,
    SEC_LIGHT = 3,
    SEC_TILE_LIGHT = 4,
    SEC_PROP_SHADOW = 5,
    SEC_STATE = 6,
    SEC_PARTICLE = 7,
    SEC_BLOCKER = 8
};

static bool find_bundled_scene_asset(u16 place, char *out_rel, size_t cap)
{
    if (lc_has_dir_override()) {
        return false;
    }
    TomlReader idx;
    if (!toml_reader_open(&idx, NULL, "lighting/scenes/index.txt")) {
        return false;
    }
    char prefix[8];
    snprintf(prefix, sizeof prefix, "0x%03x", (unsigned)place);
    char line[256];
    bool found = false;
    while (toml_reader_gets(&idx, line, sizeof line) != NULL) {
        char *s = trim_ws(line);
        if (strlen(s) >= 10 &&
            tolower((unsigned char)s[0]) == prefix[0] &&
            tolower((unsigned char)s[1]) == prefix[1] &&
            tolower((unsigned char)s[2]) == prefix[2] &&
            tolower((unsigned char)s[3]) == prefix[3] &&
            tolower((unsigned char)s[4]) == prefix[4] &&
            (s[5] == '_' || s[5] == '.')) {
            snprintf(out_rel, cap, "lighting/scenes/%s", s);
            found = true;
            break;
        }
    }
    toml_reader_close(&idx);
    return found;
}

void lighting_config_load_scene(u16 place, LightingScene *out)
{
    lighting_config_factory_scene(place, out);

    char path[1200];
    char asset_rel[256];
    const char *disk_path = lc_find_scene_file(place, path, sizeof path) ? path : NULL;
    const char *asset_path = NULL;
    if (disk_path == NULL && find_bundled_scene_asset(place, asset_rel, sizeof asset_rel)) {
        asset_path = asset_rel;
    }
    TomlReader tr;
    if (!toml_reader_open(&tr, disk_path, asset_path)) {
        return;
    }

    LightingScene factory_snap = *out;
    u64 src_set_mask[LIGHT_GROUPS_MAX];
    bool src_has_name[LIGHT_GROUPS_MAX];
    bool src_has_preset[LIGHT_GROUPS_MAX];
    memset(src_set_mask, 0, sizeof src_set_mask);
    memset(src_has_name, 0, sizeof src_has_name);
    memset(src_has_preset, 0, sizeof src_has_preset);

    int sec = SEC_ROOT;
    bool cleared_sources = false;
    bool cleared_lights = false;
    bool cleared_tile_rules = false;
    bool cleared_props = false;
    bool cleared_blockers = false;
    bool cleared_states = false;
    bool cleared_emitters = false;
    u32 em_set_mask[LIGHT_EMITTERS_MAX];
    memset(em_set_mask, 0, sizeof em_set_mask);
    bool first_line = true;
    char line[512];

    while (toml_reader_gets(&tr, line, sizeof line) != NULL) {
        char *p = first_line ? skip_bom(line) : line;
        first_line = false;
        strip_comment(p);
        char *s = trim_ws(p);
        if (*s == '\0') continue;

        if (*s == '[') {
            if (lc_str_ieq(s, "[scene]")) {
                sec = SEC_SCENE;
            } else if (lc_str_ieq(s, "[[sources]]")) {
                if (!cleared_sources) {
                    out->source_count = 0;
                    cleared_sources = true;
                }
                if (out->source_count < LIGHT_GROUPS_MAX) {
                    LightSourceTuning *dst = &out->sources[out->source_count++];
                    *dst = (LightSourceTuning){
                        .name = "LIGHT",
                        .shape = NSHVC_LIGHT_POINT,
                        .r = 1.0f, .g = 0.6f, .b = 0.2f,
                        .core_r = 1.0f, .core_g = 0.85f, .core_b = 0.45f,
                        .radius = 64.0f, .inner_radius = 6.0f,
                        .intensity = 1.5f, .falloff = 1.8f, .flicker_amt = 0.5f, .core_intensity = 0.0f,
                        .dir_angle = 90.0f, .cone_deg = 60.0f, .width = 28.0f,
                        .shaft_motion = LIGHT_SHAFT_MOTION_AUTO, .shaft_blur = 0.45f, .shaft_uv_scale = 1.0f
                    };
                    sec = SEC_SOURCE;
                } else {
                    sec = SEC_ROOT;
                }
            } else if (lc_str_ieq(s, "[[lights]]")) {
                if (!cleared_lights) {
                    out->light_count = 0;
                    cleared_lights = true;
                }
                if (out->light_count < LIGHT_PLACED_MAX) {
                    PlacedLight *dst = &out->lights[out->light_count++];
                    memset(dst, 0, sizeof *dst);
                    dst->radius_scale = 1.0f;
                    dst->intensity_scale = 1.0f;
                    dst->casts_shadows = true;
                    sec = SEC_LIGHT;
                } else {
                    sec = SEC_ROOT;
                }
            } else if (lc_str_ieq(s, "[[tile_lights]]")) {
                if (!cleared_tile_rules) {
                    out->tile_rule_count = 0;
                    cleared_tile_rules = true;
                }
                if (out->tile_rule_count < LIGHT_TILE_RULES_MAX) {
                    TileLightRule *dst = &out->tile_rules[out->tile_rule_count++];
                    memset(dst, 0, sizeof *dst);
                    dst->layer = 1;
                    dst->offset_x = 8.0f;
                    dst->offset_y = 8.0f;
                    dst->scale = 1.0f;
                    dst->casts_shadows = true;
                    sec = SEC_TILE_LIGHT;
                } else {
                    sec = SEC_ROOT;
                }
            } else if (lc_str_ieq(s, "[[prop_shadows]]")) {
                if (!cleared_props) {
                    out->prop_shadow_count = 0;
                    cleared_props = true;
                }
                if (out->prop_shadow_count < LIGHT_PROP_SHADOWS_MAX) {
                    PropShadow *dst = &out->prop_shadows[out->prop_shadow_count++];
                    *dst = (PropShadow){ 128.0f, 128.0f, 10.0f, 5.0f, 28.0f, 0.85f, "" };
                    sec = SEC_PROP_SHADOW;
                } else {
                    sec = SEC_ROOT;
                }
            } else if (lc_str_ieq(s, "[[blockers]]")) {
                if (!cleared_blockers) {
                    out->blocker_count = 0;
                    cleared_blockers = true;
                }
                if (out->blocker_count < LIGHT_BLOCKERS_MAX) {
                    LightBlocker *dst = &out->blockers[out->blocker_count++];
                    memset(dst, 0, sizeof *dst);
                    snprintf(dst->name, sizeof dst->name, "WALL %d", out->blocker_count);
                    dst->x0 = 112.0f; dst->y0 = 64.0f;
                    dst->x1 = 112.0f; dst->y1 = 144.0f;
                    dst->opacity = 1.0f;
                    dst->softness = 6.0f;
                    sec = SEC_BLOCKER;
                } else {
                    sec = SEC_ROOT;
                }
            } else if (lc_str_ieq(s, "[[states]]")) {
                if (!cleared_states) {
                    out->state_count = 0;
                    cleared_states = true;
                }
                if (out->state_count < LIGHT_STATES_MAX) {
                    LightingState *dst = &out->states[out->state_count++];
                    memset(dst, 0, sizeof *dst);
                    dst->transition = 0.30f;
                    dst->tile_layer = 1;
                    dst->tile_col = -1;
                    dst->tile_row = -1;
                    dst->flag_mask = 0xFFu;
                    dst->shadow_style = out->shadow_style;
                    sec = SEC_STATE;
                } else {
                    sec = SEC_ROOT;
                }
            } else if (lc_str_ieq(s, "[[particles]]")) {
                if (!cleared_emitters) {
                    out->emitter_count = 0;
                    cleared_emitters = true;
                }
                if (out->emitter_count < LIGHT_EMITTERS_MAX) {
                    ParticleEmitter *dst = &out->emitters[out->emitter_count++];
                    memset(dst, 0, sizeof *dst);
                    dst->wx = 128.0f;
                    dst->wy = 128.0f;
                    dst->spread_x = 24.0f;
                    dst->spread_y = 12.0f;
                    apply_particle_kind_defaults(dst, PARTICLE_EMBERS);
                    sec = SEC_PARTICLE;
                } else {
                    sec = SEC_ROOT;
                }
            } else {
                sec = SEC_ROOT;
            }
            continue;
        }

        char *eq = strchr(s, '=');
        if (eq == NULL) continue;
        *eq = '\0';
        char *k = trim_ws(s);
        char *v = trim_ws(eq + 1);
        float arr[4], fv;
        int iv;
        bool bv;

        if (sec == SEC_ROOT || sec == SEC_SCENE) {
            if (lc_str_ieq(k, "name")) {
                parse_string(v, out->name, sizeof out->name);
            } else if (lc_str_ieq(k, "preset")) {
                char pid[32];
                if (parse_string(v, pid, sizeof pid)) {
                    int idx = lighting_config_find_preset(pid);
                    if (idx >= 0) {
                        lighting_scene_apply_preset(out, idx);
                    }
                }
            } else if (lc_str_ieq(k, "shadow_layers")) {
                char sl[32];
                if (parse_string(v, sl, sizeof sl)) {
                    out->shadow_bg2_only = lc_str_ieq(sl, "bg2");
                }
            } else if (lc_str_ieq(k, "indoor") && parse_bool(v, &bv)) {
                out->indoor = bv;
            } else if (lc_str_ieq(k, "ambient") && parse_float_array(v, arr, 3) == 3) {
                out->ambient_r = arr[0]; out->ambient_g = arr[1]; out->ambient_b = arr[2];
            } else if (lc_str_ieq(k, "dir_color") && parse_float_array(v, arr, 3) == 3) {
                out->dir_r = arr[0]; out->dir_g = arr[1]; out->dir_b = arr[2];
            } else if (lc_str_ieq(k, "dir_intensity") && parse_float(v, &fv)) {
                out->dir_intensity = fv;
            } else if (lc_str_ieq(k, "dir_angle") && parse_float(v, &fv)) {
                out->dir_angle = fv;
            } else if (lc_str_ieq(k, "dir_shadow_scale") && parse_float(v, &fv)) {
                out->dir_shadow_scale = fv;
            } else if (lc_str_ieq(k, "warmth_lift") && parse_float(v, &fv)) {
                out->warmth_lift = fv;
            } else if (lc_str_ieq(k, "shadow_style")) {
                out->shadow_style = parse_shadow_style(v, out->shadow_style);
            } else if (lc_str_ieq(k, "shadow_opacity") && parse_float(v, &fv)) {
                out->shadow_opacity = fv;
            } else if (lc_str_ieq(k, "shadow_length") && parse_float(v, &fv)) {
                out->shadow_length = fv;
            } else if (lc_str_ieq(k, "shadow_softness") && parse_float(v, &fv)) {
                out->shadow_softness = fv;
            } else if (lc_str_ieq(k, "rim_strength") && parse_float(v, &fv)) {
                out->rim_strength = fv;
            } else if (lc_str_ieq(k, "body_shade") && parse_float(v, &fv)) {
                out->body_shade = fv;
            } else if (lc_str_ieq(k, "contact_ao") && parse_float(v, &fv)) {
                out->contact_ao = fv;
            } else if (lc_str_ieq(k, "cloud_shadow") && parse_float(v, &fv)) {
                out->cloud_shadow = fv;
            } else if (lc_str_ieq(k, "water_shimmer") && parse_float(v, &fv)) {
                out->water_shimmer = fv;
            } else if (lc_str_ieq(k, "canopy_dapple") && parse_float(v, &fv)) {
                out->canopy_dapple = fv;
            }
        } else if (sec == SEC_SOURCE && out->source_count > 0) {
            int si = out->source_count - 1;
            LightSourceTuning *src = &out->sources[si];
            if (lc_str_ieq(k, "name")) {
                if (parse_string(v, src->name, sizeof src->name)) {
                    src_has_name[si] = true;
                }
            } else if (lc_str_ieq(k, "preset") || lc_str_ieq(k, "template")) {
                char pid[32];
                if (parse_string(v, pid, sizeof pid)) {
                    int ti = lighting_config_find_light_template(pid);
                    if (ti >= 0) {
                        const LightTemplate *lt = lighting_config_light_template_at(ti);
                        const LightSourceTuning *t = &lt->tuning;
                        u64 m = src_set_mask[si];
                        lc_copy_str(src->preset_id, sizeof src->preset_id, lt->id);
                        src_has_preset[si] = true;
                        if (!src_has_name[si]) {
                            lc_copy_str(src->name, sizeof src->name, t->name);
                        }
                        if (!(m & (1u << 0)))  { src->r = t->r; src->g = t->g; src->b = t->b; }
                        if (!(m & (1u << 1)))  { src->core_r = t->core_r; src->core_g = t->core_g; src->core_b = t->core_b; }
                        if (!(m & (1u << 2)))  src->radius = t->radius;
                        if (!(m & (1u << 3)))  src->inner_radius = t->inner_radius;
                        if (!(m & (1u << 4)))  src->intensity = t->intensity;
                        if (!(m & (1u << 5)))  src->falloff = t->falloff;
                        if (!(m & (1u << 6)))  src->flicker_amt = t->flicker_amt;
                        if (!(m & (1u << 7)))  src->core_intensity = t->core_intensity;
                        if (!(m & (1u << 8)))  src->floor_up = t->floor_up;
                        if (!(m & (1u << 9)))  src->bg_only = t->bg_only;
                        if (!(m & (1u << 10))) src->sigil_glow = t->sigil_glow;
                        if (!(m & (1u << 11))) src->shape = t->shape;
                        if (!(m & (1u << 12))) src->dir_angle = t->dir_angle;
                        if (!(m & (1u << 13))) src->cone_deg = t->cone_deg;
                        if (!(m & (1u << 14))) src->width = t->width;
                        if (!(m & (1u << 15))) src->shaft_strength = t->shaft_strength;
                        if (!(m & (1u << 19))) src->shaft_contrast = t->shaft_contrast;
                        if (!(m & (1u << 20))) src->shaft_streaks = t->shaft_streaks;
                        if (!(m & (1u << 23))) lc_copy_str(src->shaft_profile, sizeof src->shaft_profile, t->shaft_profile);
                        if (!(m & (1u << 24))) lc_copy_str(src->shaft_secondary, sizeof src->shaft_secondary, t->shaft_secondary);
                        if (!(m & (1u << 25))) src->shaft_motion = t->shaft_motion;
                        if (!(m & (1u << 26))) src->shaft_blur = t->shaft_blur;
                        if (!(m & (1u << 27))) src->shaft_gobo = t->shaft_gobo;
                        if (!(m & (1u << 28))) src->shaft_uv_scale = t->shaft_uv_scale;
                        if (!(m & (1u << 29))) src->shaft_uv_offset = t->shaft_uv_offset;
                        if (!(m & (1ULL << 30))) src->shaft_mirror = t->shaft_mirror;
                        if (!(m & (1ULL << 31))) lc_copy_str(src->gobo_profile, sizeof src->gobo_profile, t->gobo_profile);
                        if (!(m & (1ULL << 32))) src->gobo_start = t->gobo_start;
                        if (!(m & (1ULL << 33))) src->gobo_end = t->gobo_end;
                        if (!(m & (1ULL << 34))) src->gobo_width = t->gobo_width;
                        if (!(m & (1ULL << 38))) src->gobo_angle = t->gobo_angle;
                        if (!(m & (1ULL << 39))) src->gobo_offset_x = t->gobo_offset_x;
                        if (!(m & (1ULL << 35))) src->gobo_capture_source = t->gobo_capture_source;
                        if (!(m & (1ULL << 36))) {
                            src->gobo_capture_x = t->gobo_capture_x;
                            src->gobo_capture_y = t->gobo_capture_y;
                            src->gobo_capture_w = t->gobo_capture_w;
                            src->gobo_capture_h = t->gobo_capture_h;
                        }
                        if (!(m & (1ULL << 37))) src->gobo_capture_threshold = t->gobo_capture_threshold;
                        if (!(m & (1u << 16))) {
                            src->has_particles = t->has_particles;
                            src->particle_kind = t->particle_kind;
                        }
                        if (!(m & (1u << 17))) src->particle_rate = t->particle_rate;
                        if (!(m & (1u << 18))) src->particle_alpha = t->particle_alpha;
                        if (!(m & (1u << 21))) src->particle_swirl = t->particle_swirl;
                        if (!(m & (1u << 22))) src->particle_pulse = t->particle_pulse;
                    } else {
                        fprintf(stderr, "lighting: unknown light preset '%s' in place 0x%03X\n",
                                pid, (unsigned)place);
                    }
                }
            } else if (lc_str_ieq(k, "type") || lc_str_ieq(k, "shape")) {
                src->shape = parse_light_shape(v, src->shape);
                src_set_mask[si] |= (1u << 11);
            } else if (lc_str_ieq(k, "color") && parse_float_array(v, arr, 3) == 3) {
                src->r = arr[0]; src->g = arr[1]; src->b = arr[2];
                src_set_mask[si] |= (1u << 0);
            } else if (lc_str_ieq(k, "core_color") && parse_float_array(v, arr, 3) == 3) {
                src->core_r = arr[0]; src->core_g = arr[1]; src->core_b = arr[2];
                src_set_mask[si] |= (1u << 1);
            } else if (lc_str_ieq(k, "radius") && parse_float(v, &fv)) {
                src->radius = fv;
                src_set_mask[si] |= (1u << 2);
            } else if (lc_str_ieq(k, "inner_radius") && parse_float(v, &fv)) {
                src->inner_radius = fv;
                src_set_mask[si] |= (1u << 3);
            } else if (lc_str_ieq(k, "intensity") && parse_float(v, &fv)) {
                src->intensity = fv;
                src_set_mask[si] |= (1u << 4);
            } else if (lc_str_ieq(k, "falloff") && parse_float(v, &fv)) {
                src->falloff = fv;
                src_set_mask[si] |= (1u << 5);
            } else if (lc_str_ieq(k, "flicker_amt") && parse_float(v, &fv)) {
                src->flicker_amt = fv;
                src_set_mask[si] |= (1u << 6);
            } else if (lc_str_ieq(k, "core_intensity") && parse_float(v, &fv)) {
                src->core_intensity = fv;
                src_set_mask[si] |= (1u << 7);
            } else if (lc_str_ieq(k, "angle") && parse_float(v, &fv)) {
                src->dir_angle = fv;
                src_set_mask[si] |= (1u << 12);
            } else if (lc_str_ieq(k, "cone") && parse_float(v, &fv)) {
                src->cone_deg = fv;
                src_set_mask[si] |= (1u << 13);
            } else if (lc_str_ieq(k, "width") && parse_float(v, &fv)) {
                src->width = fv;
                src_set_mask[si] |= (1u << 14);
            } else if (lc_str_ieq(k, "shaft") && parse_float(v, &fv)) {
                src->shaft_strength = fv;
                src_set_mask[si] |= (1u << 15);
            } else if (lc_str_ieq(k, "shaft_contrast") && parse_float(v, &fv)) {
                src->shaft_contrast = fv;
                src_set_mask[si] |= (1u << 19);
            } else if (lc_str_ieq(k, "shaft_streaks") && parse_float(v, &fv)) {
                src->shaft_streaks = fv;
                src_set_mask[si] |= (1u << 20);
            } else if (lc_str_ieq(k, "shaft_profile")) {
                parse_string(v, src->shaft_profile, sizeof src->shaft_profile);
                src_set_mask[si] |= (1u << 23);
            } else if (lc_str_ieq(k, "shaft_secondary")) {
                parse_string(v, src->shaft_secondary, sizeof src->shaft_secondary);
                src_set_mask[si] |= (1u << 24);
            } else if (lc_str_ieq(k, "shaft_motion")) {
                src->shaft_motion = parse_shaft_motion(v, src->shaft_motion);
                src_set_mask[si] |= (1u << 25);
            } else if (lc_str_ieq(k, "shaft_blur") && parse_float(v, &fv)) {
                src->shaft_blur = fv;
                src_set_mask[si] |= (1u << 26);
            } else if (lc_str_ieq(k, "shaft_gobo") && parse_float(v, &fv)) {
                src->shaft_gobo = fv;
                src_set_mask[si] |= (1u << 27);
            } else if ((lc_str_ieq(k, "shaft_scale") || lc_str_ieq(k, "shaft_uv_scale")) && parse_float(v, &fv)) {
                src->shaft_uv_scale = fv;
                src_set_mask[si] |= (1u << 28);
            } else if ((lc_str_ieq(k, "shaft_offset") || lc_str_ieq(k, "shaft_uv_offset")) && parse_float(v, &fv)) {
                src->shaft_uv_offset = fv;
                src_set_mask[si] |= (1u << 29);
            } else if (lc_str_ieq(k, "shaft_mirror") && parse_bool(v, &bv)) {
                src->shaft_mirror = bv;
                src_set_mask[si] |= (1ULL << 30);
            } else if (lc_str_ieq(k, "gobo_profile")) {
                parse_string(v, src->gobo_profile, sizeof src->gobo_profile);
                src_set_mask[si] |= (1ULL << 31);
            } else if (lc_str_ieq(k, "gobo_start") && parse_float(v, &fv)) {
                src->gobo_start = fv;
                src_set_mask[si] |= (1ULL << 32);
            } else if (lc_str_ieq(k, "gobo_end") && parse_float(v, &fv)) {
                src->gobo_end = fv;
                src_set_mask[si] |= (1ULL << 33);
            } else if (lc_str_ieq(k, "gobo_width") && parse_float(v, &fv)) {
                src->gobo_width = fv;
                src_set_mask[si] |= (1ULL << 34);
            } else if (lc_str_ieq(k, "gobo_angle") && parse_float(v, &fv)) {
                src->gobo_angle = fv;
                src_set_mask[si] |= (1ULL << 38);
            } else if (lc_str_ieq(k, "gobo_offset_x") && parse_float(v, &fv)) {
                src->gobo_offset_x = fv;
                src_set_mask[si] |= (1ULL << 39);
            } else if (lc_str_ieq(k, "gobo_capture_source")) {
                src->gobo_capture_source = parse_gobo_capture_source(v, src->gobo_capture_source);
                src_set_mask[si] |= (1ULL << 35);
            } else if (lc_str_ieq(k, "gobo_capture_rect") && parse_float_array(v, arr, 4) == 4) {
                src->gobo_capture_x = arr[0];
                src->gobo_capture_y = arr[1];
                src->gobo_capture_w = arr[2];
                src->gobo_capture_h = arr[3];
                src_set_mask[si] |= (1ULL << 36);
            } else if (lc_str_ieq(k, "gobo_capture_threshold") && parse_float(v, &fv)) {
                src->gobo_capture_threshold = fv;
                src_set_mask[si] |= (1ULL << 37);
            } else if (lc_str_ieq(k, "particles")) {
                char pb[32];
                if (parse_string(v, pb, sizeof pb)) {
                    if (pb[0] == '\0' || lc_str_ieq(pb, "none") || lc_str_ieq(pb, "off")) {
                        src->has_particles = false;
                        src_set_mask[si] |= (1u << 16);
                    } else {
                        int pk = parse_particle_kind(v, -1);
                        if (pk >= 0) {
                            src->has_particles = true;
                            src->particle_kind = pk;
                            if (src->particle_rate <= 0.0f) src->particle_rate = 2.4f;
                            if (src->particle_alpha <= 0.0f) src->particle_alpha = 0.72f;
                            if (src->particle_swirl <= 0.0f) src->particle_swirl = 1.00f;
                            if (src->particle_pulse <= 0.0f) src->particle_pulse = 0.75f;
                            src_set_mask[si] |= (1u << 16);
                        }
                    }
                }
            } else if (lc_str_ieq(k, "particle_rate") && parse_float(v, &fv)) {
                src->particle_rate = fv;
                src_set_mask[si] |= (1u << 17);
            } else if (lc_str_ieq(k, "particle_alpha") && parse_float(v, &fv)) {
                src->particle_alpha = fv;
                src_set_mask[si] |= (1u << 18);
            } else if (lc_str_ieq(k, "particle_swirl") && parse_float(v, &fv)) {
                src->particle_swirl = fv;
                src_set_mask[si] |= (1u << 21);
            } else if (lc_str_ieq(k, "particle_pulse") && parse_float(v, &fv)) {
                src->particle_pulse = fv;
                src_set_mask[si] |= (1u << 22);
            } else if (lc_str_ieq(k, "floor_up") && parse_bool(v, &bv)) {
                src->floor_up = bv;
                src_set_mask[si] |= (1u << 8);
            } else if (lc_str_ieq(k, "sigil_glow") && parse_bool(v, &bv)) {
                src->sigil_glow = bv;
                src_set_mask[si] |= (1u << 10);
            } else if (lc_str_ieq(k, "bg_only") && parse_bool(v, &bv)) {
                src->bg_only = bv;
                src_set_mask[si] |= (1u << 9);
            }
        } else if (sec == SEC_LIGHT && out->light_count > 0) {
            PlacedLight *pl = &out->lights[out->light_count - 1];
            if (lc_str_ieq(k, "source")) {
                parse_string(v, pl->source_name, sizeof pl->source_name);
            } else if (lc_str_ieq(k, "x") && parse_float(v, &fv)) {
                pl->wx = fv;
            } else if (lc_str_ieq(k, "y") && parse_float(v, &fv)) {
                pl->wy = fv;
            } else if (lc_str_ieq(k, "pos") && parse_float_array(v, arr, 2) == 2) {
                pl->wx = arr[0]; pl->wy = arr[1];
            } else if (lc_str_ieq(k, "radius_scale") && parse_float(v, &fv)) {
                pl->radius_scale = fv;
            } else if (lc_str_ieq(k, "intensity_scale") && parse_float(v, &fv)) {
                pl->intensity_scale = fv;
            } else if (lc_str_ieq(k, "phase") && parse_float(v, &fv)) {
                pl->phase = fv;
            } else if (lc_str_ieq(k, "angle") && parse_float(v, &fv)) {
                pl->has_angle = true;
                pl->dir_angle = fv;
            } else if (lc_str_ieq(k, "shaft_mirror") && parse_bool(v, &bv)) {
                pl->has_shaft_mirror = true;
                pl->shaft_mirror = bv;
            } else if ((lc_str_ieq(k, "shaft_offset") || lc_str_ieq(k, "shaft_uv_offset")) && parse_float(v, &fv)) {
                pl->has_shaft_offset = true;
                pl->shaft_uv_offset = fv;
            } else if (lc_str_ieq(k, "gobo_capture_rect") && parse_float_array(v, arr, 4) == 4) {
                pl->has_gobo_capture = true;
                pl->gobo_capture_x = arr[0];
                pl->gobo_capture_y = arr[1];
                pl->gobo_capture_w = arr[2];
                pl->gobo_capture_h = arr[3];
            } else if (lc_str_ieq(k, "gobo_angle") && parse_float(v, &fv)) {
                pl->has_gobo_angle = true;
                pl->gobo_angle = fv;
            } else if (lc_str_ieq(k, "gobo_offset_x") && parse_float(v, &fv)) {
                pl->has_gobo_offset = true;
                pl->gobo_offset_x = fv;
            } else if (lc_str_ieq(k, "fade_scroll_y") && parse_float_array(v, arr, 2) == 2) {
                pl->fade_scroll_y0 = arr[0]; pl->fade_scroll_y1 = arr[1];
            } else if (lc_str_ieq(k, "casts_shadows") && parse_bool(v, &bv)) {
                pl->casts_shadows = bv;
            } else if (lc_str_ieq(k, "jitter") && parse_bool(v, &bv)) {
                pl->jitter = bv;
            } else if (lc_str_ieq(k, "only_when")) {
                parse_string(v, pl->only_when, sizeof pl->only_when);
            }
        } else if (sec == SEC_TILE_LIGHT && out->tile_rule_count > 0) {
            TileLightRule *tr = &out->tile_rules[out->tile_rule_count - 1];
            if (lc_str_ieq(k, "source")) {
                parse_string(v, tr->source_name, sizeof tr->source_name);
            } else if (lc_str_ieq(k, "layer") && parse_int(v, &iv)) {
                int lyr = (iv >= 1 && iv <= 3) ? (iv - 1) : iv;
                tr->layer = (u8)(lyr < 0 ? 0 : lyr > 2 ? 2 : lyr);
            } else if (lc_str_ieq(k, "tile") && parse_int(v, &iv)) {
                tr->tile_id = (u16)(iv < 0 ? 0 : iv > 0x3FF ? 0x3FF : iv);
            } else if (lc_str_ieq(k, "offset") && parse_float_array(v, arr, 2) == 2) {
                tr->offset_x = arr[0]; tr->offset_y = arr[1];
            } else if (lc_str_ieq(k, "scale") && parse_float(v, &fv)) {
                tr->scale = fv;
            } else if (lc_str_ieq(k, "min_row") && parse_int(v, &iv)) {
                tr->min_row = (u8)(iv < 0 ? 0 : iv > 63 ? 63 : iv);
            } else if (lc_str_ieq(k, "casts_shadows") && parse_bool(v, &bv)) {
                tr->casts_shadows = bv;
            } else if (lc_str_ieq(k, "only_when")) {
                parse_string(v, tr->only_when, sizeof tr->only_when);
            }
        } else if (sec == SEC_PROP_SHADOW && out->prop_shadow_count > 0) {
            PropShadow *ps = &out->prop_shadows[out->prop_shadow_count - 1];
            if (lc_str_ieq(k, "x") && parse_float(v, &fv)) {
                ps->wx = fv;
            } else if (lc_str_ieq(k, "y") && parse_float(v, &fv)) {
                ps->wy = fv;
            } else if (lc_str_ieq(k, "pos") && parse_float_array(v, arr, 2) == 2) {
                ps->wx = arr[0]; ps->wy = arr[1];
            } else if (lc_str_ieq(k, "rx") && parse_float(v, &fv)) {
                ps->rx = fv;
            } else if (lc_str_ieq(k, "ry") && parse_float(v, &fv)) {
                ps->ry = fv;
            } else if (lc_str_ieq(k, "height") && parse_float(v, &fv)) {
                ps->height = fv;
            } else if (lc_str_ieq(k, "opacity_scale") && parse_float(v, &fv)) {
                ps->opacity_scale = fv;
            } else if (lc_str_ieq(k, "only_when")) {
                parse_string(v, ps->only_when, sizeof ps->only_when);
            }
        } else if (sec == SEC_BLOCKER && out->blocker_count > 0) {
            LightBlocker *bl = &out->blockers[out->blocker_count - 1];
            if (lc_str_ieq(k, "name") || lc_str_ieq(k, "label")) {
                parse_string(v, bl->name, sizeof bl->name);
            } else if (lc_str_ieq(k, "x0") && parse_float(v, &fv)) {
                bl->x0 = fv;
            } else if (lc_str_ieq(k, "y0") && parse_float(v, &fv)) {
                bl->y0 = fv;
            } else if (lc_str_ieq(k, "x1") && parse_float(v, &fv)) {
                bl->x1 = fv;
            } else if (lc_str_ieq(k, "y1") && parse_float(v, &fv)) {
                bl->y1 = fv;
            } else if (lc_str_ieq(k, "p0") && parse_float_array(v, arr, 2) == 2) {
                bl->x0 = arr[0]; bl->y0 = arr[1];
            } else if (lc_str_ieq(k, "p1") && parse_float_array(v, arr, 2) == 2) {
                bl->x1 = arr[0]; bl->y1 = arr[1];
            } else if (lc_str_ieq(k, "opacity") && parse_float(v, &fv)) {
                bl->opacity = fv;
            } else if (lc_str_ieq(k, "softness") && parse_float(v, &fv)) {
                bl->softness = fv;
            } else if (lc_str_ieq(k, "only_when")) {
                parse_string(v, bl->only_when, sizeof bl->only_when);
            }
        } else if (sec == SEC_STATE && out->state_count > 0) {
            LightingState *st = &out->states[out->state_count - 1];
            char tval[64];
            if (lc_str_ieq(k, "id")) {
                parse_string(v, st->id, sizeof st->id);
            } else if (lc_str_ieq(k, "label") || lc_str_ieq(k, "name")) {
                parse_string(v, st->label, sizeof st->label);
            } else if (lc_str_ieq(k, "transition") && parse_float(v, &fv)) {
                st->transition = fv;
            } else if (lc_str_ieq(k, "when_tile")) {
                if (parse_inline_table_kv(v, "tile", tval, sizeof tval) && parse_int(tval, &iv)) {
                    st->has_when_tile = true;
                    st->tile_id = (u16)(iv < 0 ? 0 : iv > 0x3FF ? 0x3FF : iv);
                    if (parse_inline_table_kv(v, "layer", tval, sizeof tval) && parse_int(tval, &iv)) {
                        int lyr = (iv >= 1 && iv <= 3) ? (iv - 1) : iv;
                        st->tile_layer = (u8)(lyr < 0 ? 0 : lyr > 2 ? 2 : lyr);
                    }
                    if (parse_inline_table_kv(v, "min_row", tval, sizeof tval) && parse_int(tval, &iv)) {
                        st->tile_min_row = (u8)(iv < 0 ? 0 : iv > 63 ? 63 : iv);
                    }
                    if (parse_inline_table_kv(v, "col", tval, sizeof tval) && parse_int(tval, &iv)) {
                        st->tile_col = (int8_t)(iv < 0 ? -1 : iv > 63 ? 63 : iv);
                    }
                    if (parse_inline_table_kv(v, "row", tval, sizeof tval) && parse_int(tval, &iv)) {
                        st->tile_row = (int8_t)(iv < 0 ? -1 : iv > 63 ? 63 : iv);
                    }
                    if (parse_inline_table_kv(v, "absent", tval, sizeof tval) && parse_bool(tval, &bv)) {
                        st->tile_absent = bv;
                    }
                }
            } else if (lc_str_ieq(k, "when_flag")) {
                if (parse_inline_table_kv(v, "addr", tval, sizeof tval) && parse_int(tval, &iv)) {
                    st->has_when_flag = true;
                    st->flag_addr = (u16)(iv < 0 ? 0 : iv > 511 ? 511 : iv);
                    if (parse_inline_table_kv(v, "mask", tval, sizeof tval) && parse_int(tval, &iv)) {
                        st->flag_mask = (u8)(iv & 0xFF);
                    }
                    if (parse_inline_table_kv(v, "equals", tval, sizeof tval) && parse_int(tval, &iv)) {
                        st->has_flag_equals = true;
                        st->flag_equals = (u8)(iv & 0xFF);
                    }
                    if (parse_inline_table_kv(v, "clear", tval, sizeof tval) && parse_bool(tval, &bv)) {
                        st->flag_clear = bv;
                    }
                    if (parse_inline_table_kv(v, "min", tval, sizeof tval) && parse_int(tval, &iv)) {
                        st->has_flag_min = true;
                        st->flag_min = (u8)(iv < 0 ? 0 : iv > 255 ? 255 : iv);
                    }
                    if (parse_inline_table_kv(v, "max", tval, sizeof tval) && parse_int(tval, &iv)) {
                        st->has_flag_max = true;
                        st->flag_max = (u8)(iv < 0 ? 0 : iv > 255 ? 255 : iv);
                    }
                }
            } else if (lc_str_ieq(k, "when_scroll_x") && parse_float_array(v, arr, 2) == 2) {
                st->has_when_scroll_x = true;
                st->scroll_x_min = arr[0];
                st->scroll_x_max = arr[1];
            } else if (lc_str_ieq(k, "when_scroll_y") && parse_float_array(v, arr, 2) == 2) {
                st->has_when_scroll_y = true;
                st->scroll_y_min = arr[0];
                st->scroll_y_max = arr[1];
            } else if (lc_str_ieq(k, "preset")) {
                char pid[32];
                if (parse_string(v, pid, sizeof pid)) {
                    int idx = lighting_config_find_preset(pid);
                    if (idx >= 0) {
                        lighting_state_apply_preset(st, idx);
                    }
                }
            } else if (lc_str_ieq(k, "ambient") && parse_float_array(v, arr, 3) == 3) {
                st->ambient_r = arr[0]; st->ambient_g = arr[1]; st->ambient_b = arr[2];
                st->mood_mask |= LIGHT_MOOD_AMBIENT;
            } else if (lc_str_ieq(k, "dir_color") && parse_float_array(v, arr, 3) == 3) {
                st->dir_r = arr[0]; st->dir_g = arr[1]; st->dir_b = arr[2];
                st->mood_mask |= LIGHT_MOOD_DIR_COLOR;
            } else if (lc_str_ieq(k, "dir_intensity") && parse_float(v, &fv)) {
                st->dir_intensity = fv;
                st->mood_mask |= LIGHT_MOOD_DIR_INTENSITY;
            } else if (lc_str_ieq(k, "dir_angle") && parse_float(v, &fv)) {
                st->dir_angle = fv;
                st->mood_mask |= LIGHT_MOOD_DIR_ANGLE;
            } else if (lc_str_ieq(k, "dir_shadow_scale") && parse_float(v, &fv)) {
                st->dir_shadow_scale = fv;
                st->mood_mask |= LIGHT_MOOD_DIR_SHADOW_SCL;
            } else if (lc_str_ieq(k, "warmth_lift") && parse_float(v, &fv)) {
                st->warmth_lift = fv;
                st->mood_mask |= LIGHT_MOOD_WARMTH_LIFT;
            } else if (lc_str_ieq(k, "shadow_style")) {
                st->shadow_style = parse_shadow_style(v, st->shadow_style);
                st->mood_mask |= LIGHT_MOOD_SHADOW_STYLE;
            } else if (lc_str_ieq(k, "shadow_opacity") && parse_float(v, &fv)) {
                st->shadow_opacity = fv;
                st->mood_mask |= LIGHT_MOOD_SHADOW_OPACITY;
            } else if (lc_str_ieq(k, "shadow_length") && parse_float(v, &fv)) {
                st->shadow_length = fv;
                st->mood_mask |= LIGHT_MOOD_SHADOW_LENGTH;
            } else if (lc_str_ieq(k, "shadow_softness") && parse_float(v, &fv)) {
                st->shadow_softness = fv;
                st->mood_mask |= LIGHT_MOOD_SHADOW_SOFTNESS;
            } else if (lc_str_ieq(k, "rim_strength") && parse_float(v, &fv)) {
                st->rim_strength = fv;
                st->mood_mask |= LIGHT_MOOD_RIM_STRENGTH;
            } else if (lc_str_ieq(k, "body_shade") && parse_float(v, &fv)) {
                st->body_shade = fv;
                st->mood_mask |= LIGHT_MOOD_BODY_SHADE;
            } else if (lc_str_ieq(k, "contact_ao") && parse_float(v, &fv)) {
                st->contact_ao = fv;
                st->mood_mask |= LIGHT_MOOD_CONTACT_AO;
            } else if (lc_str_ieq(k, "cloud_shadow") && parse_float(v, &fv)) {
                st->cloud_shadow = fv;
                st->mood_mask |= LIGHT_MOOD_CLOUD_SHADOW;
            } else if (lc_str_ieq(k, "water_shimmer") && parse_float(v, &fv)) {
                st->water_shimmer = fv;
                st->mood_mask |= LIGHT_MOOD_WATER_SHIMMER;
            } else if (lc_str_ieq(k, "canopy_dapple") && parse_float(v, &fv)) {
                st->canopy_dapple = fv;
                st->mood_mask |= LIGHT_MOOD_CANOPY_DAPPLE;
            }
        } else if (sec == SEC_PARTICLE && out->emitter_count > 0) {
            int ei = out->emitter_count - 1;
            ParticleEmitter *em = &out->emitters[ei];
            if (lc_str_ieq(k, "kind") || lc_str_ieq(k, "type")) {
                int nk = parse_particle_kind(v, em->kind);
                ParticleEmitter saved = *em;
                apply_particle_kind_defaults(em, nk);
                if (em_set_mask[ei] & (1u << 0)) { em->r = saved.r; em->g = saved.g; em->b = saved.b; }
                if (em_set_mask[ei] & (1u << 1)) em->rate = saved.rate;
                if (em_set_mask[ei] & (1u << 2)) em->size = saved.size;
                if (em_set_mask[ei] & (1u << 3)) em->speed = saved.speed;
                if (em_set_mask[ei] & (1u << 4)) em->life = saved.life;
                if (em_set_mask[ei] & (1u << 5)) em->alpha = saved.alpha;
            } else if (lc_str_ieq(k, "x") && parse_float(v, &fv)) {
                em->wx = fv;
            } else if (lc_str_ieq(k, "y") && parse_float(v, &fv)) {
                em->wy = fv;
            } else if (lc_str_ieq(k, "spread") && parse_float_array(v, arr, 2) == 2) {
                em->spread_x = arr[0]; em->spread_y = arr[1];
            } else if (lc_str_ieq(k, "spread_x") && parse_float(v, &fv)) {
                em->spread_x = fv;
            } else if (lc_str_ieq(k, "spread_y") && parse_float(v, &fv)) {
                em->spread_y = fv;
            } else if (lc_str_ieq(k, "z_layer")) {
                char zb[24];
                if (parse_string(v, zb, sizeof zb)) {
                    if (lc_str_ieq(zb, "behind") || lc_str_ieq(zb, "bg2")) em->z_layer = PARTICLE_Z_BEHIND;
                    else if (lc_str_ieq(zb, "floor") || lc_str_ieq(zb, "under")) em->z_layer = PARTICLE_Z_FLOOR;
                    else if (lc_str_ieq(zb, "front") || lc_str_ieq(zb, "over")) em->z_layer = PARTICLE_Z_FRONT;
                    else em->z_layer = PARTICLE_Z_AUTO;
                }
            } else if (lc_str_ieq(k, "ceiling") && parse_float(v, &fv)) {
                em->ceiling = fv;
            } else if (lc_str_ieq(k, "exclude") && parse_float_array(v, arr, 3) == 3) {
                em->excl_x = arr[0]; em->excl_y = arr[1]; em->excl_r = arr[2];
            } else if (lc_str_ieq(k, "color") && parse_float_array(v, arr, 3) == 3) {
                em->r = arr[0]; em->g = arr[1]; em->b = arr[2];
                em_set_mask[ei] |= (1u << 0);
            } else if (lc_str_ieq(k, "rate") && parse_float(v, &fv)) {
                em->rate = fv;
                em_set_mask[ei] |= (1u << 1);
            } else if (lc_str_ieq(k, "size") && parse_float(v, &fv)) {
                em->size = fv;
                em_set_mask[ei] |= (1u << 2);
            } else if (lc_str_ieq(k, "speed") && parse_float(v, &fv)) {
                em->speed = fv;
                em_set_mask[ei] |= (1u << 3);
            } else if (lc_str_ieq(k, "life") && parse_float(v, &fv)) {
                em->life = fv;
                em_set_mask[ei] |= (1u << 4);
            } else if (lc_str_ieq(k, "alpha") && parse_float(v, &fv)) {
                em->alpha = fv;
                em_set_mask[ei] |= (1u << 5);
            } else if (lc_str_ieq(k, "fade_scroll_y") && parse_float_array(v, arr, 2) == 2) {
                em->fade_scroll_y0 = arr[0];
                em->fade_scroll_y1 = arr[1];
            } else if (lc_str_ieq(k, "only_when")) {
                parse_string(v, em->only_when, sizeof em->only_when);
            }
        }
    }
    toml_reader_close(&tr);

    /* Graceful forward-compat fallback: for any parsed [[sources]] entry that matches a built-in
       source name, any key omitted by an older TOML silently inherits its factory default. */
    if (cleared_sources) {
        for (int i = 0; i < out->source_count; i++) {
            if (src_has_preset[i]) continue;
            int fi = lighting_scene_find_source(&factory_snap, out->sources[i].name);
            if (fi < 0) continue;
            const LightSourceTuning *fs = &factory_snap.sources[fi];
            LightSourceTuning *ds = &out->sources[i];
            u64 m = src_set_mask[i];
            if (!(m & (1u << 0)))  { ds->r = fs->r; ds->g = fs->g; ds->b = fs->b; }
            if (!(m & (1u << 1)))  { ds->core_r = fs->core_r; ds->core_g = fs->core_g; ds->core_b = fs->core_b; }
            if (!(m & (1u << 2)))  ds->radius = fs->radius;
            if (!(m & (1u << 3)))  ds->inner_radius = fs->inner_radius;
            if (!(m & (1u << 4)))  ds->intensity = fs->intensity;
            if (!(m & (1u << 5)))  ds->falloff = fs->falloff;
            if (!(m & (1u << 6)))  ds->flicker_amt = fs->flicker_amt;
            if (!(m & (1u << 7)))  ds->core_intensity = fs->core_intensity;
            if (!(m & (1u << 8)))  ds->floor_up = fs->floor_up;
            if (!(m & (1u << 9)))  ds->bg_only = fs->bg_only;
            if (!(m & (1u << 10))) ds->sigil_glow = fs->sigil_glow;
            if (!(m & (1u << 11))) ds->shape = fs->shape;
            if (!(m & (1u << 12))) ds->dir_angle = fs->dir_angle;
            if (!(m & (1u << 13))) ds->cone_deg = fs->cone_deg;
            if (!(m & (1u << 14))) ds->width = fs->width;
            if (!(m & (1u << 15))) ds->shaft_strength = fs->shaft_strength;
            if (!(m & (1u << 19))) ds->shaft_contrast = fs->shaft_contrast;
            if (!(m & (1u << 20))) ds->shaft_streaks = fs->shaft_streaks;
            if (!(m & (1u << 23))) lc_copy_str(ds->shaft_profile, sizeof ds->shaft_profile, fs->shaft_profile);
            if (!(m & (1u << 24))) lc_copy_str(ds->shaft_secondary, sizeof ds->shaft_secondary, fs->shaft_secondary);
            if (!(m & (1u << 25))) ds->shaft_motion = fs->shaft_motion;
            if (!(m & (1u << 26))) ds->shaft_blur = fs->shaft_blur;
            if (!(m & (1u << 27))) ds->shaft_gobo = fs->shaft_gobo;
            if (!(m & (1u << 28))) ds->shaft_uv_scale = fs->shaft_uv_scale;
            if (!(m & (1u << 29))) ds->shaft_uv_offset = fs->shaft_uv_offset;
            if (!(m & (1ULL << 30))) ds->shaft_mirror = fs->shaft_mirror;
            if (!(m & (1ULL << 31))) lc_copy_str(ds->gobo_profile, sizeof ds->gobo_profile, fs->gobo_profile);
            if (!(m & (1ULL << 32))) ds->gobo_start = fs->gobo_start;
            if (!(m & (1ULL << 33))) ds->gobo_end = fs->gobo_end;
            if (!(m & (1ULL << 34))) ds->gobo_width = fs->gobo_width;
            if (!(m & (1ULL << 38))) ds->gobo_angle = fs->gobo_angle;
            if (!(m & (1ULL << 39))) ds->gobo_offset_x = fs->gobo_offset_x;
            if (!(m & (1ULL << 35))) ds->gobo_capture_source = fs->gobo_capture_source;
            if (!(m & (1ULL << 36))) {
                ds->gobo_capture_x = fs->gobo_capture_x;
                ds->gobo_capture_y = fs->gobo_capture_y;
                ds->gobo_capture_w = fs->gobo_capture_w;
                ds->gobo_capture_h = fs->gobo_capture_h;
            }
            if (!(m & (1ULL << 37))) ds->gobo_capture_threshold = fs->gobo_capture_threshold;
            if (!(m & (1u << 16))) {
                ds->has_particles = fs->has_particles;
                ds->particle_kind = fs->particle_kind;
            }
            if (!(m & (1u << 17))) ds->particle_rate = fs->particle_rate;
            if (!(m & (1u << 18))) ds->particle_alpha = fs->particle_alpha;
            if (!(m & (1u << 21))) ds->particle_swirl = fs->particle_swirl;
            if (!(m & (1u << 22))) ds->particle_pulse = fs->particle_pulse;
        }
    }
    for (int i = 0; i < out->source_count; i++) {
        if (out->sources[i].cone_deg <= 0.0f && out->sources[i].width <= 0.0f) {
            out->sources[i].dir_angle = 90.0f;
            out->sources[i].cone_deg = 55.0f;
            out->sources[i].width = 24.0f;
        }
    }
    lc_sanitize_scene(out);
    /* Enforce pure-reference or detach: any preset-backed source with manual overrides
       that diverge from its template cleanly detaches into a standalone custom source. */
    for (int i = 0; i < out->source_count; i++) {
        lighting_source_detach_if_modified(&out->sources[i]);
    }
}

/* ---- TOML Writers (Clean, Human-Readable, Shareable) ---- */

static float nz(float v)
{
    return fabsf(v) < 1e-6f ? 0.0f : v;
}

/* Preserves leading # comment lines at the top of an existing scene TOML so [SAVE] does
   not strip hand-written scene descriptions, while keeping save->load->save byte-identical. */
static bool read_leading_comments(const char *path, char *out, size_t cap)
{
    if (path == NULL || out == NULL || cap < 2) {
        return false;
    }
    out[0] = '\0';
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        return false;
    }
    size_t used = 0;
    bool has_comment = false;
    bool first_line = true;
    char line[512];
    while (fgets(line, sizeof line, f) != NULL) {
        char *p = first_line ? skip_bom(line) : line;
        first_line = false;
        const char *t = p;
        while (*t == ' ' || *t == '\t') {
            t++;
        }
        if (*t == '#') {
            has_comment = true;
        } else if (*t != '\n' && *t != '\r' && *t != '\0') {
            break;
        }
        size_t len = strlen(p);
        while (len > 0 && (p[len - 1] == '\r' || p[len - 1] == '\n')) {
            len--;
        }
        if (used + len + 2 >= cap) {
            break;
        }
        memcpy(out + used, p, len);
        used += len;
        out[used++] = '\n';
        out[used] = '\0';
    }
    fclose(f);
    if (!has_comment) {
        out[0] = '\0';
        return false;
    }
    while (used > 1 && out[used - 1] == '\n' && out[used - 2] == '\n') {
        out[--used] = '\0';
    }
    return true;
}

bool lighting_config_save_global(void)
{
    lighting_config_init();
    lc_sanitize_global(&lc_store.live_global);
    lc_ensure_dirs();

    char path[1100];
    snprintf(path, sizeof path, "%s/global.toml", lc_store.resolved_dir);
    FILE *f = fopen(path, "w");
    if (f == NULL) {
        fprintf(stderr, "lighting: failed to write %s (%s)\n", path, strerror(errno));
        return false;
    }
    fprintf(f,
            "# Global lighting settings & master multipliers for Chrono Trigger.\n"
            "# Delete this file or click [RESET] in the Lighting Editor [F9] to restore defaults.\n\n"
            "[global]\n"
            "schema_version = \"%s\"\n"
            "shadow_style = \"%s\"\n"
            "shadow_strength = %.2f\n"
            "rim_scale = %.2f\n"
            "light_scale = %.2f\n"
            "ambient_lift = %.2f\n"
            "default_preset = \"%s\"\n",
            lc_store.live_global.schema_version,
            lc_store.live_global.shadow_style == NSHVC_SHADOW_OVAL ? "oval" : "sprite",
            nz(lc_store.live_global.shadow_strength),
            nz(lc_store.live_global.rim_scale),
            nz(lc_store.live_global.light_scale),
            nz(lc_store.live_global.ambient_lift),
            lc_store.live_global.default_preset);
    fclose(f);
    lc_refresh_watch_sig();
    fprintf(stderr, "lighting: saved %s\n", path);
    return true;
}

static void make_slug(const char *name, char *out, size_t cap)
{
    size_t n = 0;
    bool prev_sep = true;
    for (; *name && n + 1 < cap; name++) {
        unsigned char c = (unsigned char)*name;
        if (isalnum(c)) {
            out[n++] = (char)tolower(c);
            prev_sep = false;
        } else if (!prev_sep && n + 1 < cap) {
            out[n++] = '_';
            prev_sep = true;
        }
    }
    while (n > 0 && out[n - 1] == '_') {
        n--;
    }
    out[n] = '\0';
}

bool lighting_config_save_scene(const LightingScene *in)
{
    lighting_config_init();
    LightingScene sc = *in;
    lc_sanitize_scene(&sc);
    lc_ensure_dirs();

    char path[1200];
    if (!lc_find_scene_file(sc.place, path, sizeof path)) {
        char slug[40];
        make_slug(sc.name, slug, sizeof slug);
        if (slug[0] != '\0' && strncmp(slug, "place_0x", 8) != 0) {
            snprintf(path, sizeof path, "%s/scenes/0x%03X_%s.toml",
                     lc_store.resolved_dir, (unsigned)sc.place, slug);
        } else {
            snprintf(path, sizeof path, "%s/scenes/0x%03X.toml",
                     lc_store.resolved_dir, (unsigned)sc.place);
        }
    }

    char header_comments[2048];
    bool has_header = read_leading_comments(path, header_comments, sizeof header_comments);

    FILE *f = fopen(path, "w");
    if (f == NULL) {
        fprintf(stderr, "lighting: failed to write %s (%s)\n", path, strerror(errno));
        return false;
    }

    if (has_header) {
        fprintf(f, "%s\n", header_comments);
    } else {
        fprintf(f,
                "# Chrono Trigger Lighting Scene - Place 0x%03X (%s)\n"
                "# Place in lighting/scenes/ to share. Click [RESET] in-game to restore defaults.\n\n",
                (unsigned)sc.place, sc.name);
    }

    fprintf(f,
            "[scene]\n"
            "name = \"%s\"\n"
            "preset = \"%s\"\n",
            sc.name, sc.preset_id[0] ? sc.preset_id : "1000ad_outdoor");
    {
        int pidx = lighting_config_find_preset(sc.preset_id);
        const LightingPreset *pp = pidx >= 0 ? lighting_config_preset_at(pidx) : NULL;
        if (sc.indoor || (pp != NULL && pp->indoor != sc.indoor)) {
            fprintf(f, "indoor = %s\n", sc.indoor ? "true" : "false");
        }
    }
    if (sc.shadow_bg2_only) {
        fprintf(f, "shadow_layers = \"bg2\"\n");
    }
    fprintf(f,
            "ambient = [%.2f, %.2f, %.2f]\n"
            "dir_color = [%.2f, %.2f, %.2f]\n"
            "dir_intensity = %.2f\n"
            "dir_angle = %.1f\n"
            "dir_shadow_scale = %.2f\n"
            "warmth_lift = %.2f\n"
            "shadow_style = \"%s\"\n"
            "shadow_opacity = %.2f\n"
            "shadow_length = %.2f\n"
            "shadow_softness = %.2f\n"
            "rim_strength = %.2f\n"
            "body_shade = %.2f\n"
            "contact_ao = %.2f\n",
            nz(sc.ambient_r), nz(sc.ambient_g), nz(sc.ambient_b),
            nz(sc.dir_r), nz(sc.dir_g), nz(sc.dir_b),
            nz(sc.dir_intensity), nz(sc.dir_angle), nz(sc.dir_shadow_scale), nz(sc.warmth_lift),
            sc.shadow_style == NSHVC_SHADOW_OVAL ? "oval" : "sprite",
            nz(sc.shadow_opacity), nz(sc.shadow_length), nz(sc.shadow_softness),
            nz(sc.rim_strength), nz(sc.body_shade), nz(sc.contact_ao));
    if (sc.cloud_shadow > 0.005f) {
        fprintf(f, "cloud_shadow = %.2f\n", nz(sc.cloud_shadow));
    }
    if (sc.water_shimmer > 0.005f) {
        fprintf(f, "water_shimmer = %.2f\n", nz(sc.water_shimmer));
    }
    if (sc.canopy_dapple > 0.005f) {
        fprintf(f, "canopy_dapple = %.2f\n", nz(sc.canopy_dapple));
    }

    for (int i = 0; i < sc.state_count; i++) {
        const LightingState *st = &sc.states[i];
        fprintf(f,
                "\n[[states]]\n"
                "id = \"%s\"\n"
                "label = \"%s\"\n"
                "transition = %.2f\n",
                st->id, st->label, st->transition);
        if (st->has_when_tile) {
            fprintf(f, "when_tile = { layer = %u, tile = 0x%03X",
                    (unsigned)(st->tile_layer + 1), (unsigned)st->tile_id);
            if (st->tile_min_row > 0) {
                fprintf(f, ", min_row = %u", (unsigned)st->tile_min_row);
            }
            if (st->tile_col >= 0) {
                fprintf(f, ", col = %d", (int)st->tile_col);
            }
            if (st->tile_row >= 0) {
                fprintf(f, ", row = %d", (int)st->tile_row);
            }
            if (st->tile_absent) {
                fprintf(f, ", absent = true");
            }
            fprintf(f, " }\n");
        }
        if (st->has_when_flag) {
            fprintf(f, "when_flag = { addr = 0x%03X, mask = 0x%02X",
                    (unsigned)st->flag_addr, (unsigned)st->flag_mask);
            if (st->has_flag_equals) {
                fprintf(f, ", equals = 0x%02X", (unsigned)st->flag_equals);
            }
            if (st->flag_clear) {
                fprintf(f, ", clear = true");
            }
            if (st->has_flag_min) {
                fprintf(f, ", min = 0x%02X", (unsigned)st->flag_min);
            }
            if (st->has_flag_max) {
                fprintf(f, ", max = 0x%02X", (unsigned)st->flag_max);
            }
            fprintf(f, " }\n");
        }
        if (st->has_when_scroll_x) {
            fprintf(f, "when_scroll_x = [%.1f, %.1f]\n", st->scroll_x_min, st->scroll_x_max);
        }
        if (st->has_when_scroll_y) {
            fprintf(f, "when_scroll_y = [%.1f, %.1f]\n", st->scroll_y_min, st->scroll_y_max);
        }
        if (st->preset_id[0] != '\0') {
            fprintf(f, "preset = \"%s\"\n", st->preset_id);
        }
        if (st->mood_mask & LIGHT_MOOD_AMBIENT) {
            fprintf(f, "ambient = [%.2f, %.2f, %.2f]\n", st->ambient_r, st->ambient_g, st->ambient_b);
        }
        if (st->mood_mask & LIGHT_MOOD_DIR_COLOR) {
            fprintf(f, "dir_color = [%.2f, %.2f, %.2f]\n", st->dir_r, st->dir_g, st->dir_b);
        }
        if (st->mood_mask & LIGHT_MOOD_DIR_INTENSITY) {
            fprintf(f, "dir_intensity = %.2f\n", st->dir_intensity);
        }
        if (st->mood_mask & LIGHT_MOOD_DIR_ANGLE) {
            fprintf(f, "dir_angle = %.1f\n", st->dir_angle);
        }
        if (st->mood_mask & LIGHT_MOOD_DIR_SHADOW_SCL) {
            fprintf(f, "dir_shadow_scale = %.2f\n", st->dir_shadow_scale);
        }
        if (st->mood_mask & LIGHT_MOOD_WARMTH_LIFT) {
            fprintf(f, "warmth_lift = %.2f\n", st->warmth_lift);
        }
        if (st->mood_mask & LIGHT_MOOD_SHADOW_STYLE) {
            fprintf(f, "shadow_style = \"%s\"\n",
                    st->shadow_style == NSHVC_SHADOW_OVAL ? "oval" : "sprite");
        }
        if (st->mood_mask & LIGHT_MOOD_SHADOW_OPACITY) {
            fprintf(f, "shadow_opacity = %.2f\n", st->shadow_opacity);
        }
        if (st->mood_mask & LIGHT_MOOD_SHADOW_LENGTH) {
            fprintf(f, "shadow_length = %.2f\n", st->shadow_length);
        }
        if (st->mood_mask & LIGHT_MOOD_SHADOW_SOFTNESS) {
            fprintf(f, "shadow_softness = %.2f\n", st->shadow_softness);
        }
        if (st->mood_mask & LIGHT_MOOD_RIM_STRENGTH) {
            fprintf(f, "rim_strength = %.2f\n", st->rim_strength);
        }
        if (st->mood_mask & LIGHT_MOOD_BODY_SHADE) {
            fprintf(f, "body_shade = %.2f\n", st->body_shade);
        }
        if (st->mood_mask & LIGHT_MOOD_CONTACT_AO) {
            fprintf(f, "contact_ao = %.2f\n", st->contact_ao);
        }
        if (st->mood_mask & LIGHT_MOOD_CLOUD_SHADOW) {
            fprintf(f, "cloud_shadow = %.2f\n", st->cloud_shadow);
        }
        if (st->mood_mask & LIGHT_MOOD_WATER_SHIMMER) {
            fprintf(f, "water_shimmer = %.2f\n", st->water_shimmer);
        }
        if (st->mood_mask & LIGHT_MOOD_CANOPY_DAPPLE) {
            fprintf(f, "canopy_dapple = %.2f\n", st->canopy_dapple);
        }
    }

    for (int i = 0; i < sc.source_count; i++) {
        const LightSourceTuning *s = &sc.sources[i];
        int ti = s->preset_id[0] != '\0' ? lighting_config_find_light_template(s->preset_id) : -1;
        if (ti >= 0 && lighting_source_matches_template(s, lighting_config_light_template_at(ti))) {
            const LightTemplate *lt = lighting_config_light_template_at(ti);
            fprintf(f,
                    "\n[[sources]]\n"
                    "name = \"%s\"\n"
                    "preset = \"%s\"\n",
                    s->name, lt->id);
            continue;
        }
        fprintf(f,
                "\n[[sources]]\n"
                "name = \"%s\"\n"
                "type = \"%s\"\n"
                "color = [%.2f, %.2f, %.2f]\n"
                "core_color = [%.2f, %.2f, %.2f]\n"
                "radius = %.1f\n"
                "inner_radius = %.1f\n"
                "intensity = %.2f\n"
                "falloff = %.2f\n"
                "flicker_amt = %.2f\n"
                "core_intensity = %.2f\n",
                s->name, light_shape_name(s->shape),
                nz(s->r), nz(s->g), nz(s->b), nz(s->core_r), nz(s->core_g), nz(s->core_b),
                nz(s->radius), nz(s->inner_radius), nz(s->intensity), nz(s->falloff),
                nz(s->flicker_amt), nz(s->core_intensity));
        if (s->shape != NSHVC_LIGHT_POINT) {
            fprintf(f, "angle = %.1f\ncone = %.1f\n", nz(s->dir_angle), nz(s->cone_deg));
            if (s->shape == NSHVC_LIGHT_AREA) {
                fprintf(f, "width = %.1f\n", nz(s->width));
            }
            if (s->shaft_strength > 0.005f || s->shaft_gobo > 0.005f) {
                fprintf(f, "shaft = %.2f\nshaft_contrast = %.2f\n",
                        nz(s->shaft_strength), nz(s->shaft_contrast));
                if (s->shaft_profile[0] == '\0' || lc_str_ieq(s->shaft_profile, "fluted")) {
                    fprintf(f, "shaft_streaks = %.1f\n", nz(s->shaft_streaks));
                } else {
                    fprintf(f, "shaft_profile = \"%s\"\n", s->shaft_profile);
                }
                if (s->shaft_secondary[0] != '\0') {
                    fprintf(f, "shaft_secondary = \"%s\"\n", s->shaft_secondary);
                }
                if (s->shaft_motion != LIGHT_SHAFT_MOTION_AUTO) {
                    fprintf(f, "shaft_motion = \"%s\"\n", shaft_motion_name(s->shaft_motion));
                }
                if (fabsf(s->shaft_blur - 0.45f) > 0.005f) {
                    fprintf(f, "shaft_blur = %.2f\n", nz(s->shaft_blur));
                }
                if (s->shaft_gobo > 0.005f) {
                    fprintf(f, "shaft_gobo = %.2f\n", nz(s->shaft_gobo));
                }
                if (fabsf(s->shaft_uv_scale - 1.0f) > 0.005f) {
                    fprintf(f, "shaft_scale = %.2f\n", nz(s->shaft_uv_scale));
                }
                if (s->shaft_uv_offset > 0.005f) {
                    fprintf(f, "shaft_offset = %.2f\n", nz(s->shaft_uv_offset));
                }
                if (s->shaft_mirror) {
                    fprintf(f, "shaft_mirror = true\n");
                }
                if (s->gobo_profile[0] != '\0' && !lc_str_ieq(s->gobo_profile, "none")) {
                    fprintf(f, "gobo_profile = \"%s\"\n", s->gobo_profile);
                }
                if (s->gobo_start > 0.005f) {
                    fprintf(f, "gobo_start = %.2f\n", nz(s->gobo_start));
                }
                if (s->gobo_end > 0.005f && s->gobo_end < 0.995f) {
                    fprintf(f, "gobo_end = %.2f\n", nz(s->gobo_end));
                }
                if (s->gobo_width > 0.05f && fabsf(s->gobo_width - 1.0f) > 0.005f) {
                    fprintf(f, "gobo_width = %.2f\n", nz(s->gobo_width));
                }
                if (fabsf(s->gobo_angle) > 0.05f) {
                    fprintf(f, "gobo_angle = %.1f\n", nz(s->gobo_angle));
                }
                if (fabsf(s->gobo_offset_x) > 0.05f) {
                    fprintf(f, "gobo_offset_x = %.1f\n", nz(s->gobo_offset_x));
                }
                if (s->gobo_capture_w >= 2.0f && s->gobo_capture_h >= 2.0f) {
                    fprintf(f, "gobo_capture_rect = [%.1f, %.1f, %.1f, %.1f]\n",
                            nz(s->gobo_capture_x), nz(s->gobo_capture_y),
                            nz(s->gobo_capture_w), nz(s->gobo_capture_h));
                    if (s->gobo_capture_source != LIGHT_GOBO_CAP_NONE &&
                        s->gobo_capture_source != LIGHT_GOBO_CAP_BG) {
                        fprintf(f, "gobo_capture_source = \"%s\"\n",
                                gobo_capture_source_name(s->gobo_capture_source));
                    }
                    if (fabsf(s->gobo_capture_threshold - 0.22f) > 0.005f) {
                        fprintf(f, "gobo_capture_threshold = %.2f\n", nz(s->gobo_capture_threshold));
                    }
                }
            }
        }
        if (s->has_particles) {
            fprintf(f, "particles = \"%s\"\nparticle_rate = %.1f\nparticle_alpha = %.2f\n"
                       "particle_swirl = %.2f\nparticle_pulse = %.2f\n",
                    particle_kind_name(s->particle_kind), nz(s->particle_rate), nz(s->particle_alpha),
                    nz(s->particle_swirl), nz(s->particle_pulse));
        }
        if (s->floor_up)   fprintf(f, "floor_up = true\n");
        if (s->sigil_glow) fprintf(f, "sigil_glow = true\n");
        if (s->bg_only)    fprintf(f, "bg_only = true\n");
    }

    for (int i = 0; i < sc.light_count; i++) {
        const PlacedLight *pl = &sc.lights[i];
        fprintf(f,
                "\n[[lights]]\n"
                "source = \"%s\"\n"
                "x = %.1f\n"
                "y = %.1f\n"
                "casts_shadows = %s\n",
                pl->source_name, pl->wx, pl->wy, pl->casts_shadows ? "true" : "false");
        if (fabsf(pl->radius_scale - 1.0f) > 0.005f) {
            fprintf(f, "radius_scale = %.2f\n", pl->radius_scale);
        }
        if (fabsf(pl->intensity_scale - 1.0f) > 0.005f) {
            fprintf(f, "intensity_scale = %.2f\n", pl->intensity_scale);
        }
        if (pl->phase > 0.005f) {
            fprintf(f, "phase = %.2f\n", pl->phase);
        }
        if (pl->has_angle) {
            fprintf(f, "angle = %.1f\n", nz(pl->dir_angle));
        }
        if (pl->has_shaft_mirror) {
            fprintf(f, "shaft_mirror = %s\n", pl->shaft_mirror ? "true" : "false");
        }
        if (pl->has_shaft_offset) {
            fprintf(f, "shaft_offset = %.2f\n", nz(pl->shaft_uv_offset));
        }
        if (pl->has_gobo_capture) {
            fprintf(f, "gobo_capture_rect = [%.1f, %.1f, %.1f, %.1f]\n",
                    nz(pl->gobo_capture_x), nz(pl->gobo_capture_y),
                    nz(pl->gobo_capture_w), nz(pl->gobo_capture_h));
        }
        if (pl->has_gobo_angle) {
            fprintf(f, "gobo_angle = %.1f\n", nz(pl->gobo_angle));
        }
        if (pl->has_gobo_offset) {
            fprintf(f, "gobo_offset_x = %.1f\n", nz(pl->gobo_offset_x));
        }
        if (pl->fade_scroll_y0 > pl->fade_scroll_y1) {
            fprintf(f, "fade_scroll_y = [%.1f, %.1f]\n", pl->fade_scroll_y0, pl->fade_scroll_y1);
        }
        if (pl->jitter) {
            fprintf(f, "jitter = true\n");
        }
        if (pl->only_when[0] != '\0') {
            fprintf(f, "only_when = \"%s\"\n", pl->only_when);
        }
    }

    for (int i = 0; i < sc.tile_rule_count; i++) {
        const TileLightRule *tr = &sc.tile_rules[i];
        fprintf(f,
                "\n[[tile_lights]]\n"
                "source = \"%s\"\n"
                "layer = %u\n"
                "tile = 0x%03X\n"
                "offset = [%.1f, %.1f]\n"
                "scale = %.2f\n"
                "min_row = %u\n"
                "casts_shadows = %s\n",
                tr->source_name, (unsigned)(tr->layer + 1), (unsigned)tr->tile_id,
                tr->offset_x, tr->offset_y, tr->scale, (unsigned)tr->min_row,
                tr->casts_shadows ? "true" : "false");
        if (tr->only_when[0] != '\0') {
            fprintf(f, "only_when = \"%s\"\n", tr->only_when);
        }
    }

    for (int i = 0; i < sc.prop_shadow_count; i++) {
        const PropShadow *ps = &sc.prop_shadows[i];
        fprintf(f,
                "\n[[prop_shadows]]\n"
                "x = %.1f\n"
                "y = %.1f\n"
                "rx = %.1f\n"
                "ry = %.1f\n"
                "height = %.1f\n"
                "opacity_scale = %.2f\n",
                ps->wx, ps->wy, ps->rx, ps->ry, ps->height, ps->opacity_scale);
        if (ps->only_when[0] != '\0') {
            fprintf(f, "only_when = \"%s\"\n", ps->only_when);
        }
    }

    for (int i = 0; i < sc.blocker_count; i++) {
        const LightBlocker *bl = &sc.blockers[i];
        fprintf(f,
                "\n[[blockers]]\n"
                "name = \"%s\"\n"
                "x0 = %.1f\n"
                "y0 = %.1f\n"
                "x1 = %.1f\n"
                "y1 = %.1f\n",
                bl->name, nz(bl->x0), nz(bl->y0), nz(bl->x1), nz(bl->y1));
        if (fabsf(bl->opacity - 1.0f) > 0.005f) {
            fprintf(f, "opacity = %.2f\n", nz(bl->opacity));
        }
        if (fabsf(bl->softness - 6.0f) > 0.05f) {
            fprintf(f, "softness = %.1f\n", nz(bl->softness));
        }
        if (bl->only_when[0] != '\0') {
            fprintf(f, "only_when = \"%s\"\n", bl->only_when);
        }
    }

    for (int i = 0; i < sc.emitter_count; i++) {
        const ParticleEmitter *em = &sc.emitters[i];
        fprintf(f,
                "\n[[particles]]\n"
                "kind = \"%s\"\n"
                "x = %.1f\n"
                "y = %.1f\n"
                "spread = [%.1f, %.1f]\n"
                "color = [%.2f, %.2f, %.2f]\n"
                "rate = %.1f\n"
                "size = %.2f\n"
                "speed = %.2f\n"
                "life = %.2f\n"
                "alpha = %.2f\n",
                particle_kind_name(em->kind), em->wx, em->wy, em->spread_x, em->spread_y,
                em->r, em->g, em->b, em->rate, em->size, em->speed, em->life, em->alpha);
        if (em->fade_scroll_y0 > em->fade_scroll_y1) {
            fprintf(f, "fade_scroll_y = [%.1f, %.1f]\n", em->fade_scroll_y0, em->fade_scroll_y1);
        }
        if (em->z_layer == PARTICLE_Z_BEHIND) {
            fprintf(f, "z_layer = \"behind\"\n");
        } else if (em->z_layer == PARTICLE_Z_FLOOR) {
            fprintf(f, "z_layer = \"floor\"\n");
        } else if (em->z_layer == PARTICLE_Z_FRONT) {
            fprintf(f, "z_layer = \"front\"\n");
        }
        if (em->ceiling > 0.5f) {
            fprintf(f, "ceiling = %.1f\n", em->ceiling);
        }
        if (em->excl_r > 0.5f) {
            fprintf(f, "exclude = [%.1f, %.1f, %.1f]\n", em->excl_x, em->excl_y, em->excl_r);
        }
        if (em->only_when[0] != '\0') {
            fprintf(f, "only_when = \"%s\"\n", em->only_when);
        }
    }

    fclose(f);
    lc_refresh_watch_sig();
    fprintf(stderr, "lighting: saved %s\n", path);
    return true;
}
