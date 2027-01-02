/*
 * lighting_config.c: lighting config registry, guardrail sanitizers, directory resolution,
 * cross-platform hot-reload watcher, query APIs, and lighting.h CLI/init facade.
 */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "lighting/lighting.h"
#include "lighting/lighting_config_internal.h"

/* ---- Shared Registry & Private Runtime State ---- */

LightingConfigStore lc_store;

static bool config_initialized;
static bool editor_mode_flag;
static char custom_dir[1024];
static u64 watch_sig;
static int watch_countdown;

/* ---- Guardrail Clamping & String Helpers ---- */

float lc_clampf_safe(float v, float lo, float hi, float fallback)
{
    if (!isfinite(v)) {
        return fallback;
    }
    return v < lo ? lo : v > hi ? hi : v;
}

void lc_copy_str(char *dst, size_t cap, const char *src)
{
    if (cap == 0) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    size_t n = strlen(src);
    if (n >= cap) {
        n = cap - 1;
    }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

bool lc_str_ieq(const char *a, const char *b)
{
    if (a == NULL || b == NULL) {
        return false;
    }
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return false;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

int lc_parse_era_index(const char *s)
{
    if (s == NULL || s[0] == '\0') return LIGHT_ERA_COMMON;
    if (lc_str_ieq(s, "1000ad") || lc_str_ieq(s, "1000") || lc_str_ieq(s, "present")) return LIGHT_ERA_1000AD;
    if (lc_str_ieq(s, "600ad")  || lc_str_ieq(s, "600")  || lc_str_ieq(s, "middle"))  return LIGHT_ERA_600AD;
    if (lc_str_ieq(s, "2300ad") || lc_str_ieq(s, "2300") || lc_str_ieq(s, "future"))  return LIGHT_ERA_2300AD;
    if (lc_str_ieq(s, "65mbc")  || lc_str_ieq(s, "prehistory"))                        return LIGHT_ERA_65MBC;
    if (lc_str_ieq(s, "12000bc") || lc_str_ieq(s, "12kbc") || lc_str_ieq(s, "zeal"))   return LIGHT_ERA_12KBC;
    if (lc_str_ieq(s, "eot") || lc_str_ieq(s, "end_of_time"))                          return LIGHT_ERA_EOT;
    return LIGHT_ERA_COMMON;
}

void lc_sanitize_global(LightingGlobal *g)
{
    if (g->schema_version[0] == '\0') {
        lc_copy_str(g->schema_version, sizeof g->schema_version, LIGHTING_SCHEMA_VERSION);
    }
    g->shadow_style = (g->shadow_style == NSHVC_SHADOW_OVAL) ? NSHVC_SHADOW_OVAL : NSHVC_SHADOW_SPRITE;
    g->shadow_strength = lc_clampf_safe(g->shadow_strength, 0.0f, 2.0f, 1.0f);
    g->rim_scale = lc_clampf_safe(g->rim_scale, 0.0f, 2.0f, 1.0f);
    g->light_scale = lc_clampf_safe(g->light_scale, 0.0f, 2.0f, 1.0f);
    g->ambient_lift = lc_clampf_safe(g->ambient_lift, -0.25f, 0.50f, 0.0f);
    if (g->default_preset[0] == '\0') {
        lc_copy_str(g->default_preset, sizeof g->default_preset, "1000ad_outdoor");
    }
}

void lc_sanitize_preset(LightingPreset *p)
{
    p->ambient_r = lc_clampf_safe(p->ambient_r, 0.0f, 1.0f, 0.76f);
    p->ambient_g = lc_clampf_safe(p->ambient_g, 0.0f, 1.0f, 0.78f);
    p->ambient_b = lc_clampf_safe(p->ambient_b, 0.0f, 1.0f, 0.84f);
    p->dir_r = lc_clampf_safe(p->dir_r, 0.0f, 1.0f, 1.0f);
    p->dir_g = lc_clampf_safe(p->dir_g, 0.0f, 1.0f, 0.95f);
    p->dir_b = lc_clampf_safe(p->dir_b, 0.0f, 1.0f, 0.84f);
    p->dir_intensity = lc_clampf_safe(p->dir_intensity, 0.0f, 1.5f, 0.25f);
    p->dir_angle = fmodf(lc_clampf_safe(p->dir_angle, -720.0f, 720.0f, 245.0f), 360.0f);
    if (p->dir_angle < 0.0f) {
        p->dir_angle += 360.0f;
    }
    p->dir_shadow_scale = lc_clampf_safe(p->dir_shadow_scale, 0.30f, 2.5f, 1.0f);
    p->warmth_lift = lc_clampf_safe(p->warmth_lift, 0.0f, 1.0f, 0.0f);
    p->shadow_style = (p->shadow_style == NSHVC_SHADOW_OVAL) ? NSHVC_SHADOW_OVAL : NSHVC_SHADOW_SPRITE;
    p->shadow_opacity = lc_clampf_safe(p->shadow_opacity, 0.0f, 1.0f, 0.55f);
    p->shadow_length = lc_clampf_safe(p->shadow_length, 0.40f, 2.5f, 1.0f);
    p->shadow_softness = lc_clampf_safe(p->shadow_softness, 0.0f, 1.0f, 0.45f);
    p->rim_strength = lc_clampf_safe(p->rim_strength, 0.0f, 1.5f, 0.35f);
    p->body_shade = lc_clampf_safe(p->body_shade, 0.0f, 1.0f, 0.45f);
    p->contact_ao = lc_clampf_safe(p->contact_ao, 0.0f, 1.0f, 0.45f);
    p->canopy_dapple = lc_clampf_safe(p->canopy_dapple, 0.0f, 1.0f, 0.0f);
}

void lc_sanitize_source(LightSourceTuning *s)
{
    if (s->name[0] == '\0') {
        lc_copy_str(s->name, sizeof s->name, "LIGHT");
    }
    if (s->shape < NSHVC_LIGHT_POINT || s->shape > NSHVC_LIGHT_AREA) {
        s->shape = NSHVC_LIGHT_POINT;
    }
    s->r = lc_clampf_safe(s->r, 0.0f, 1.0f, 1.0f);
    s->g = lc_clampf_safe(s->g, 0.0f, 1.0f, 0.6f);
    s->b = lc_clampf_safe(s->b, 0.0f, 1.0f, 0.2f);
    s->core_r = lc_clampf_safe(s->core_r, 0.0f, 1.0f, 1.0f);
    s->core_g = lc_clampf_safe(s->core_g, 0.0f, 1.0f, 0.85f);
    s->core_b = lc_clampf_safe(s->core_b, 0.0f, 1.0f, 0.5f);
    s->radius = lc_clampf_safe(s->radius, 8.0f, 260.0f, 64.0f);
    float inner_hi = s->radius * 0.85f;
    if (inner_hi > 80.0f) inner_hi = 80.0f;
    s->inner_radius = lc_clampf_safe(s->inner_radius, 0.0f, inner_hi, 6.0f);
    s->intensity = lc_clampf_safe(s->intensity, 0.0f, 4.0f, 1.5f);
    s->falloff = lc_clampf_safe(s->falloff, 0.40f, 4.0f, 1.8f);
    s->flicker_amt = lc_clampf_safe(s->flicker_amt, 0.0f, 2.5f, 0.0f);
    s->core_intensity = lc_clampf_safe(s->core_intensity, 0.0f, 3.0f, 0.0f);
    s->dir_angle = fmodf(lc_clampf_safe(s->dir_angle, -720.0f, 720.0f, 90.0f), 360.0f);
    if (s->dir_angle < 0.0f) {
        s->dir_angle += 360.0f;
    }
    s->cone_deg = lc_clampf_safe(s->cone_deg, 10.0f, 85.0f, s->shape == NSHVC_LIGHT_AREA ? 65.0f : 45.0f);
    s->width = lc_clampf_safe(s->width, 4.0f, 120.0f, 28.0f);
    s->shaft_strength = lc_clampf_safe(s->shaft_strength, 0.0f, 1.0f, 0.0f);
    s->shaft_contrast = (s->shaft_contrast > 0.0f || s->shaft_strength > 0.0f)
                      ? lc_clampf_safe(s->shaft_contrast, 0.0f, 1.0f, 0.72f) : 0.72f;
    s->shaft_streaks = (s->shaft_streaks > 0.5f)
                     ? lc_clampf_safe(s->shaft_streaks, 2.0f, 10.0f, 4.0f) : 4.0f;
    if (s->shaft_profile[0] == '\0') {
        lc_copy_str(s->shaft_profile, sizeof s->shaft_profile, "fluted");
    }
    if (s->shaft_motion < LIGHT_SHAFT_MOTION_AUTO || s->shaft_motion > NSHVC_SHAFT_MOTION_SWELL) {
        s->shaft_motion = LIGHT_SHAFT_MOTION_AUTO;
    }
    s->shaft_blur = lc_clampf_safe(s->shaft_blur, 0.0f, 1.0f, 0.45f);
    s->shaft_gobo = lc_clampf_safe(s->shaft_gobo, 0.0f, 1.0f, 0.0f);
    s->shaft_uv_scale = (s->shaft_uv_scale > 0.01f)
                      ? lc_clampf_safe(s->shaft_uv_scale, 0.25f, 4.0f, 1.0f) : 1.0f;
    if (!isfinite(s->shaft_uv_offset)) {
        s->shaft_uv_offset = 0.0f;
    } else {
        s->shaft_uv_offset = fmodf(s->shaft_uv_offset, 1.0f);
        if (s->shaft_uv_offset < 0.0f) s->shaft_uv_offset += 1.0f;
    }
    s->gobo_start = lc_clampf_safe(s->gobo_start, 0.0f, 0.98f, 0.0f);
    s->gobo_end = (s->gobo_end > s->gobo_start + 0.02f)
                ? lc_clampf_safe(s->gobo_end, 0.02f, 1.0f, 1.0f) : 1.0f;
    s->gobo_width = (s->gobo_width > 0.05f)
                  ? lc_clampf_safe(s->gobo_width, 0.25f, 4.0f, 1.0f) : 1.0f;
    s->gobo_angle = lc_clampf_safe(s->gobo_angle, -90.0f, 90.0f, 0.0f);
    s->gobo_offset_x = lc_clampf_safe(s->gobo_offset_x, -128.0f, 128.0f, 0.0f);
    if (s->gobo_capture_source < LIGHT_GOBO_CAP_NONE || s->gobo_capture_source > LIGHT_GOBO_CAP_BG_SPRITES) {
        s->gobo_capture_source = LIGHT_GOBO_CAP_NONE;
    }
    s->gobo_capture_w = lc_clampf_safe(s->gobo_capture_w, 0.0f, 128.0f, 0.0f);
    s->gobo_capture_h = lc_clampf_safe(s->gobo_capture_h, 0.0f, 128.0f, 0.0f);
    if (s->gobo_capture_w >= 2.0f && s->gobo_capture_h >= 2.0f && s->gobo_capture_source == LIGHT_GOBO_CAP_NONE) {
        s->gobo_capture_source = LIGHT_GOBO_CAP_BG;
    }
    s->gobo_capture_threshold = (s->gobo_capture_threshold > 0.001f)
                              ? lc_clampf_safe(s->gobo_capture_threshold, 0.0f, 0.90f, 0.22f)
                              : 0.22f;
    if (s->has_particles) {
        if (s->particle_kind < PARTICLE_EMBERS || s->particle_kind > PARTICLE_ERA_SNOW) {
            s->particle_kind = PARTICLE_DUST;
        }
        s->particle_rate = lc_clampf_safe(s->particle_rate, 0.3f, 20.0f, 2.4f);
        s->particle_alpha = lc_clampf_safe(s->particle_alpha, 0.08f, 1.0f, 0.72f);
        s->particle_swirl = lc_clampf_safe(s->particle_swirl, 0.0f, 2.5f, 1.00f);
        s->particle_pulse = lc_clampf_safe(s->particle_pulse, 0.0f, 1.0f, 0.75f);
    } else {
        s->particle_kind = PARTICLE_DUST;
        s->particle_rate = 0.0f;
        s->particle_alpha = 0.0f;
        s->particle_swirl = 1.00f;
        s->particle_pulse = 0.75f;
    }
}

void lc_sanitize_light_template(LightTemplate *lt)
{
    lt->era_index = lc_parse_era_index(lt->era);
    lc_sanitize_source(&lt->tuning);
}

static float smoothstep01_lc(float x)
{
    if (x <= 0.0f) return 0.0f;
    if (x >= 1.0f) return 1.0f;
    return x * x * (3.0f - 2.0f * x);
}

void lc_sanitize_shaft_profile(ShaftProfileDef *p)
{
    if (p->id[0] == '\0') {
        lc_copy_str(p->id, sizeof p->id, "profile");
    }
    if (p->label[0] == '\0') {
        lc_copy_str(p->label, sizeof p->label, p->id);
    }
    p->edge_softness = lc_clampf_safe(p->edge_softness, 0.0f, 0.15f, 0.015f);
    if (p->default_motion < NSHVC_SHAFT_MOTION_NONE || p->default_motion > NSHVC_SHAFT_MOTION_SWELL) {
        p->default_motion = NSHVC_SHAFT_MOTION_NONE;
    }
    if (p->span_count < 0) p->span_count = 0;
    if (p->span_count > LIGHT_SHAFT_SPANS_MAX) p->span_count = LIGHT_SHAFT_SPANS_MAX;
    for (int i = 0; i < p->span_count; i++) {
        ShaftProfileSpan *sp = &p->spans[i];
        sp->u0 = lc_clampf_safe(sp->u0, 0.0f, 1.0f, 0.0f);
        sp->u1 = lc_clampf_safe(sp->u1, 0.0f, 1.0f, 1.0f);
        if (sp->u1 < sp->u0) {
            float tmp = sp->u0;
            sp->u0 = sp->u1;
            sp->u1 = tmp;
        }
        sp->alpha = lc_clampf_safe(sp->alpha, 0.0f, 1.0f, 1.0f);
        sp->r = lc_clampf_safe(sp->r, 0.0f, 1.0f, 1.0f);
        sp->g = lc_clampf_safe(sp->g, 0.0f, 1.0f, 1.0f);
        sp->b = lc_clampf_safe(sp->b, 0.0f, 1.0f, 1.0f);
    }
}

void lc_upload_shaft_profiles(void)
{
    uint32_t rgba[NSHVC_SHAFT_PROFILE_WIDTH];
    for (int slot = 1; slot < lc_store.shaft_profile_count && slot < NSHVC_SHAFT_PROFILES_MAX; slot++) {
        const ShaftProfileDef *p = &lc_store.shaft_profiles[slot];
        float soft = p->edge_softness > 0.002f ? p->edge_softness : 0.002f;
        for (int x = 0; x < NSHVC_SHAFT_PROFILE_WIDTH; x++) {
            float u = ((float)x + 0.5f) / (float)NSHVC_SHAFT_PROFILE_WIDTH;
            float a_out = 0.0f;
            float wa = 0.0f, r_acc = 0.0f, g_acc = 0.0f, b_acc = 0.0f;
            for (int si = 0; si < p->span_count; si++) {
                const ShaftProfileSpan *sp = &p->spans[si];
                float dl = smoothstep01_lc((u - (sp->u0 - soft)) / (2.0f * soft));
                float dr = smoothstep01_lc(((sp->u1 + soft) - u) / (2.0f * soft));
                float cov = dl * dr;
                if (p->wrap) {
                    /* Seam-wrap coverage near 0 and 1 for seamless drifting profiles. */
                    float dl_p = smoothstep01_lc(((u + 1.0f) - (sp->u0 - soft)) / (2.0f * soft));
                    float dr_p = smoothstep01_lc(((sp->u1 + soft) - (u + 1.0f)) / (2.0f * soft));
                    float dl_m = smoothstep01_lc(((u - 1.0f) - (sp->u0 - soft)) / (2.0f * soft));
                    float dr_m = smoothstep01_lc(((sp->u1 + soft) - (u - 1.0f)) / (2.0f * soft));
                    float c_p = dl_p * dr_p;
                    float c_m = dl_m * dr_m;
                    if (c_p > cov) cov = c_p;
                    if (c_m > cov) cov = c_m;
                }
                if (cov <= 0.001f) {
                    continue;
                }
                float w = cov * sp->alpha;
                if (w > a_out) a_out = w;
                wa += w;
                r_acc += w * sp->r;
                g_acc += w * sp->g;
                b_acc += w * sp->b;
            }
            float rr = wa > 1e-4f ? r_acc / wa : 1.0f;
            float gg = wa > 1e-4f ? g_acc / wa : 1.0f;
            float bb = wa > 1e-4f ? b_acc / wa : 1.0f;
            uint32_t au = (uint32_t)(lc_clampf_safe(a_out, 0.0f, 1.0f, 0.0f) * 255.0f + 0.5f);
            uint32_t ru = (uint32_t)(lc_clampf_safe(rr,    0.0f, 1.0f, 1.0f) * 255.0f + 0.5f);
            uint32_t gu = (uint32_t)(lc_clampf_safe(gg,    0.0f, 1.0f, 1.0f) * 255.0f + 0.5f);
            uint32_t bu = (uint32_t)(lc_clampf_safe(bb,    0.0f, 1.0f, 1.0f) * 255.0f + 0.5f);
            rgba[x] = (au << 24) | (ru << 16) | (gu << 8) | bu;
        }
        nshvc_lighting_shaft_profile_set((uint8_t)slot, rgba, NSHVC_SHAFT_PROFILE_WIDTH,
                                         p->wrap ? NSHVC_SHAFT_PROFILE_WRAP : 0u);
    }
}

void lc_sanitize_gobo(GoboDef *g)
{
    if (g->id[0] == '\0') {
        lc_copy_str(g->id, sizeof g->id, "gobo");
    }
    if (g->label[0] == '\0') {
        lc_copy_str(g->label, sizeof g->label, g->id);
    }
    g->kind = (g->kind == LIGHT_GOBO_KIND_MOSAIC) ? LIGHT_GOBO_KIND_MOSAIC : LIGHT_GOBO_KIND_GRID;
    if (g->cols < 1) g->cols = 1;
    if (g->cols > 12) g->cols = 12;
    if (g->rows < 1) g->rows = 1;
    if (g->rows > 12) g->rows = 12;
    g->arch = lc_clampf_safe(g->arch, 0.0f, 0.80f, 0.0f);
    g->mullion = lc_clampf_safe(g->mullion, 0.0f, 0.50f, 0.12f);
    g->transom = lc_clampf_safe(g->transom, 0.0f, 0.50f, 0.12f);
    g->border = lc_clampf_safe(g->border, 0.0f, 0.40f, 0.06f);
    g->edge_softness = lc_clampf_safe(g->edge_softness, 0.0f, 0.20f, 0.03f);
    g->r = lc_clampf_safe(g->r, 0.0f, 1.0f, 1.0f);
    g->g = lc_clampf_safe(g->g, 0.0f, 1.0f, 1.0f);
    g->b = lc_clampf_safe(g->b, 0.0f, 1.0f, 1.0f);
    if (g->palette_count < 0) g->palette_count = 0;
    if (g->palette_count > LIGHT_GOBO_PALETTE_MAX) g->palette_count = LIGHT_GOBO_PALETTE_MAX;
    for (int i = 0; i < g->palette_count; i++) {
        for (int c = 0; c < 4; c++) {
            g->pal_rgba[i][c] = lc_clampf_safe(g->pal_rgba[i][c], 0.0f, 1.0f, c == 0 ? 0.0f : 1.0f);
        }
    }
    if (g->row_count < 0) g->row_count = 0;
    if (g->row_count > LIGHT_GOBO_ROWS_MAX) g->row_count = LIGHT_GOBO_ROWS_MAX;
}

static float gobo_arch_cov(float u, float v, float arch, float soft)
{
    if (arch <= 0.001f || v >= arch) {
        return 1.0f;
    }
    /* Pointed Gothic arch narrowing smoothly from full width at v = arch to apex at (0.5, 0.0). */
    float t = v / arch; /* 0 at apex, 1 at springing line */
    float half_w = 0.5f * sqrtf(t * (2.0f - t) * 0.55f + t * 0.45f);
    float d = fabsf(u - 0.5f);
    float edge = soft > 0.005f ? soft : 0.015f;
    return 1.0f - smoothstep01_lc((d - (half_w - edge)) / (2.0f * edge));
}

void lc_upload_gobos(void)
{
    uint32_t rgba[NSHVC_GOBO_SIZE * NSHVC_GOBO_SIZE];
    for (int slot = 1; slot < lc_store.gobo_count && slot < LIGHT_GOBOS_MAX; slot++) {
        const GoboDef *g = &lc_store.gobos[slot];
        float soft = g->edge_softness > 0.004f ? g->edge_softness : 0.004f;
        for (int y = 0; y < NSHVC_GOBO_SIZE; y++) {
            float v = ((float)y + 0.5f) / (float)NSHVC_GOBO_SIZE;
            for (int x = 0; x < NSHVC_GOBO_SIZE; x++) {
                float u = ((float)x + 0.5f) / (float)NSHVC_GOBO_SIZE;
                float a = 0.0f, rr = 1.0f, gg = 1.0f, bb = 1.0f;
                float arch_m = gobo_arch_cov(u, v, g->arch, soft * 0.8f);
                if (g->kind == LIGHT_GOBO_KIND_MOSAIC && g->row_count > 0) {
                    int ri = (int)floorf(v * (float)g->row_count);
                    if (ri >= g->row_count) ri = g->row_count - 1;
                    const char *row_str = g->grid_rows[ri];
                    int rlen = (int)strlen(row_str);
                    if (rlen > 0) {
                        int ci = (int)floorf(u * (float)rlen);
                        if (ci >= rlen) ci = rlen - 1;
                        char ch = row_str[ci];
                        for (int pi = 0; pi < g->palette_count; pi++) {
                            if (g->pal_key[pi] == ch) {
                                a  = g->pal_rgba[pi][0] * arch_m;
                                rr = g->pal_rgba[pi][1];
                                gg = g->pal_rgba[pi][2];
                                bb = g->pal_rgba[pi][3];
                                break;
                            }
                        }
                    }
                } else {
                    /* Parametric grid window with optional outer frame, Gothic arch, mullions, and transoms. */
                    float b = g->border;
                    float m = arch_m;
                    if (b > 0.001f) {
                        float bx = smoothstep01_lc((u - (b - soft)) / (2.0f * soft))
                                 * smoothstep01_lc(((1.0f - b + soft) - u) / (2.0f * soft));
                        float by = smoothstep01_lc((v - (b * 0.6f - soft)) / (2.0f * soft))
                                 * smoothstep01_lc(((1.0f - b + soft) - v) / (2.0f * soft));
                        m *= bx * by;
                        if (g->arch > 0.001f && v < g->arch) {
                            m = fminf(m, gobo_arch_cov(u, v + b * 0.5f, g->arch, soft * 0.8f));
                        }
                    }
                    float u_in = b < 0.45f ? (u - b) / (1.0f - 2.0f * b) : 0.5f;
                    float v_in = b < 0.45f ? (v - b * 0.5f) / (1.0f - 1.5f * b) : 0.5f;
                    float fx = u_in * (float)g->cols;
                    float fy = v_in * (float)g->rows;
                    float cx = fx - floorf(fx);
                    float cy = fy - floorf(fy);
                    float hm = g->mullion * 0.5f;
                    float ht = g->transom * 0.5f;
                    float ms = soft * (float)g->cols;
                    float ts = soft * (float)g->rows;
                    float open_x = (g->cols > 1 && g->mullion > 0.001f)
                                 ? smoothstep01_lc((cx - (hm - ms)) / (2.0f * ms))
                                 * smoothstep01_lc(((1.0f - hm + ms) - cx) / (2.0f * ms))
                                 : 1.0f;
                    float open_y = (g->rows > 1 && g->transom > 0.001f)
                                 ? smoothstep01_lc((cy - (ht - ts)) / (2.0f * ts))
                                 * smoothstep01_lc(((1.0f - ht + ts) - cy) / (2.0f * ts))
                                 : 1.0f;
                    a = m * open_x * open_y;
                    rr = g->r;
                    gg = g->g;
                    bb = g->b;
                }
                if (a < 0.004f) {
                    rr = gg = bb = 1.0f;
                }
                uint32_t au = (uint32_t)(lc_clampf_safe(a,  0.0f, 1.0f, 0.0f) * 255.0f + 0.5f);
                uint32_t ru = (uint32_t)(lc_clampf_safe(rr, 0.0f, 1.0f, 1.0f) * 255.0f + 0.5f);
                uint32_t gu = (uint32_t)(lc_clampf_safe(gg, 0.0f, 1.0f, 1.0f) * 255.0f + 0.5f);
                uint32_t bu = (uint32_t)(lc_clampf_safe(bb, 0.0f, 1.0f, 1.0f) * 255.0f + 0.5f);
                rgba[y * NSHVC_GOBO_SIZE + x] = (au << 24) | (ru << 16) | (gu << 8) | bu;
            }
        }
        nshvc_lighting_gobo_set((uint8_t)slot, rgba, NSHVC_GOBO_SIZE, NSHVC_GOBO_SIZE, 0u);
    }
}

void lc_sanitize_state(LightingState *st, int index)
{
    if (st->id[0] == '\0') {
        snprintf(st->id, sizeof st->id, "state_%d", index + 1);
    }
    if (st->label[0] == '\0') {
        lc_copy_str(st->label, sizeof st->label, st->id);
    }
    st->transition = lc_clampf_safe(st->transition, 0.0f, 10.0f, 0.30f);

    if (st->tile_layer > 2) st->tile_layer = 1;
    if (st->tile_id > 0x3FFu) st->tile_id = 0x3FFu;
    if (st->tile_min_row > 63) st->tile_min_row = 63;
    if (st->tile_col < -1) st->tile_col = -1;
    if (st->tile_col > 63) st->tile_col = 63;
    if (st->tile_row < -1) st->tile_row = -1;
    if (st->tile_row > 63) st->tile_row = 63;

    if (st->flag_addr >= 512u) st->flag_addr = 511u;
    if (st->flag_mask == 0) st->flag_mask = 0xFFu;

    st->scroll_x_min = lc_clampf_safe(st->scroll_x_min, -1024.0f, 8192.0f, 0.0f);
    st->scroll_x_max = lc_clampf_safe(st->scroll_x_max, -1024.0f, 8192.0f, 0.0f);
    if (st->scroll_x_min > st->scroll_x_max) {
        float tmp = st->scroll_x_min;
        st->scroll_x_min = st->scroll_x_max;
        st->scroll_x_max = tmp;
    }
    st->scroll_y_min = lc_clampf_safe(st->scroll_y_min, -1024.0f, 8192.0f, 0.0f);
    st->scroll_y_max = lc_clampf_safe(st->scroll_y_max, -1024.0f, 8192.0f, 0.0f);
    if (st->scroll_y_min > st->scroll_y_max) {
        float tmp = st->scroll_y_min;
        st->scroll_y_min = st->scroll_y_max;
        st->scroll_y_max = tmp;
    }

    st->ambient_r = lc_clampf_safe(st->ambient_r, 0.0f, 1.0f, 0.50f);
    st->ambient_g = lc_clampf_safe(st->ambient_g, 0.0f, 1.0f, 0.50f);
    st->ambient_b = lc_clampf_safe(st->ambient_b, 0.0f, 1.0f, 0.50f);
    st->dir_r = lc_clampf_safe(st->dir_r, 0.0f, 1.0f, 1.0f);
    st->dir_g = lc_clampf_safe(st->dir_g, 0.0f, 1.0f, 0.95f);
    st->dir_b = lc_clampf_safe(st->dir_b, 0.0f, 1.0f, 0.84f);
    st->dir_intensity = lc_clampf_safe(st->dir_intensity, 0.0f, 1.5f, 0.0f);
    st->dir_angle = fmodf(lc_clampf_safe(st->dir_angle, -720.0f, 720.0f, 245.0f), 360.0f);
    if (st->dir_angle < 0.0f) {
        st->dir_angle += 360.0f;
    }
    st->dir_shadow_scale = lc_clampf_safe(st->dir_shadow_scale, 0.30f, 2.5f, 1.0f);
    st->warmth_lift = lc_clampf_safe(st->warmth_lift, 0.0f, 1.0f, 0.0f);
    st->shadow_style = (st->shadow_style == NSHVC_SHADOW_OVAL) ? NSHVC_SHADOW_OVAL : NSHVC_SHADOW_SPRITE;
    st->shadow_opacity = lc_clampf_safe(st->shadow_opacity, 0.0f, 1.0f, 0.55f);
    st->shadow_length = lc_clampf_safe(st->shadow_length, 0.40f, 2.5f, 1.0f);
    st->shadow_softness = lc_clampf_safe(st->shadow_softness, 0.0f, 1.0f, 0.45f);
    st->rim_strength = lc_clampf_safe(st->rim_strength, 0.0f, 1.5f, 0.35f);
    st->body_shade = lc_clampf_safe(st->body_shade, 0.0f, 1.0f, 0.45f);
    st->contact_ao = lc_clampf_safe(st->contact_ao, 0.0f, 1.0f, 0.45f);
    st->cloud_shadow = lc_clampf_safe(st->cloud_shadow, 0.0f, 1.0f, 0.0f);
    st->water_shimmer = lc_clampf_safe(st->water_shimmer, 0.0f, 1.0f, 0.0f);
    st->canopy_dapple = lc_clampf_safe(st->canopy_dapple, 0.0f, 1.0f, 0.0f);
}

void lc_sanitize_scene(LightingScene *sc)
{
    sc->ambient_r = lc_clampf_safe(sc->ambient_r, 0.0f, 1.0f, 0.76f);
    sc->ambient_g = lc_clampf_safe(sc->ambient_g, 0.0f, 1.0f, 0.78f);
    sc->ambient_b = lc_clampf_safe(sc->ambient_b, 0.0f, 1.0f, 0.84f);
    sc->dir_r = lc_clampf_safe(sc->dir_r, 0.0f, 1.0f, 1.0f);
    sc->dir_g = lc_clampf_safe(sc->dir_g, 0.0f, 1.0f, 0.95f);
    sc->dir_b = lc_clampf_safe(sc->dir_b, 0.0f, 1.0f, 0.84f);
    sc->dir_intensity = lc_clampf_safe(sc->dir_intensity, 0.0f, 1.5f, 0.25f);
    sc->dir_angle = fmodf(lc_clampf_safe(sc->dir_angle, -720.0f, 720.0f, 245.0f), 360.0f);
    if (sc->dir_angle < 0.0f) {
        sc->dir_angle += 360.0f;
    }
    sc->dir_shadow_scale = lc_clampf_safe(sc->dir_shadow_scale, 0.30f, 2.5f, 1.0f);
    sc->warmth_lift = lc_clampf_safe(sc->warmth_lift, 0.0f, 1.0f, 0.0f);
    sc->shadow_style = (sc->shadow_style == NSHVC_SHADOW_OVAL) ? NSHVC_SHADOW_OVAL : NSHVC_SHADOW_SPRITE;
    sc->shadow_opacity = lc_clampf_safe(sc->shadow_opacity, 0.0f, 1.0f, 0.55f);
    sc->shadow_length = lc_clampf_safe(sc->shadow_length, 0.40f, 2.5f, 1.0f);
    sc->shadow_softness = lc_clampf_safe(sc->shadow_softness, 0.0f, 1.0f, 0.45f);
    sc->rim_strength = lc_clampf_safe(sc->rim_strength, 0.0f, 1.5f, 0.35f);
    sc->body_shade = lc_clampf_safe(sc->body_shade, 0.0f, 1.0f, 0.45f);
    sc->contact_ao = lc_clampf_safe(sc->contact_ao, 0.0f, 1.0f, 0.45f);
    sc->cloud_shadow = lc_clampf_safe(sc->cloud_shadow, 0.0f, 1.0f, 0.0f);
    sc->water_shimmer = lc_clampf_safe(sc->water_shimmer, 0.0f, 1.0f, 0.0f);
    sc->canopy_dapple = lc_clampf_safe(sc->canopy_dapple, 0.0f, 1.0f, 0.0f);

    if (sc->source_count < 0) sc->source_count = 0;
    if (sc->source_count > LIGHT_GROUPS_MAX) sc->source_count = LIGHT_GROUPS_MAX;
    for (int i = 0; i < sc->source_count; i++) {
        lc_sanitize_source(&sc->sources[i]);
    }
    if (sc->light_count < 0) sc->light_count = 0;
    if (sc->light_count > LIGHT_PLACED_MAX) sc->light_count = LIGHT_PLACED_MAX;
    for (int i = 0; i < sc->light_count; i++) {
        PlacedLight *pl = &sc->lights[i];
        pl->wx = lc_clampf_safe(pl->wx, -512.0f, 4096.0f, 128.0f);
        pl->wy = lc_clampf_safe(pl->wy, -512.0f, 4096.0f, 128.0f);
        pl->radius_scale = lc_clampf_safe(pl->radius_scale, 0.1f, 3.0f, 1.0f);
        pl->intensity_scale = lc_clampf_safe(pl->intensity_scale, 0.0f, 3.0f, 1.0f);
        pl->phase = lc_clampf_safe(pl->phase, 0.0f, 100.0f, 0.0f);
        pl->fade_scroll_y0 = lc_clampf_safe(pl->fade_scroll_y0, -512.0f, 4096.0f, 0.0f);
        pl->fade_scroll_y1 = lc_clampf_safe(pl->fade_scroll_y1, -512.0f, 4096.0f, 0.0f);
        if (pl->has_angle) {
            pl->dir_angle = fmodf(lc_clampf_safe(pl->dir_angle, -720.0f, 720.0f, 90.0f), 360.0f);
            if (pl->dir_angle < 0.0f) {
                pl->dir_angle += 360.0f;
            }
        }
    }
    if (sc->tile_rule_count < 0) sc->tile_rule_count = 0;
    if (sc->tile_rule_count > LIGHT_TILE_RULES_MAX) sc->tile_rule_count = LIGHT_TILE_RULES_MAX;
    for (int i = 0; i < sc->tile_rule_count; i++) {
        TileLightRule *tr = &sc->tile_rules[i];
        if (tr->layer > 2) tr->layer = 1;
        tr->offset_x = lc_clampf_safe(tr->offset_x, -64.0f, 64.0f, 8.0f);
        tr->offset_y = lc_clampf_safe(tr->offset_y, -64.0f, 64.0f, 8.0f);
        tr->scale = lc_clampf_safe(tr->scale, 0.1f, 3.0f, 1.0f);
        if (tr->min_row > 63) tr->min_row = 63;
    }
    if (sc->prop_shadow_count < 0) sc->prop_shadow_count = 0;
    if (sc->prop_shadow_count > LIGHT_PROP_SHADOWS_MAX) sc->prop_shadow_count = LIGHT_PROP_SHADOWS_MAX;
    for (int i = 0; i < sc->prop_shadow_count; i++) {
        PropShadow *ps = &sc->prop_shadows[i];
        ps->wx = lc_clampf_safe(ps->wx, -512.0f, 4096.0f, 128.0f);
        ps->wy = lc_clampf_safe(ps->wy, -512.0f, 4096.0f, 128.0f);
        ps->rx = lc_clampf_safe(ps->rx, 2.0f, 64.0f, 10.0f);
        ps->ry = lc_clampf_safe(ps->ry, 2.0f, 32.0f, 5.0f);
        ps->height = lc_clampf_safe(ps->height, 4.0f, 96.0f, 28.0f);
        ps->opacity_scale = lc_clampf_safe(ps->opacity_scale, 0.0f, 1.5f, 0.85f);
    }
    if (sc->blocker_count < 0) sc->blocker_count = 0;
    if (sc->blocker_count > LIGHT_BLOCKERS_MAX) sc->blocker_count = LIGHT_BLOCKERS_MAX;
    for (int i = 0; i < sc->blocker_count; i++) {
        LightBlocker *bl = &sc->blockers[i];
        if (bl->name[0] == '\0') {
            snprintf(bl->name, sizeof bl->name, "WALL %d", i + 1);
        }
        bl->x0 = lc_clampf_safe(bl->x0, -512.0f, 4096.0f, 112.0f);
        bl->y0 = lc_clampf_safe(bl->y0, -512.0f, 4096.0f, 64.0f);
        bl->x1 = lc_clampf_safe(bl->x1, -512.0f, 4096.0f, 112.0f);
        bl->y1 = lc_clampf_safe(bl->y1, -512.0f, 4096.0f, 144.0f);
        bl->opacity = lc_clampf_safe(bl->opacity, 0.0f, 1.0f, 1.0f);
        bl->softness = lc_clampf_safe(bl->softness, 0.5f, 32.0f, 6.0f);
    }
    if (sc->state_count < 0) sc->state_count = 0;
    if (sc->state_count > LIGHT_STATES_MAX) sc->state_count = LIGHT_STATES_MAX;
    for (int i = 0; i < sc->state_count; i++) {
        lc_sanitize_state(&sc->states[i], i);
    }
    if (sc->emitter_count < 0) sc->emitter_count = 0;
    if (sc->emitter_count > LIGHT_EMITTERS_MAX) sc->emitter_count = LIGHT_EMITTERS_MAX;
    for (int i = 0; i < sc->emitter_count; i++) {
        ParticleEmitter *em = &sc->emitters[i];
        if (em->kind < PARTICLE_EMBERS || em->kind > PARTICLE_ERA_SNOW) {
            em->kind = PARTICLE_EMBERS;
        }
        em->wx = lc_clampf_safe(em->wx, -512.0f, 4096.0f, 128.0f);
        em->wy = lc_clampf_safe(em->wy, -512.0f, 4096.0f, 128.0f);
        em->spread_x = lc_clampf_safe(em->spread_x, 0.0f, 512.0f, 16.0f);
        em->spread_y = lc_clampf_safe(em->spread_y, 0.0f, 512.0f, 8.0f);
        em->r = lc_clampf_safe(em->r, 0.0f, 1.0f, 1.0f);
        em->g = lc_clampf_safe(em->g, 0.0f, 1.0f, 0.6f);
        em->b = lc_clampf_safe(em->b, 0.0f, 1.0f, 0.2f);
        em->rate = lc_clampf_safe(em->rate, 0.2f, 60.0f, 10.0f);
        em->size = lc_clampf_safe(em->size, 0.4f, 16.0f, 1.6f);
        em->speed = lc_clampf_safe(em->speed, 0.1f, 4.0f, 1.0f);
        em->life = lc_clampf_safe(em->life, 0.2f, 12.0f, 2.2f);
        em->alpha = lc_clampf_safe(em->alpha, 0.02f, 1.0f, 0.80f);
        em->fade_scroll_y0 = lc_clampf_safe(em->fade_scroll_y0, -512.0f, 4096.0f, 0.0f);
        em->fade_scroll_y1 = lc_clampf_safe(em->fade_scroll_y1, -512.0f, 4096.0f, 0.0f);
        if (em->z_layer < PARTICLE_Z_AUTO || em->z_layer > PARTICLE_Z_FRONT) {
            em->z_layer = PARTICLE_Z_AUTO;
        }
        em->ceiling = lc_clampf_safe(em->ceiling, 0.0f, 224.0f, 0.0f);
        em->excl_x = lc_clampf_safe(em->excl_x, -512.0f, 4096.0f, 0.0f);
        em->excl_y = lc_clampf_safe(em->excl_y, -512.0f, 4096.0f, 0.0f);
        em->excl_r = lc_clampf_safe(em->excl_r, 0.0f, 256.0f, 0.0f);
    }
}

/* ---- Cross-Platform Live Directory Watcher (FNV-1a mtime + size fingerprint) ---- */

static u64 fnv1a_u64(u64 h, u64 v)
{
    for (int i = 0; i < 8; i++) {
        h ^= (v & 0xFFu);
        h *= 1099511628211ULL;
        v >>= 8;
    }
    return h;
}

static u64 fnv1a_str(u64 h, const char *s)
{
    while (*s) {
        h ^= (u64)(unsigned char)*s++;
        h *= 1099511628211ULL;
    }
    return h;
}

static u64 file_stat_hash(const char *path)
{
    u64 h = 14695981039346656037ULL;
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fad)) {
        return 0;
    }
    h = fnv1a_u64(h, ((u64)fad.ftLastWriteTime.dwHighDateTime << 32) | fad.ftLastWriteTime.dwLowDateTime);
    h = fnv1a_u64(h, ((u64)fad.nFileSizeHigh << 32) | fad.nFileSizeLow);
#else
    struct stat st;
    if (stat(path, &st) != 0) {
        return 0;
    }
    h = fnv1a_u64(h, (u64)st.st_size);
    h = fnv1a_u64(h, (u64)st.st_mtime);
#if defined(__APPLE__)
    h = fnv1a_u64(h, (u64)st.st_mtimespec.tv_nsec);
#elif defined(__linux__)
    h = fnv1a_u64(h, (u64)st.st_mtim.tv_nsec);
#endif
#endif
    return h;
}

static u64 compute_watch_signature(void)
{
    u64 h = 14695981039346656037ULL;
    char path[1200];

    snprintf(path, sizeof path, "%s/global.toml", lc_store.resolved_dir);
    h = fnv1a_u64(h, file_stat_hash(path));

    snprintf(path, sizeof path, "%s/presets.toml", lc_store.resolved_dir);
    h = fnv1a_u64(h, file_stat_hash(path));

    snprintf(path, sizeof path, "%s/light_presets.toml", lc_store.resolved_dir);
    h = fnv1a_u64(h, file_stat_hash(path));

    snprintf(path, sizeof path, "%s/shaft_profiles.toml", lc_store.resolved_dir);
    h = fnv1a_u64(h, file_stat_hash(path));

    /* Order-independent accumulator over all .toml files in lighting/scenes/. */
    char scenes_dir[1100];
    snprintf(scenes_dir, sizeof scenes_dir, "%s/scenes", lc_store.resolved_dir);
    u64 xor_acc = 0;
    u64 sum_acc = 0;
    u64 file_count = 0;

#ifdef _WIN32
    char pattern[1150];
    snprintf(pattern, sizeof pattern, "%s\\*.toml", scenes_dir);
    WIN32_FIND_DATAA fd;
    HANDLE dh = FindFirstFileA(pattern, &fd);
    if (dh != INVALID_HANDLE_VALUE) {
        do {
            snprintf(path, sizeof path, "%s/%s", scenes_dir, fd.cFileName);
            u64 eh = fnv1a_str(14695981039346656037ULL, fd.cFileName);
            eh = fnv1a_u64(eh, ((u64)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime);
            eh = fnv1a_u64(eh, ((u64)fd.nFileSizeHigh << 32) | fd.nFileSizeLow);
            xor_acc ^= eh;
            sum_acc += eh;
            file_count++;
        } while (FindNextFileA(dh, &fd));
        FindClose(dh);
    }
#else
    DIR *d = opendir(scenes_dir);
    if (d != NULL) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            const char *fn = ent->d_name;
            size_t len = strlen(fn);
            if (len < 6 || !lc_str_ieq(fn + len - 5, ".toml")) {
                continue;
            }
            snprintf(path, sizeof path, "%s/%s", scenes_dir, fn);
            u64 eh = fnv1a_str(14695981039346656037ULL, fn);
            eh = fnv1a_u64(eh, file_stat_hash(path));
            xor_acc ^= eh;
            sum_acc += eh;
            file_count++;
        }
        closedir(d);
    }
#endif
    h = fnv1a_u64(h, file_count);
    h = fnv1a_u64(h, xor_acc);
    h = fnv1a_u64(h, sum_acc);
    return h;
}

void lc_refresh_watch_sig(void)
{
    watch_sig = compute_watch_signature();
}

/* ---- Filesystem Helpers ---- */

static void make_dir_one(const char *path)
{
#ifdef _WIN32
    _mkdir(path);
#else
    mkdir(path, 0755);
#endif
}

bool lc_has_dir_override(void)
{
    if (custom_dir[0] != '\0') {
        return true;
    }
    const char *env = getenv("CT_LIGHTING_DIR");
    return env != NULL && env[0] != '\0';
}

static void resolve_lighting_dir(void)
{
    if (custom_dir[0] != '\0') {
        lc_copy_str(lc_store.resolved_dir, sizeof lc_store.resolved_dir, custom_dir);
        return;
    }
    const char *env = getenv("CT_LIGHTING_DIR");
    if (env != NULL && env[0] != '\0') {
        lc_copy_str(lc_store.resolved_dir, sizeof lc_store.resolved_dir, env);
        return;
    }
#ifdef _WIN32
    char exe[960];
    DWORD n = GetModuleFileNameA(NULL, exe, (DWORD)sizeof exe);
    if (n > 0 && n < sizeof exe) {
        char *sep = strrchr(exe, '\\');
        if (sep == NULL) sep = strrchr(exe, '/');
        if (sep != NULL) *sep = '\0';
        snprintf(lc_store.resolved_dir, sizeof lc_store.resolved_dir, "%s/lighting", exe);
        return;
    }
#elif defined(__linux__)
    char exe[960];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n > 0) {
        exe[n] = '\0';
        char *sep = strrchr(exe, '/');
        if (sep != NULL) *sep = '\0';
        snprintf(lc_store.resolved_dir, sizeof lc_store.resolved_dir, "%s/lighting", exe);
        return;
    }
#endif
    lc_copy_str(lc_store.resolved_dir, sizeof lc_store.resolved_dir, "lighting");
}

void lc_ensure_dirs(void)
{
    char scenes_dir[1100];
    make_dir_one(lc_store.resolved_dir);
    snprintf(scenes_dir, sizeof scenes_dir, "%s/scenes", lc_store.resolved_dir);
    make_dir_one(scenes_dir);
}

/* Finds an existing scene TOML file matching `0xNNN` (e.g. `0x1B4.toml` or `0x1B4_fionas_forest.toml`). */
bool lc_find_scene_file(u16 place, char *out_path, size_t cap)
{
    char scenes_dir[1100];
    char hex_prefix[8];
    snprintf(scenes_dir, sizeof scenes_dir, "%s/scenes", lc_store.resolved_dir);
    snprintf(hex_prefix, sizeof hex_prefix, "0x%03x", (unsigned)place);

#ifdef _WIN32
    char pattern[1150];
    snprintf(pattern, sizeof pattern, "%s\\*.toml", scenes_dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const char *fn = fd.cFileName;
            if (strlen(fn) >= 10 &&
                tolower((unsigned char)fn[0]) == '0' &&
                tolower((unsigned char)fn[1]) == 'x' &&
                tolower((unsigned char)fn[2]) == hex_prefix[2] &&
                tolower((unsigned char)fn[3]) == hex_prefix[3] &&
                tolower((unsigned char)fn[4]) == hex_prefix[4] &&
                (fn[5] == '.' || fn[5] == '_' || fn[5] == '-')) {
                snprintf(out_path, cap, "%s/%s", scenes_dir, fn);
                FindClose(h);
                return true;
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    DIR *d = opendir(scenes_dir);
    if (d != NULL) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            const char *fn = ent->d_name;
            size_t len = strlen(fn);
            if (len < 10 || !lc_str_ieq(fn + len - 5, ".toml")) {
                continue;
            }
            if (tolower((unsigned char)fn[0]) == '0' &&
                tolower((unsigned char)fn[1]) == 'x' &&
                tolower((unsigned char)fn[2]) == hex_prefix[2] &&
                tolower((unsigned char)fn[3]) == hex_prefix[3] &&
                tolower((unsigned char)fn[4]) == hex_prefix[4] &&
                (fn[5] == '.' || fn[5] == '_' || fn[5] == '-')) {
                snprintf(out_path, cap, "%s/%s", scenes_dir, fn);
                closedir(d);
                return true;
            }
        }
        closedir(d);
    }
#endif
    return false;
}

/* ---- Public API ---- */

void lighting_config_set_dir_override(const char *path)
{
    if (path != NULL && path[0] != '\0') {
        lc_copy_str(custom_dir, sizeof custom_dir, path);
        config_initialized = false;
    }
}

void lighting_config_set_editor_mode(bool on)
{
    editor_mode_flag = on;
}

bool lighting_config_editor_mode(void)
{
    if (editor_mode_flag) {
        return true;
    }
    const char *env = getenv("CT_LIGHT_EDITOR");
    return env != NULL && env[0] != '\0' && strcmp(env, "0") != 0;
}

const char *lighting_config_dir(void)
{
    lighting_config_init();
    return lc_store.resolved_dir;
}

static void reload_catalogs(void)
{
    lc_load_global_toml();
    lc_load_presets_toml();
    lc_load_shaft_profiles_toml();
    lc_upload_shaft_profiles();
    lc_upload_gobos();
    lc_load_light_presets_toml();
    if (lighting_config_find_preset(lc_store.live_global.default_preset) < 0) {
        lc_copy_str(lc_store.live_global.default_preset,
                    sizeof lc_store.live_global.default_preset, "daylight");
    }
}

void lighting_config_init(void)
{
    if (config_initialized) {
        return;
    }
    config_initialized = true;
    resolve_lighting_dir();
    reload_catalogs();
    watch_sig = compute_watch_signature();
    watch_countdown = 12;
}

void lighting_config_reload_all(void)
{
    config_initialized = true;
    resolve_lighting_dir();
    reload_catalogs();
    watch_sig = compute_watch_signature();
    watch_countdown = 12;
}

bool lighting_config_poll_changes(void)
{
    lighting_config_init();
    if (watch_countdown > 0) {
        watch_countdown--;
        return false;
    }
    watch_countdown = 12; /* ~5 Hz poll (every 200ms at 60 FPS): instant feedback, negligible I/O */
    u64 sig = compute_watch_signature();
    if (sig == watch_sig) {
        return false;
    }
    watch_sig = sig;
    reload_catalogs();
    fprintf(stderr, "lighting: hot-reloaded changes from %s\n", lc_store.resolved_dir);
    return true;
}

LightingGlobal *lighting_config_global(void)
{
    lighting_config_init();
    return &lc_store.live_global;
}

void lighting_config_reset_global(void)
{
    lighting_config_init();
    lc_store.live_global = *lc_factory_global();
}

int lighting_config_preset_count(void)
{
    lighting_config_init();
    return lc_store.preset_count;
}

const LightingPreset *lighting_config_preset_at(int index)
{
    lighting_config_init();
    if (index < 0 || index >= lc_store.preset_count) {
        return &lc_store.presets[0];
    }
    return &lc_store.presets[index];
}

int lighting_config_find_preset(const char *id)
{
    lighting_config_init();
    if (id == NULL || id[0] == '\0') {
        return -1;
    }
    for (int i = 0; i < lc_store.preset_count; i++) {
        if (lc_str_ieq(lc_store.presets[i].id, id)) {
            return i;
        }
    }
    return -1;
}

int lighting_config_light_template_count(void)
{
    lighting_config_init();
    return lc_store.light_template_count;
}

const LightTemplate *lighting_config_light_template_at(int index)
{
    lighting_config_init();
    if (index < 0 || index >= lc_store.light_template_count) {
        return &lc_store.light_templates[0];
    }
    return &lc_store.light_templates[index];
}

int lighting_config_find_light_template(const char *id)
{
    lighting_config_init();
    if (id == NULL || id[0] == '\0') {
        return -1;
    }
    for (int i = 0; i < lc_store.light_template_count; i++) {
        if (lc_str_ieq(lc_store.light_templates[i].id, id)) {
            return i;
        }
    }
    return -1;
}

const char *lighting_config_era_label(int era_index)
{
    static const char *const labels[LIGHT_ERA_COUNT] = {
        "COMMON", "1000AD", "600AD", "2300AD", "65MBC", "12K BC", "EOT"
    };
    if (era_index < 0 || era_index >= LIGHT_ERA_COUNT) {
        return labels[0];
    }
    return labels[era_index];
}

int lighting_config_guess_era_for_place(u16 place)
{
    if (place == PLACE_WORLD_1000AD) return LIGHT_ERA_1000AD;
    if (place == PLACE_WORLD_600AD)  return LIGHT_ERA_600AD;
    if (place == PLACE_WORLD_2300AD || place == PLACE_WORLD_1999AD) return LIGHT_ERA_2300AD;
    if (place == PLACE_WORLD_65MBC)  return LIGHT_ERA_65MBC;
    if (place == PLACE_WORLD_12000BC || place == PLACE_WORLD_ZEAL || place == PLACE_WORLD_FALL) {
        return LIGHT_ERA_12KBC;
    }
    if (place <= 0x06F) return LIGHT_ERA_1000AD;
    if (place <= 0x0CF) return LIGHT_ERA_600AD;
    if (place <= 0x10F) return LIGHT_ERA_2300AD;
    if (place <= 0x13F) return LIGHT_ERA_65MBC;
    if (place <= 0x1AF) return LIGHT_ERA_12KBC;
    if (place == PLACE_FIONA_CAMPFIRE) return LIGHT_ERA_600AD;
    if (place >= 0x1D0 && place <= 0x1DF) return LIGHT_ERA_EOT;
    return LIGHT_ERA_COMMON;
}

int lighting_config_shaft_profile_count(void)
{
    lighting_config_init();
    return lc_store.shaft_profile_count;
}

const ShaftProfileDef *lighting_config_shaft_profile_at(int slot)
{
    lighting_config_init();
    if (slot < 0 || slot >= lc_store.shaft_profile_count) {
        return &lc_store.shaft_profiles[0];
    }
    return &lc_store.shaft_profiles[slot];
}

int lighting_config_find_shaft_profile(const char *id)
{
    lighting_config_init();
    if (id == NULL || id[0] == '\0' || lc_str_ieq(id, "fluted")) {
        return 0;
    }
    for (int i = 1; i < lc_store.shaft_profile_count; i++) {
        if (lc_str_ieq(lc_store.shaft_profiles[i].id, id)) {
            return i;
        }
    }
    return 0;
}

void lighting_config_resolve_shaft(const LightSourceTuning *src,
                                   uint8_t *out_prof, uint8_t *out_sec, uint8_t *out_motion)
{
    int prof = lighting_config_find_shaft_profile(src->shaft_profile);
    const ShaftProfileDef *pd = lighting_config_shaft_profile_at(prof);
    int motion = src->shaft_motion;
    if (motion < NSHVC_SHAFT_MOTION_NONE || motion > NSHVC_SHAFT_MOTION_SWELL) {
        motion = pd->default_motion;
    }
    int sec = 0;
    if (src->shaft_secondary[0] != '\0') {
        sec = lighting_config_find_shaft_profile(src->shaft_secondary);
    } else if (pd->default_secondary[0] != '\0') {
        sec = lighting_config_find_shaft_profile(pd->default_secondary);
    }
    if (out_prof)   *out_prof = (uint8_t)prof;
    if (out_sec)    *out_sec = (uint8_t)sec;
    if (out_motion) *out_motion = (uint8_t)motion;
}

int lighting_config_gobo_count(void)
{
    lighting_config_init();
    return lc_store.gobo_count;
}

const GoboDef *lighting_config_gobo_at(int slot)
{
    lighting_config_init();
    if (slot < 0 || slot >= lc_store.gobo_count) {
        return &lc_store.gobos[0];
    }
    return &lc_store.gobos[slot];
}

int lighting_config_find_gobo(const char *id)
{
    lighting_config_init();
    if (id == NULL || id[0] == '\0' || lc_str_ieq(id, "none") || lc_str_ieq(id, "off")) {
        return 0;
    }
    for (int i = 1; i < lc_store.gobo_count; i++) {
        if (lc_str_ieq(lc_store.gobos[i].id, id)) {
            return i;
        }
    }
    return 0;
}

int lighting_scene_find_source(const LightingScene *scene, const char *name)
{
    if (scene == NULL || name == NULL) {
        return -1;
    }
    for (int i = 0; i < scene->source_count; i++) {
        if (lc_str_ieq(scene->sources[i].name, name)) {
            return i;
        }
    }
    return -1;
}

int lighting_scene_find_state(const LightingScene *scene, const char *id)
{
    if (scene == NULL || id == NULL || id[0] == '\0') {
        return -1;
    }
    for (int i = 0; i < scene->state_count; i++) {
        if (lc_str_ieq(scene->states[i].id, id)) {
            return i;
        }
    }
    return -1;
}

bool lighting_source_matches_template(const LightSourceTuning *src, const LightTemplate *lt)
{
    if (src == NULL || lt == NULL) {
        return false;
    }
    const LightSourceTuning *b = &lt->tuning;
    if (src->shape != b->shape) {
        return false;
    }
    if (fabsf(src->r - b->r) >= 1e-3f || fabsf(src->g - b->g) >= 1e-3f || fabsf(src->b - b->b) >= 1e-3f ||
        fabsf(src->core_r - b->core_r) >= 1e-3f || fabsf(src->core_g - b->core_g) >= 1e-3f ||
        fabsf(src->core_b - b->core_b) >= 1e-3f ||
        fabsf(src->radius - b->radius) >= 1e-2f || fabsf(src->inner_radius - b->inner_radius) >= 1e-2f ||
        fabsf(src->intensity - b->intensity) >= 1e-3f || fabsf(src->falloff - b->falloff) >= 1e-3f ||
        fabsf(src->flicker_amt - b->flicker_amt) >= 1e-3f ||
        fabsf(src->core_intensity - b->core_intensity) >= 1e-3f ||
        src->floor_up != b->floor_up || src->sigil_glow != b->sigil_glow || src->bg_only != b->bg_only) {
        return false;
    }
    if (src->shape != NSHVC_LIGHT_POINT) {
        if (fabsf(src->dir_angle - b->dir_angle) >= 0.1f || fabsf(src->cone_deg - b->cone_deg) >= 0.1f ||
            fabsf(src->shaft_strength - b->shaft_strength) >= 1e-3f ||
            ((src->shaft_strength > 0.005f || src->shaft_gobo > 0.005f) &&
             (fabsf(src->shaft_contrast - b->shaft_contrast) >= 1e-2f ||
              fabsf(src->shaft_streaks - b->shaft_streaks) >= 0.2f ||
              !lc_str_ieq(src->shaft_profile, b->shaft_profile) ||
              !lc_str_ieq(src->shaft_secondary, b->shaft_secondary) ||
              src->shaft_motion != b->shaft_motion ||
              fabsf(src->shaft_blur - b->shaft_blur) >= 1e-2f ||
              fabsf(src->shaft_gobo - b->shaft_gobo) >= 1e-2f ||
              fabsf(src->shaft_uv_scale - b->shaft_uv_scale) >= 1e-2f ||
              fabsf(src->shaft_uv_offset - b->shaft_uv_offset) >= 1e-2f ||
              src->shaft_mirror != b->shaft_mirror ||
              !lc_str_ieq(src->gobo_profile, b->gobo_profile) ||
              fabsf(src->gobo_start - b->gobo_start) >= 1e-2f ||
              fabsf(src->gobo_end - b->gobo_end) >= 1e-2f ||
              fabsf(src->gobo_width - b->gobo_width) >= 1e-2f ||
              fabsf(src->gobo_angle - b->gobo_angle) >= 0.1f ||
              fabsf(src->gobo_offset_x - b->gobo_offset_x) >= 0.1f ||
              src->gobo_capture_source != b->gobo_capture_source ||
              fabsf(src->gobo_capture_x - b->gobo_capture_x) >= 0.1f ||
              fabsf(src->gobo_capture_y - b->gobo_capture_y) >= 0.1f ||
              fabsf(src->gobo_capture_w - b->gobo_capture_w) >= 0.1f ||
              fabsf(src->gobo_capture_h - b->gobo_capture_h) >= 0.1f ||
              fabsf(src->gobo_capture_threshold - b->gobo_capture_threshold) >= 1e-2f))) {
            return false;
        }
        if (src->shape == NSHVC_LIGHT_AREA && fabsf(src->width - b->width) >= 0.1f) {
            return false;
        }
    }
    if (src->has_particles != b->has_particles) {
        return false;
    }
    if (src->has_particles &&
        (src->particle_kind != b->particle_kind ||
         fabsf(src->particle_rate - b->particle_rate) >= 0.05f ||
         fabsf(src->particle_alpha - b->particle_alpha) >= 1e-3f ||
         fabsf(src->particle_swirl - b->particle_swirl) >= 1e-2f ||
         fabsf(src->particle_pulse - b->particle_pulse) >= 1e-2f)) {
        return false;
    }
    return true;
}

void lighting_source_apply_template(LightSourceTuning *dst, const LightTemplate *lt, bool keep_name)
{
    if (dst == NULL || lt == NULL) {
        return;
    }
    char prev_name[20];
    if (keep_name) {
        lc_copy_str(prev_name, sizeof prev_name, dst->name);
    }
    *dst = lt->tuning;
    if (keep_name && prev_name[0] != '\0') {
        lc_copy_str(dst->name, sizeof dst->name, prev_name);
    }
    lc_copy_str(dst->preset_id, sizeof dst->preset_id, lt->id);
}

void lighting_source_detach_if_modified(LightSourceTuning *src)
{
    if (src == NULL || src->preset_id[0] == '\0') {
        return;
    }
    int ti = lighting_config_find_light_template(src->preset_id);
    if (ti < 0 || !lighting_source_matches_template(src, lighting_config_light_template_at(ti))) {
        src->preset_id[0] = '\0';
    }
}

/* ---- Public lighting.h facade entry points ---- */

void lighting_parse_args(int *argc, char **argv)
{
    if (argc == NULL || argv == NULL) {
        return;
    }
    int n = *argc, out = 0;
    for (int i = 0; i < n; i++) {
#ifdef CT_LIGHTING_EDITOR
        if (i > 0 && strcmp(argv[i], "--light-editor") == 0) {
            lighting_config_set_editor_mode(true);
            continue;
        }
#endif
        if (i > 0 && strcmp(argv[i], "--lighting-dir") == 0 && i + 1 < n) {
            lighting_config_set_dir_override(argv[++i]);
            continue;
        }
        if (i > 0 && strncmp(argv[i], "--lighting-dir=", 15) == 0) {
            lighting_config_set_dir_override(argv[i] + 15);
            continue;
        }
        argv[out++] = argv[i];
    }
    argv[out] = NULL;
    *argc = out;
}

void lighting_init(void)
{
    lighting_config_init();
}

bool lighting_editor_mode_requested(void)
{
    return lighting_config_editor_mode();
}
