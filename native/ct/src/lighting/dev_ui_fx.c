/*
 * dev_ui_fx.c: direct-manipulation "stickers and zones" live particle editor (FX tab)
 * and 1:1 SNES-dot viewport gizmo overlay (spawn box corners, red dashed exclusion ring,
 * horizontal ceiling line, Dialogue Box Ghost, and movable Dummy Party Silhouettes).
 *
 * Compiled only when CT_LIGHTING_EDITOR=ON (excluded from gameplay state and player builds).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "lighting/dev_ui_internal.h"
#include "lighting/lighting_config.h"
#include "nshvc/nshvc.h"
#include "system/settings.h"
#include "video/picture.h"
#include "video/view.h"

enum {
    GIZMO_MAX_W = 512,
    GIZMO_MAX_H = 256
};

static nshvc_image gizmo_img;
static int gizmo_img_w;
static int gizmo_img_h;
static u32 gizmo_pixels[GIZMO_MAX_W * GIZMO_MAX_H];
static bool gizmo_shown;

/* Cached exact window-pixel rectangle of the live SNES picture. */
static int cached_win_w = -1, cached_win_h = -1;
static int cached_pic_w = -1, cached_pic_h = -1;
static float cached_vx, cached_vy, cached_vw, cached_vh;

typedef struct StampRecipe {
    const char *chip;
    const char *label;
    int kind;
    float spread_x, spread_y;
    float r, g, b;
    float rate, size, speed, life, alpha;
    int z_layer;
    float ceiling;
    float excl_r;
} StampRecipe;

static const StampRecipe stamp_recipes[7] = {
    { "EMBERS",  "CAMPFIRE EMBERS", PARTICLE_EMBERS,       6.0f,  3.0f, 1.00f, 0.56f, 0.14f,  5.0f, 1.0f, 1.0f, 1.2f, 0.96f, PARTICLE_Z_FRONT,  24.0f,  0.0f },
    { "BRAZIER", "COLD BRAZIER",    PARTICLE_BRAZIER,      4.0f,  4.0f, 0.55f, 0.91f, 1.00f,  8.0f, 1.0f, 1.0f, 0.8f, 0.96f, PARTICLE_Z_FRONT,  26.0f,  0.0f },
    { "FIREFLY", "DIST FIREFLIES",  PARTICLE_FIREFLIES,   84.0f, 62.0f, 0.62f, 0.77f, 0.42f,  4.0f, 1.0f, 1.0f, 4.0f, 0.92f, PARTICLE_Z_BEHIND,  0.0f, 68.0f },
    { "WIND",    "FLOOR WIND GUST", PARTICLE_BLACK_WIND,  96.0f, 44.0f, 0.29f, 0.24f, 0.43f,  5.0f, 1.0f, 1.0f, 0.4f, 0.92f, PARTICLE_Z_FLOOR,   0.0f,  0.0f },
    { "MOTES",   "SUNLIT DUST",     PARTICLE_DUST,        48.0f, 36.0f, 1.00f, 0.94f, 0.76f,  4.5f, 1.0f, 1.0f, 4.2f, 0.85f, PARTICLE_Z_FRONT,   0.0f,  0.0f },
    { "GATE",    "TIME GATE RING",  PARTICLE_TIME_GATE,   16.0f, 16.0f, 0.29f, 0.81f, 1.00f,  7.0f, 1.0f, 1.0f, 0.9f, 1.00f, PARTICLE_Z_FLOOR,   0.0f,  0.0f },
    { "ERA FX",  "ERA AMBIENT",     PARTICLE_ERA_FAIR,   112.0f, 92.0f, 1.00f, 0.96f, 0.80f,  6.0f, 1.0f, 1.0f, 3.6f, 0.85f, PARTICLE_Z_FLOOR,   0.0f,  0.0f }
};

static const int mote_kinds[4] = {
    PARTICLE_DUST,
    PARTICLE_GLIMMER,
    PARTICLE_CANOPY,
    PARTICLE_SPORES
};

static const int era_kinds[6] = {
    PARTICLE_ERA_FAIR,
    PARTICLE_ERA_WOODS,
    PARTICLE_ERA_FUTURE,
    PARTICLE_ERA_ZEAL,
    PARTICLE_ERA_VOLCANIC,
    PARTICLE_ERA_SNOW
};

static bool is_mote_stamp_kind(int kind)
{
    return kind == PARTICLE_DUST || kind == PARTICLE_GLIMMER
        || kind == PARTICLE_CANOPY || kind == PARTICLE_SPORES;
}

static bool is_era_stamp_kind(int kind)
{
    return (kind >= PARTICLE_ERA_FAIR && kind <= PARTICLE_ERA_VOLCANIC)
        || kind == PARTICLE_ERA_SNOW;
}

const char *dev_ui_fx_kind_label(int kind)
{
    switch (kind) {
    case PARTICLE_EMBERS:       return "CAMPFIRE EMBERS";
    case PARTICLE_FIREFLIES:    return "DIST FIREFLIES";
    case PARTICLE_SPORES:       return "FOREST SPORES";
    case PARTICLE_SPARKS:       return "RISING SPARKS";
    case PARTICLE_DUST:         return "SUNLIT DUST";
    case PARTICLE_GLIMMER:      return "TWINKLE GLIMMER";
    case PARTICLE_CANOPY:       return "CANOPY MOTES";
    case PARTICLE_BRAZIER:      return "COLD BRAZIER";
    case PARTICLE_BLACK_WIND:   return "FLOOR WIND GUST";
    case PARTICLE_MANA_SIPHON:  return "MANA SIPHON";
    case PARTICLE_ALTAR_STATIC: return "ALTAR STATIC";
    case PARTICLE_TIME_GATE:    return "TIME GATE RING";
    case PARTICLE_ERA_FAIR:     return "1000AD FAIR";
    case PARTICLE_ERA_WOODS:    return "600AD WOODS";
    case PARTICLE_ERA_FUTURE:   return "2300AD GRIT";
    case PARTICLE_ERA_ZEAL:     return "12KBC ZEAL";
    case PARTICLE_ERA_VOLCANIC: return "65MBC ASH";
    case PARTICLE_ERA_SNOW:     return "12KBC SNOW";
    default:                    return "PARTICLES";
    }
}

int dev_ui_fx_effective_z(const ParticleEmitter *em)
{
    if (em == NULL) {
        return PARTICLE_Z_FLOOR;
    }
    if (em->z_layer >= PARTICLE_Z_BEHIND && em->z_layer <= PARTICLE_Z_FRONT) {
        return em->z_layer;
    }
    switch (em->kind) {
    case PARTICLE_FIREFLIES:
    case PARTICLE_CANOPY:
    case PARTICLE_SPORES:
        return PARTICLE_Z_BEHIND;
    case PARTICLE_EMBERS:
    case PARTICLE_BRAZIER:
    case PARTICLE_SPARKS:
    case PARTICLE_DUST:
        return PARTICLE_Z_FRONT;
    default:
        return PARTICLE_Z_FLOOR;
    }
}

static int default_era_kind_for_place(u16 place)
{
    int era = lighting_config_guess_era_for_place(place);
    switch (era) {
    case LIGHT_ERA_600AD:  return PARTICLE_ERA_WOODS;
    case LIGHT_ERA_2300AD: return PARTICLE_ERA_FUTURE;
    case LIGHT_ERA_12KBC:  return PARTICLE_ERA_ZEAL;
    case LIGHT_ERA_65MBC:  return PARTICLE_ERA_VOLCANIC;
    default:               return PARTICLE_ERA_FAIR;
    }
}

static ParticleEmitter make_emitter_from_kind(int kind, float wx, float wy)
{
    const StampRecipe *rec = &stamp_recipes[0];
    for (int i = 0; i < 7; i++) {
        if (stamp_recipes[i].kind == kind) {
            rec = &stamp_recipes[i];
            break;
        }
    }
    if (is_era_stamp_kind(kind)) {
        rec = &stamp_recipes[6];
    } else if (is_mote_stamp_kind(kind)) {
        rec = &stamp_recipes[4];
    }

    ParticleEmitter em;
    memset(&em, 0, sizeof em);
    em.kind = kind;
    em.wx = dev_clampf(wx, -512.0f, 4096.0f);
    em.wy = dev_clampf(wy, -512.0f, 4096.0f);
    em.spread_x = rec->spread_x;
    em.spread_y = rec->spread_y;
    em.r = rec->r;
    em.g = rec->g;
    em.b = rec->b;
    em.rate = rec->rate;
    em.size = rec->size;
    em.speed = rec->speed;
    em.life = rec->life;
    em.alpha = rec->alpha;
    em.z_layer = PARTICLE_Z_AUTO;
    em.ceiling = rec->ceiling;
    if (rec->excl_r > 0.5f) {
        if (dev_ui.live_scene.light_count > 0) {
            em.excl_x = dev_ui.live_scene.lights[0].wx;
            em.excl_y = dev_ui.live_scene.lights[0].wy;
        } else {
            em.excl_x = em.wx;
            em.excl_y = em.wy;
        }
        em.excl_r = rec->excl_r;
    }
    if (kind == PARTICLE_GLIMMER) {
        em.spread_x = 56.0f; em.spread_y = 32.0f;
        em.r = 0.88f; em.g = 0.96f; em.b = 1.00f;
        em.rate = 3.5f; em.life = 1.2f; em.alpha = 0.95f;
    } else if (kind == PARTICLE_CANOPY) {
        em.spread_x = 96.0f; em.spread_y = 64.0f;
        em.r = 0.17f; em.g = 0.23f; em.b = 0.36f;
        em.rate = 4.0f; em.life = 6.0f; em.alpha = 0.92f;
        if (dev_ui.live_scene.light_count > 0) {
            em.excl_x = dev_ui.live_scene.lights[0].wx;
            em.excl_y = dev_ui.live_scene.lights[0].wy;
        } else {
            em.excl_x = em.wx;
            em.excl_y = em.wy;
        }
        em.excl_r = 68.0f;
    } else if (kind == PARTICLE_SPORES) {
        em.spread_x = 72.0f; em.spread_y = 48.0f;
        em.r = 0.52f; em.g = 0.78f; em.b = 1.00f;
        em.rate = 5.0f; em.life = 4.6f; em.alpha = 0.80f;
    } else if (kind == PARTICLE_ERA_WOODS) {
        em.r = 0.66f; em.g = 0.78f; em.b = 0.91f; em.rate = 6.0f;
    } else if (kind == PARTICLE_ERA_FUTURE) {
        em.r = 0.60f; em.g = 0.55f; em.b = 0.49f; em.rate = 7.0f; em.life = 2.2f;
    } else if (kind == PARTICLE_ERA_ZEAL) {
        em.r = 0.72f; em.g = 0.89f; em.b = 1.00f; em.rate = 7.0f; em.alpha = 0.90f;
    } else if (kind == PARTICLE_ERA_VOLCANIC) {
        em.r = 0.66f; em.g = 0.60f; em.b = 0.53f; em.rate = 7.0f;
    } else if (kind == PARTICLE_ERA_SNOW) {
        em.r = 0.86f; em.g = 0.93f; em.b = 1.00f; em.rate = 7.0f; em.alpha = 0.90f;
    }
    return em;
}

static ParticleEmitter *selected_emitter_ptr(void)
{
    if (dev_ui.live_scene.emitter_count <= 0) {
        return NULL;
    }
    if (dev_ui.selected_emitter < 0 || dev_ui.selected_emitter >= dev_ui.live_scene.emitter_count) {
        dev_ui.selected_emitter = 0;
    }
    return &dev_ui.live_scene.emitters[dev_ui.selected_emitter];
}

/* ---- FX Tab Panel Layout & Rendering ---- */

void dev_ui_fx_render_bars(DevCanvas *c)
{
    u32 border     = dev_rgba(76, 94, 128, 240);
    u32 header_bg  = dev_rgba(24, 32, 48, 248);
    u32 txt        = dev_rgba(234, 240, 250, 255);
    u32 txt_dim    = dev_rgba(156, 172, 198, 255);
    u32 btn_bg     = dev_rgba(32, 42, 62, 245);
    u32 btn_hot    = dev_rgba(56, 74, 110, 255);
    u32 tab_active = dev_rgba(64, 86, 128, 255);
    u32 tab_border = dev_rgba(134, 170, 224, 255);
    u32 col_hot    = dev_rgba(255, 196, 96, 255);
    u32 col_cyan   = dev_rgba(94, 196, 245, 255);
    u32 col_green  = dev_rgba(110, 224, 138, 255);
    u32 col_red    = dev_rgba(240, 108, 96, 255);

    int sub_y = dev_ui_sub_y();
    int s0_y  = dev_ui_fx_stamp0_y();
    int s1_y  = dev_ui_fx_stamp1_y();
    int z_y   = dev_ui_fx_z_y();
    int t_y   = dev_ui_fx_tool_y();
    ParticleEmitter *em = selected_emitter_ptr();

    /* Row 1: Emitter selector [< 1/N KIND >] */
    bool multi = dev_ui.live_scene.emitter_count > 1;
    dev_canvas_fill(c, PAD_X, sub_y, 24, SUB_H, (multi && dev_ui.hover_ctrl == HOVER_SUB_PREV) ? btn_hot : btn_bg);
    dev_canvas_stroke(c, PAD_X, sub_y, 24, SUB_H, border);
    dev_canvas_text(c, PAD_X + 9, sub_y + 5, "<", multi ? txt : txt_dim);

    int mid_x = PAD_X + 26;
    int mid_w = PANEL_W - 2 * PAD_X - 52;
    dev_canvas_fill(c, mid_x, sub_y, mid_w, SUB_H, header_bg);
    dev_canvas_stroke(c, mid_x, sub_y, mid_w, SUB_H, em != NULL ? border : tab_border);
    if (em != NULL) {
        char ebuf[40];
        snprintf(ebuf, sizeof ebuf, "%d/%d %s", dev_ui.selected_emitter + 1,
                 dev_ui.live_scene.emitter_count, dev_ui_fx_kind_label(em->kind));
        ebuf[31] = '\0';
        dev_canvas_text_centered(c, mid_x, sub_y + 5, mid_w, ebuf, col_hot);
    } else {
        dev_canvas_text_centered(c, mid_x, sub_y + 5, mid_w, "STAMP AN FX BELOW", col_cyan);
    }

    dev_canvas_fill(c, PANEL_W - PAD_X - 24, sub_y, 24, SUB_H,
                    (multi && dev_ui.hover_ctrl == HOVER_SUB_NEXT) ? btn_hot : btn_bg);
    dev_canvas_stroke(c, PANEL_W - PAD_X - 24, sub_y, 24, SUB_H, border);
    dev_canvas_text(c, PANEL_W - PAD_X - 15, sub_y + 5, ">", multi ? txt : txt_dim);

    /* Row 2 & 3: 8 Recipe Stamp Chips (2 rows x 4 cols) */
    int cw = (PANEL_W - 2 * PAD_X - 6) / 4;
    for (int i = 0; i < FX_STAMP_COUNT; i++) {
        int col_i = i % 4;
        int row_i = i / 4;
        int bx = PAD_X + col_i * (cw + 2);
        int by = row_i == 0 ? s0_y : s1_y;
        bool is_del = (i == 7);
        bool armed = false;
        if (!is_del && dev_ui.stamp_kind >= 0) {
            if (i == 6) {
                armed = is_era_stamp_kind(dev_ui.stamp_kind);
            } else if (i == 4) {
                armed = is_mote_stamp_kind(dev_ui.stamp_kind);
            } else {
                armed = (dev_ui.stamp_kind == stamp_recipes[i].kind);
            }
        }
        bool hot = (dev_ui.hover_ctrl == HOVER_FX_STAMP_0 + i);
        bool can_add = dev_ui.live_scene.emitter_count < LIGHT_EMITTERS_MAX;
        bool enabled = is_del ? (em != NULL) : can_add;

        u32 bg = armed ? tab_active : (enabled && hot) ? btn_hot : btn_bg;
        u32 bd = armed ? col_hot : (is_del && enabled) ? col_red : border;
        u32 tc = !enabled ? txt_dim : is_del ? col_red : armed ? col_hot : (i == 6 ? col_cyan : col_green);

        dev_canvas_fill(c, bx, by, cw, FX_BAR_H, bg);
        dev_canvas_stroke(c, bx, by, cw, FX_BAR_H, bd);
        const char *lbl = is_del ? "DEL" : stamp_recipes[i].chip;
        dev_canvas_text_centered(c, bx, by + 4, cw, lbl, tc);
    }

    /* Row 4: Plain-English Z-Layer Chips: BEHIND | FLOOR | FRONT */
    static const char *z_labels[3] = { "BEHIND", "FLOOR", "FRONT" };
    int zw = (PANEL_W - 2 * PAD_X - 4) / 3;
    int eff_z = dev_ui_fx_effective_z(em);
    for (int zi = 0; zi < 3; zi++) {
        int zx = PAD_X + zi * (zw + 2);
        int z_val = PARTICLE_Z_BEHIND + zi;
        bool active = (em != NULL && eff_z == z_val);
        bool explicit = (em != NULL && em->z_layer == z_val);
        bool hot = (em != NULL && dev_ui.hover_ctrl == HOVER_FX_Z_BEHIND + zi);
        dev_canvas_fill(c, zx, z_y, zw, FX_BAR_H, active ? tab_active : hot ? btn_hot : btn_bg);
        dev_canvas_stroke(c, zx, z_y, zw, FX_BAR_H, explicit ? col_cyan : active ? tab_border : border);
        dev_canvas_text_centered(c, zx, z_y + 4, zw, z_labels[zi],
                                 em == NULL ? txt_dim : active ? col_cyan : txt_dim);
    }

    /* Row 5: Live Zone & Gameplay Check Tools: EXCL | CEIL | DLG | PARTY */
    int tw = (PANEL_W - 2 * PAD_X - 6) / 4;
    bool excl_on  = (em != NULL && em->excl_r > 0.5f);
    bool ceil_on  = (em != NULL && em->ceiling > 0.5f);
    bool dlg_on   = dev_ui.dlg_ghost_on;
    bool party_on = dev_ui.dummy_party_on;
    const char *t_lbl[4] = { "EXCL", "CEIL", "DLG", "PARTY" };
    bool t_on[4]  = { excl_on, ceil_on, dlg_on, party_on };
    bool t_en[4]  = { em != NULL, em != NULL, true, true };
    u32  t_col[4] = { col_red, col_hot, col_cyan, col_green };
    for (int ti = 0; ti < 4; ti++) {
        int tx = PAD_X + ti * (tw + 2);
        bool hot = (t_en[ti] && dev_ui.hover_ctrl == HOVER_FX_EXCL + ti);
        dev_canvas_fill(c, tx, t_y, tw, FX_BAR_H, t_on[ti] ? tab_active : hot ? btn_hot : btn_bg);
        dev_canvas_stroke(c, tx, t_y, tw, FX_BAR_H, t_on[ti] ? t_col[ti] : border);
        dev_canvas_text_centered(c, tx, t_y + 4, tw, t_lbl[ti],
                                 !t_en[ti] ? txt_dim : t_on[ti] ? t_col[ti] : txt);
    }

    /* Helpful compact zone/shortcut readout below FX sliders */
    int info_y = dev_ui_sliders_y() + 6 * ROW_H_LIGHT + 6;
    if (info_y + 34 < HINT_Y) {
        dev_canvas_fill(c, PAD_X, info_y, PANEL_W - 2 * PAD_X, 1, border);
        if (dev_ui.space_bypass) {
            dev_canvas_text_centered(c, PAD_X, info_y + 6, PANEL_W - 2 * PAD_X, "SPACE HELD: ORIGINAL ART A/B", col_hot);
        } else if (dev_ui.stamp_kind >= 0) {
            char sb[42];
            snprintf(sb, sizeof sb, "CLICK MAP: DROP %s", dev_ui_fx_kind_label(dev_ui.stamp_kind));
            sb[40] = '\0';
            dev_canvas_text_centered(c, PAD_X, info_y + 6, PANEL_W - 2 * PAD_X, sb, col_green);
        } else if (em != NULL) {
            char zb[44];
            snprintf(zb, sizeof zb, "BOX %.0FX%.0F | CEIL %.0F | EXCL %.0F",
                     em->spread_x * 2.0f, em->spread_y * 2.0f, em->ceiling, em->excl_r);
            dev_canvas_text_centered(c, PAD_X, info_y + 6, PANEL_W - 2 * PAD_X, zb, txt_dim);
        } else {
            dev_canvas_text_centered(c, PAD_X, info_y + 6, PANEL_W - 2 * PAD_X, "CLICK A STAMP TO PLACE ON MAP", txt_dim);
        }
        dev_canvas_text_centered(c, PAD_X, info_y + 18, PANEL_W - 2 * PAD_X, "DRAG BOX/RING/CEIL | HOLD SPACE: A/B", col_cyan);
    }
}

int dev_ui_fx_hit_test_panel(float lx, float ly)
{
    int sub_y = dev_ui_sub_y();
    int s0_y  = dev_ui_fx_stamp0_y();
    int s1_y  = dev_ui_fx_stamp1_y();
    int z_y   = dev_ui_fx_z_y();
    int t_y   = dev_ui_fx_tool_y();

    if (ly >= sub_y && ly < sub_y + SUB_H) {
        if (lx >= PAD_X && lx < PAD_X + 24) return HOVER_SUB_PREV;
        if (lx >= PANEL_W - PAD_X - 24 && lx < PANEL_W - PAD_X) return HOVER_SUB_NEXT;
    } else if (ly >= s0_y && ly < s0_y + FX_BAR_H) {
        int cw = (PANEL_W - 2 * PAD_X - 6) / 4;
        for (int i = 0; i < 4; i++) {
            int bx = PAD_X + i * (cw + 2);
            if (lx >= bx && lx < bx + cw) return HOVER_FX_STAMP_0 + i;
        }
    } else if (ly >= s1_y && ly < s1_y + FX_BAR_H) {
        int cw = (PANEL_W - 2 * PAD_X - 6) / 4;
        for (int i = 0; i < 4; i++) {
            int bx = PAD_X + i * (cw + 2);
            if (lx >= bx && lx < bx + cw) return HOVER_FX_STAMP_0 + 4 + i;
        }
    } else if (ly >= z_y && ly < z_y + FX_BAR_H) {
        int zw = (PANEL_W - 2 * PAD_X - 4) / 3;
        for (int zi = 0; zi < 3; zi++) {
            int zx = PAD_X + zi * (zw + 2);
            if (lx >= zx && lx < zx + zw) return HOVER_FX_Z_BEHIND + zi;
        }
    } else if (ly >= t_y && ly < t_y + FX_BAR_H) {
        int tw = (PANEL_W - 2 * PAD_X - 6) / 4;
        for (int ti = 0; ti < 4; ti++) {
            int tx = PAD_X + ti * (tw + 2);
            if (lx >= tx && lx < tx + tw) return HOVER_FX_EXCL + ti;
        }
    }
    return HOVER_NONE;
}

static void init_dummy_party_positions(void)
{
    float cx = 128.0f, cy = 112.0f;
    float pic_w = (float)(SCREEN_WIDTH + view.margin * 2);
    float pic_h = (float)(SCREEN_LINES + picture_rows_above() * 2);
    /* Place 3 silhouettes neatly near the center of the live viewport in world coords. */
    float wx0 = 128.0f, wy0 = 112.0f;
    nshvc_display d = nshvc_display_info();
    if (d.width > 0 && d.height > 0 &&
        dev_ui_pointer_to_world((float)d.width * 0.5f, (float)d.height * 0.5f, &wx0, &wy0, NULL, NULL)) {
        cx = wx0;
        cy = wy0;
    } else {
        (void)pic_w;
        (void)pic_h;
    }
    dev_ui.dummy_wx[0] = cx - 22.0f; dev_ui.dummy_wy[0] = cy + 6.0f;
    dev_ui.dummy_wx[1] = cx;         dev_ui.dummy_wy[1] = cy + 16.0f;
    dev_ui.dummy_wx[2] = cx + 22.0f; dev_ui.dummy_wy[2] = cy + 6.0f;
    dev_ui.dummy_party_placed = true;
}

bool dev_ui_fx_handle_panel_click(int hc)
{
    ParticleEmitter *em = selected_emitter_ptr();

    if (hc == HOVER_SUB_PREV || hc == HOVER_SUB_NEXT) {
        if (dev_ui.live_scene.emitter_count > 1) {
            int n = dev_ui.live_scene.emitter_count;
            dev_ui.selected_emitter = (dev_ui.selected_emitter + (hc == HOVER_SUB_NEXT ? 1 : n - 1)) % n;
            dev_ui.dirty = true;
        }
        return true;
    }
    if (hc >= HOVER_FX_STAMP_0 && hc <= HOVER_FX_STAMP_7) {
        int idx = hc - HOVER_FX_STAMP_0;
        if (idx == 7) {
            /* Delete selected emitter */
            if (em != NULL && dev_ui.live_scene.emitter_count > 0) {
                int del = dev_ui.selected_emitter;
                for (int i = del; i + 1 < dev_ui.live_scene.emitter_count; i++) {
                    dev_ui.live_scene.emitters[i] = dev_ui.live_scene.emitters[i + 1];
                }
                dev_ui.live_scene.emitter_count--;
                if (dev_ui.selected_emitter >= dev_ui.live_scene.emitter_count) {
                    dev_ui.selected_emitter = dev_ui.live_scene.emitter_count > 0
                                            ? (dev_ui.live_scene.emitter_count - 1) : 0;
                }
                dev_ui.stamp_kind = -1;
                dev_ui_set_status_flash("DELETED EMITTER");
            }
            return true;
        }
        if (dev_ui.live_scene.emitter_count >= LIGHT_EMITTERS_MAX) {
            dev_ui_set_status_flash("MAX EMITTERS REACHED");
            return true;
        }
        int target_kind;
        if (idx == 6) {
            if (is_era_stamp_kind(dev_ui.stamp_kind)) {
                dev_ui.era_stamp_cycle = (dev_ui.era_stamp_cycle + 1) % 6;
                target_kind = era_kinds[dev_ui.era_stamp_cycle];
            } else {
                target_kind = default_era_kind_for_place(dev_ui.current_place);
                for (int e = 0; e < 6; e++) {
                    if (era_kinds[e] == target_kind) {
                        dev_ui.era_stamp_cycle = e;
                        break;
                    }
                }
            }
        } else if (idx == 4) {
            if (is_mote_stamp_kind(dev_ui.stamp_kind)) {
                int cur = 0;
                for (int m = 0; m < 4; m++) {
                    if (mote_kinds[m] == dev_ui.stamp_kind) {
                        cur = m;
                        break;
                    }
                }
                target_kind = mote_kinds[(cur + 1) % 4];
            } else {
                target_kind = mote_kinds[0];
            }
        } else {
            target_kind = stamp_recipes[idx].kind;
            if (dev_ui.stamp_kind == target_kind) {
                dev_ui.stamp_kind = -1;
                dev_ui.stamp_dragging = false;
                dev_ui.dirty = true;
                return true;
            }
        }
        dev_ui.stamp_kind = target_kind;
        dev_ui.stamp_dragging = true;
        if (!settings_particles() && settings_lighting() != LIGHTING_OFF) {
            settings_switch_particles();
        }
        dev_ui.dirty = true;
        return true;
    }
    if (hc >= HOVER_FX_Z_BEHIND && hc <= HOVER_FX_Z_FRONT) {
        if (em != NULL) {
            int want = PARTICLE_Z_BEHIND + (hc - HOVER_FX_Z_BEHIND);
            em->z_layer = (em->z_layer == want) ? PARTICLE_Z_AUTO : want;
            dev_ui.dirty = true;
        }
        return true;
    }
    if (hc == HOVER_FX_EXCL) {
        if (em != NULL) {
            if (em->excl_r > 0.5f) {
                em->excl_r = 0.0f;
            } else {
                if (dev_ui.live_scene.light_count > 0) {
                    em->excl_x = dev_ui.live_scene.lights[0].wx;
                    em->excl_y = dev_ui.live_scene.lights[0].wy;
                } else {
                    em->excl_x = em->wx;
                    em->excl_y = em->wy;
                }
                em->excl_r = 68.0f;
            }
            dev_ui.dirty = true;
        }
        return true;
    }
    if (hc == HOVER_FX_CEIL) {
        if (em != NULL) {
            em->ceiling = (em->ceiling > 0.5f) ? 0.0f : 24.0f;
            dev_ui.dirty = true;
        }
        return true;
    }
    if (hc == HOVER_FX_DLG) {
        dev_ui.dlg_ghost_on = !dev_ui.dlg_ghost_on;
        dev_ui.dirty = true;
        return true;
    }
    if (hc == HOVER_FX_PARTY) {
        dev_ui.dummy_party_on = !dev_ui.dummy_party_on;
        if (dev_ui.dummy_party_on && !dev_ui.dummy_party_placed) {
            init_dummy_party_positions();
        }
        dev_ui.dirty = true;
        return true;
    }
    return false;
}

/* ---- Direct Canvas Hit-Testing & Dragging ---- */

static bool drop_stamp_at(float wx, float wy)
{
    if (dev_ui.stamp_kind < 0 || dev_ui.live_scene.emitter_count >= LIGHT_EMITTERS_MAX) {
        return false;
    }
    int idx = dev_ui.live_scene.emitter_count++;
    dev_ui.live_scene.emitters[idx] = make_emitter_from_kind(dev_ui.stamp_kind, wx, wy);
    dev_ui.selected_emitter = idx;
    char msg[44];
    snprintf(msg, sizeof msg, "STAMPED %s", dev_ui_fx_kind_label(dev_ui.stamp_kind));
    msg[40] = '\0';
    dev_ui.stamp_kind = -1;
    dev_ui.stamp_dragging = false;
    dev_ui_set_status_flash(msg);
    return true;
}

bool dev_ui_fx_handle_world(const nshvc_input *input, bool pressed, bool down, bool rpressed, bool inside_panel)
{
    float wx = 0.0f, wy = 0.0f, pic_mx = 0.0f, pic_my = 0.0f;
    bool in_pic = input->pointer.inside && dev_ui_in_editable_scene() &&
                  dev_ui_pointer_to_world(input->pointer.x, input->pointer.y, &wx, &wy, &pic_mx, &pic_my);
    dev_ui.hover_in_pic = in_pic && !inside_panel;
    dev_ui.hover_pic_x = pic_mx;
    dev_ui.hover_pic_y = pic_my;

    if (rpressed && dev_ui.stamp_kind >= 0) {
        dev_ui.stamp_kind = -1;
        dev_ui.stamp_dragging = false;
        dev_ui.dirty = true;
        return true;
    }

    /* Drag-and-drop release directly from a recipe stamp button onto the live scene! */
    if (dev_ui.stamp_dragging && !down) {
        dev_ui.stamp_dragging = false;
        if (in_pic && !inside_panel) {
            return drop_stamp_at(wx, wy);
        }
        return false;
    }

    if (!down && dev_ui.fx_drag_mode != FX_DRAG_NONE) {
        dev_ui.fx_drag_mode = FX_DRAG_NONE;
        dev_ui.dirty = true;
        return false;
    }

    /* Continue active gizmo drag */
    if (down && dev_ui.fx_drag_mode != FX_DRAG_NONE) {
        if (!in_pic) {
            return true;
        }
        ParticleEmitter *em = selected_emitter_ptr();
        if (dev_ui.fx_drag_mode >= FX_DRAG_DUMMY_0 && dev_ui.fx_drag_mode <= FX_DRAG_DUMMY_2) {
            int di = dev_ui.fx_drag_mode - FX_DRAG_DUMMY_0;
            dev_ui.dummy_wx[di] = wx - dev_ui.fx_drag_off_x;
            dev_ui.dummy_wy[di] = wy - dev_ui.fx_drag_off_y;
            return true;
        }
        if (em == NULL) {
            dev_ui.fx_drag_mode = FX_DRAG_NONE;
            return true;
        }
        switch (dev_ui.fx_drag_mode) {
        case FX_DRAG_MOVE:
            em->wx = dev_clampf(wx - dev_ui.fx_drag_off_x, -512.0f, 4096.0f);
            em->wy = dev_clampf(wy - dev_ui.fx_drag_off_y, -512.0f, 4096.0f);
            break;
        case FX_DRAG_CORNER_TL:
        case FX_DRAG_CORNER_TR:
        case FX_DRAG_CORNER_BL:
        case FX_DRAG_CORNER_BR:
            em->spread_x = dev_clampf(fabsf(wx - em->wx), 2.0f, 200.0f);
            em->spread_y = dev_clampf(fabsf(wy - em->wy), 2.0f, 160.0f);
            break;
        case FX_DRAG_EXCL_MOVE:
            em->excl_x = dev_clampf(wx - dev_ui.fx_drag_off_x, -512.0f, 4096.0f);
            em->excl_y = dev_clampf(wy - dev_ui.fx_drag_off_y, -512.0f, 4096.0f);
            break;
        case FX_DRAG_EXCL_RAD: {
            float dx = wx - em->excl_x;
            float dy = wy - em->excl_y;
            em->excl_r = dev_clampf(roundf(sqrtf(dx * dx + dy * dy)), 10.0f, 180.0f);
            break;
        }
        case FX_DRAG_CEIL:
            em->ceiling = dev_clampf(roundf(em->wy - wy), 6.0f, 180.0f);
            break;
        default:
            break;
        }
        dev_ui.dirty = true;
        return true;
    }

    if (!pressed || inside_panel || !in_pic) {
        return false;
    }

    /* 1. Click-to-stamp armed recipe directly onto the map */
    if (dev_ui.stamp_kind >= 0) {
        return drop_stamp_at(wx, wy);
    }

    /* 2. Movable Dummy Party Silhouettes (draggable from any tab when visible) */
    if (dev_ui.dummy_party_on) {
        for (int di = 0; di < 3; di++) {
            float dpx = 0.0f, dpy = 0.0f;
            if (!dev_ui_world_to_picture(dev_ui.dummy_wx[di], dev_ui.dummy_wy[di], &dpx, &dpy)) {
                continue;
            }
            if (pic_mx >= dpx - 9.0f && pic_mx <= dpx + 9.0f &&
                pic_my >= dpy - 24.0f && pic_my <= dpy + 3.0f) {
                dev_ui.fx_drag_mode = FX_DRAG_DUMMY_0 + di;
                dev_ui.fx_drag_off_x = wx - dev_ui.dummy_wx[di];
                dev_ui.fx_drag_off_y = wy - dev_ui.dummy_wy[di];
                return true;
            }
        }
    }

    if (dev_ui.current_tab != TAB_FX) {
        return false;
    }

    /* 3. Selected emitter's zone handles: Ceiling -> Exclusion -> Corners -> Box Move */
    ParticleEmitter *em = selected_emitter_ptr();
    if (em != NULL) {
        float epx = 0.0f, epy = 0.0f;
        if (dev_ui_world_to_picture(em->wx, em->wy, &epx, &epy)) {
            /* 3a. Ceiling Line handle */
            if (em->ceiling > 0.5f) {
                float cy = epy - em->ceiling;
                float hw = em->spread_x > 16.0f ? em->spread_x : 16.0f;
                if (fabsf(pic_my - cy) <= 6.0f && fabsf(pic_mx - epx) <= hw + 10.0f) {
                    dev_ui.fx_drag_mode = FX_DRAG_CEIL;
                    return true;
                }
            }
            /* 3b. Exclusion Ring rim & center handles */
            if (em->excl_r > 0.5f) {
                float rpx = 0.0f, rpy = 0.0f;
                if (dev_ui_world_to_picture(em->excl_x, em->excl_y, &rpx, &rpy)) {
                    float dx = pic_mx - rpx;
                    float dy = pic_my - rpy;
                    float dist = sqrtf(dx * dx + dy * dy);
                    if (fabsf(dist - em->excl_r) <= 5.5f) {
                        dev_ui.fx_drag_mode = FX_DRAG_EXCL_RAD;
                        return true;
                    }
                    if (dist <= 7.0f) {
                        dev_ui.fx_drag_mode = FX_DRAG_EXCL_MOVE;
                        dev_ui.fx_drag_off_x = wx - em->excl_x;
                        dev_ui.fx_drag_off_y = wy - em->excl_y;
                        return true;
                    }
                }
            }
            /* 3c. Spawn Box 4 corners */
            float sx = em->spread_x < 4.0f ? 4.0f : em->spread_x;
            float sy = em->spread_y < 4.0f ? 4.0f : em->spread_y;
            float cx[4] = { epx - sx, epx + sx, epx - sx, epx + sx };
            float cy[4] = { epy - sy, epy - sy, epy + sy, epy + sy };
            for (int ci = 0; ci < 4; ci++) {
                if (fabsf(pic_mx - cx[ci]) <= 6.0f && fabsf(pic_my - cy[ci]) <= 6.0f) {
                    dev_ui.fx_drag_mode = FX_DRAG_CORNER_TL + ci;
                    return true;
                }
            }
            /* 3d. Spawn Box center / interior move */
            if (fabsf(pic_mx - epx) <= sx + 4.0f && fabsf(pic_my - epy) <= sy + 4.0f) {
                dev_ui.fx_drag_mode = FX_DRAG_MOVE;
                dev_ui.fx_drag_off_x = wx - em->wx;
                dev_ui.fx_drag_off_y = wy - em->wy;
                return true;
            }
        }
    }

    /* 4. Click any other emitter on screen to select & move it */
    for (int i = 0; i < dev_ui.live_scene.emitter_count; i++) {
        if (i == dev_ui.selected_emitter) {
            continue;
        }
        const ParticleEmitter *other = &dev_ui.live_scene.emitters[i];
        float opx = 0.0f, opy = 0.0f;
        if (!dev_ui_world_to_picture(other->wx, other->wy, &opx, &opy)) {
            continue;
        }
        float sx = other->spread_x < 6.0f ? 6.0f : other->spread_x;
        float sy = other->spread_y < 6.0f ? 6.0f : other->spread_y;
        if (fabsf(pic_mx - opx) <= sx + 4.0f && fabsf(pic_my - opy) <= sy + 4.0f) {
            dev_ui.selected_emitter = i;
            dev_ui.fx_drag_mode = FX_DRAG_MOVE;
            dev_ui.fx_drag_off_x = wx - other->wx;
            dev_ui.fx_drag_off_y = wy - other->wy;
            dev_ui.dirty = true;
            return true;
        }
    }

    return false;
}

/* ---- 1:1 SNES-Dot Viewport Gizmo Overlay ---- */

static void gizmo_put(DevCanvas *c, int x, int y, u32 col)
{
    if (x >= 0 && x < c->w && y >= 0 && y < c->h) {
        c->pixels[y * c->w + x] = col;
    }
}

static void gizmo_dashed_rect(DevCanvas *c, int x0, int y0, int x1, int y1, u32 col, int dash)
{
    if (x1 < x0) { int t = x0; x0 = x1; x1 = t; }
    if (y1 < y0) { int t = y0; y0 = y1; y1 = t; }
    for (int x = x0; x <= x1; x++) {
        if (((x - x0) / dash) % 2 == 0) {
            gizmo_put(c, x, y0, col);
            gizmo_put(c, x, y1, col);
        }
    }
    for (int y = y0; y <= y1; y++) {
        if (((y - y0) / dash) % 2 == 0) {
            gizmo_put(c, x0, y, col);
            gizmo_put(c, x1, y, col);
        }
    }
}

static void gizmo_dashed_circle(DevCanvas *c, float cx, float cy, float r, u32 col)
{
    int steps = (int)(r * 6.5f);
    if (steps < 48) steps = 48;
    if (steps > 480) steps = 480;
    for (int i = 0; i < steps; i++) {
        if (((i / 5) & 1) != 0) {
            continue;
        }
        float a = (float)i * (6.2831853f / (float)steps);
        int px = (int)roundf(cx + cosf(a) * r);
        int py = (int)roundf(cy + sinf(a) * r);
        gizmo_put(c, px, py, col);
    }
}

static void draw_dialogue_ghost_box(DevCanvas *c, int x, int y, int w, int h, const char *tag)
{
    u32 fill   = dev_rgba(14, 24, 62, 138);
    u32 out_bd = dev_rgba(220, 232, 255, 195);
    u32 in_bd  = dev_rgba(92, 134, 210, 170);
    u32 text_c = dev_rgba(210, 226, 255, 175);
    dev_canvas_fill(c, x, y, w, h, fill);
    dev_canvas_stroke(c, x, y, w, h, out_bd);
    dev_canvas_stroke(c, x + 2, y + 2, w - 4, h - 4, in_bd);
    dev_canvas_text(c, x + 8, y + 8, tag, text_c);
    dev_canvas_text(c, x + 8, y + 20, "CHECK PARTICLES BEHIND TEXT", dev_rgba(164, 188, 230, 155));
}

static void draw_dummy_silhouette(DevCanvas *c, int fx, int fy, int idx)
{
    static const u32 tints[3] = {
        0xC0FFE070u, /* warm gold (Crono stand-in) */
        0xC080D8FFu, /* sky blue  (Marle stand-in) */
        0xC0E498FFu  /* lavender  (Lucca stand-in) */
    };
    u32 outline = tints[idx % 3];
    u32 fill    = dev_rgba(18, 26, 44, 145);
    u32 eye_col = dev_rgba(120, 245, 255, 225);

    /* Ground shadow oval + 16x24 sprite proportions (feet at fy, head top at fy-23) */
    dev_canvas_fill(c, fx - 6, fy - 1, 13, 3, dev_rgba(0, 0, 0, 140));
    /* Torso */
    dev_canvas_fill(c, fx - 5, fy - 13, 11, 12, fill);
    dev_canvas_stroke(c, fx - 5, fy - 13, 11, 12, outline);
    /* Head */
    dev_canvas_fill(c, fx - 4, fy - 22, 9, 9, fill);
    dev_canvas_stroke(c, fx - 4, fy - 22, 9, 9, outline);
    /* Eye-line ticks so you can verify embers/sparks never cross faces */
    dev_canvas_fill(c, fx - 7, fy - 17, 3, 1, eye_col);
    dev_canvas_fill(c, fx + 5, fy - 17, 3, 1, eye_col);
    gizmo_put(c, fx - 2, fy - 17, eye_col);
    gizmo_put(c, fx + 2, fy - 17, eye_col);
}

static bool resolve_picture_window_rect(int pic_w, int pic_h, float *vx, float *vy, float *vw, float *vh)
{
    nshvc_display d = nshvc_display_info();
    if (d.width <= 0 || d.height <= 0) {
        *vx = 0.0f; *vy = 0.0f; *vw = (float)pic_w; *vh = (float)pic_h;
        return true;
    }
    if (d.width == cached_win_w && d.height == cached_win_h &&
        pic_w == cached_pic_w && pic_h == cached_pic_h) {
        *vx = cached_vx; *vy = cached_vy; *vw = cached_vw; *vh = cached_vh;
        return true;
    }
    float cx = (float)d.width * 0.5f;
    float cy = (float)d.height * 0.5f;
    if (!nshvc_window_to_picture(cx, cy, NULL, NULL)) {
        return false;
    }
    float lo = 0.0f, hi = cx;
    for (int i = 0; i < 12; i++) {
        float m = 0.5f * (lo + hi);
        if (nshvc_window_to_picture(m, cy, NULL, NULL)) hi = m; else lo = m;
    }
    float x0 = hi;
    lo = cx; hi = (float)d.width;
    for (int i = 0; i < 12; i++) {
        float m = 0.5f * (lo + hi);
        if (nshvc_window_to_picture(m, cy, NULL, NULL)) lo = m; else hi = m;
    }
    float x1 = lo;

    lo = 0.0f; hi = cy;
    for (int i = 0; i < 12; i++) {
        float m = 0.5f * (lo + hi);
        if (nshvc_window_to_picture(cx, m, NULL, NULL)) hi = m; else lo = m;
    }
    float y0 = hi;
    lo = cy; hi = (float)d.height;
    for (int i = 0; i < 12; i++) {
        float m = 0.5f * (lo + hi);
        if (nshvc_window_to_picture(cx, m, NULL, NULL)) lo = m; else hi = m;
    }
    float y1 = lo;

    cached_win_w = d.width; cached_win_h = d.height;
    cached_pic_w = pic_w;   cached_pic_h = pic_h;
    cached_vx = x0; cached_vy = y0; cached_vw = x1 - x0; cached_vh = y1 - y0;
    *vx = cached_vx; *vy = cached_vy; *vw = cached_vw; *vh = cached_vh;
    return cached_vw > 8.0f && cached_vh > 8.0f;
}

void dev_ui_fx_hide_gizmos(void)
{
    if (gizmo_shown) {
        nshvc_overlay_set(DEV_GIZMO_OVERLAY_ID, (nshvc_image){ 0 }, NULL, 0.0f);
        gizmo_shown = false;
    }
}

void dev_ui_fx_draw_gizmos(void)
{
    bool show_fx_zones = (dev_ui.current_tab == TAB_FX);
    bool any = !dev_ui.space_bypass && dev_ui.open && dev_ui_in_editable_scene() &&
               (show_fx_zones || dev_ui.dlg_ghost_on || dev_ui.dummy_party_on);
    if (!any) {
        dev_ui_fx_hide_gizmos();
        return;
    }

    int pic_w = SCREEN_WIDTH + view.margin * 2;
    int pic_h = SCREEN_LINES + picture_rows_above() * 2;
    if (pic_w <= 0 || pic_h <= 0 || pic_w > GIZMO_MAX_W || pic_h > GIZMO_MAX_H) {
        dev_ui_fx_hide_gizmos();
        return;
    }
    float vx, vy, vw, vh;
    if (!resolve_picture_window_rect(pic_w, pic_h, &vx, &vy, &vw, &vh)) {
        dev_ui_fx_hide_gizmos();
        return;
    }

    if (gizmo_img.id == 0 || gizmo_img_w != pic_w || gizmo_img_h != pic_h) {
        gizmo_img = nshvc_image_create((uint32_t)pic_w, (uint32_t)pic_h, NSHVC_IMAGE_RGBA);
        gizmo_img_w = pic_w;
        gizmo_img_h = pic_h;
    }

    memset(gizmo_pixels, 0, (size_t)pic_w * (size_t)pic_h * sizeof(u32));
    DevCanvas c = { gizmo_pixels, pic_w, pic_h };

    /* 1. Dialogue Box Ghost (translucent CT top & bottom frames) */
    if (dev_ui.dlg_ghost_on) {
        int bx = view.margin + 8;
        int bw = SCREEN_WIDTH - 16;
        int top_y = picture_rows_above() + 8;
        int bot_y = picture_rows_above() + SCREEN_LINES - 74;
        draw_dialogue_ghost_box(&c, bx, top_y, bw, 66, "TOP DIALOGUE GHOST");
        draw_dialogue_ghost_box(&c, bx, bot_y, bw, 66, "BOTTOM DIALOGUE GHOST");
    }

    /* 2. Movable Dummy Party Silhouettes */
    if (dev_ui.dummy_party_on) {
        if (!dev_ui.dummy_party_placed) {
            init_dummy_party_positions();
        }
        for (int di = 0; di < 3; di++) {
            float dpx = 0.0f, dpy = 0.0f;
            if (dev_ui_world_to_picture(dev_ui.dummy_wx[di], dev_ui.dummy_wy[di], &dpx, &dpy)) {
                draw_dummy_silhouette(&c, (int)roundf(dpx), (int)roundf(dpy), di);
            }
        }
    }

    /* 3. Emitter Spawn Boxes, Exclusion Rings & Ceiling Lines (FX tab) */
    if (show_fx_zones) {
        for (int i = 0; i < dev_ui.live_scene.emitter_count; i++) {
            const ParticleEmitter *em = &dev_ui.live_scene.emitters[i];
            bool sel = (i == dev_ui.selected_emitter);
            float epx = 0.0f, epy = 0.0f;
            if (!dev_ui_world_to_picture(em->wx, em->wy, &epx, &epy)) {
                continue;
            }
            int ix = (int)roundf(epx);
            int iy = (int)roundf(epy);
            int sx = (int)roundf(em->spread_x < 4.0f ? 4.0f : em->spread_x);
            int sy = (int)roundf(em->spread_y < 4.0f ? 4.0f : em->spread_y);

            u32 box_col = sel ? dev_rgba(110, 224, 255, 220) : dev_rgba(160, 180, 210, 110);
            gizmo_dashed_rect(&c, ix - sx, iy - sy, ix + sx, iy + sy, box_col, sel ? 3 : 4);

            if (sel) {
                /* 4 corner drag handles + center crosshair */
                u32 hfill = dev_rgba(255, 220, 110, 240);
                u32 hbd   = dev_rgba(14, 18, 28, 240);
                int hx[4] = { ix - sx, ix + sx, ix - sx, ix + sx };
                int hy[4] = { iy - sy, iy - sy, iy + sy, iy + sy };
                for (int ci = 0; ci < 4; ci++) {
                    dev_canvas_fill(&c, hx[ci] - 2, hy[ci] - 2, 5, 5, hfill);
                    dev_canvas_stroke(&c, hx[ci] - 2, hy[ci] - 2, 5, 5, hbd);
                }
                dev_canvas_fill(&c, ix - 3, iy, 7, 1, hfill);
                dev_canvas_fill(&c, ix, iy - 3, 1, 7, hfill);

                /* Red dashed Exclusion Ring + center & radius rim handles */
                if (em->excl_r > 0.5f) {
                    float rpx = 0.0f, rpy = 0.0f;
                    if (dev_ui_world_to_picture(em->excl_x, em->excl_y, &rpx, &rpy)) {
                        u32 rcol = dev_rgba(255, 86, 86, 225);
                        gizmo_dashed_circle(&c, rpx, rpy, em->excl_r, rcol);
                        int rcx = (int)roundf(rpx);
                        int rcy = (int)roundf(rpy);
                        dev_canvas_fill(&c, rcx - 3, rcy, 7, 1, rcol);
                        dev_canvas_fill(&c, rcx, rcy - 3, 1, 7, rcol);
                        int rx_edge = (int)roundf(rpx + em->excl_r);
                        dev_canvas_fill(&c, rx_edge - 2, rcy - 2, 5, 5, rcol);
                        dev_canvas_stroke(&c, rx_edge - 2, rcy - 2, 5, 5, hbd);
                    }
                }

                /* Horizontal amber dashed Ceiling Line + centered grab tab */
                if (em->ceiling > 0.5f) {
                    int cy = (int)roundf(epy - em->ceiling);
                    int hw = sx > 18 ? sx : 18;
                    u32 ccol = dev_rgba(255, 184, 68, 235);
                    for (int x = ix - hw; x <= ix + hw; x++) {
                        if (((x - (ix - hw)) / 3) % 2 == 0) {
                            gizmo_put(&c, x, cy, ccol);
                        }
                    }
                    dev_canvas_fill(&c, ix - 12, cy - 3, 25, 7, dev_rgba(24, 30, 44, 210));
                    dev_canvas_stroke(&c, ix - 12, cy - 3, 25, 7, ccol);
                    char cbuf[8];
                    snprintf(cbuf, sizeof cbuf, "%d", (int)roundf(em->ceiling));
                    dev_canvas_text_centered(&c, ix - 12, cy - 3, 25, cbuf, ccol);
                }
            }
        }

        /* 4. Live Stamp Ghost following the cursor over the game map */
        if (dev_ui.stamp_kind >= 0 && dev_ui.hover_in_pic) {
            ParticleEmitter ghost = make_emitter_from_kind(dev_ui.stamp_kind, 0.0f, 0.0f);
            int gx = (int)roundf(dev_ui.hover_pic_x);
            int gy = (int)roundf(dev_ui.hover_pic_y);
            int gsx = (int)roundf(ghost.spread_x > 48.0f ? 48.0f : (ghost.spread_x < 5.0f ? 5.0f : ghost.spread_x));
            int gsy = (int)roundf(ghost.spread_y > 36.0f ? 36.0f : (ghost.spread_y < 4.0f ? 4.0f : ghost.spread_y));
            u32 gcol = dev_rgba(110, 245, 148, 230);
            gizmo_dashed_rect(&c, gx - gsx, gy - gsy, gx + gsx, gy + gsy, gcol, 2);
            dev_canvas_fill(&c, gx - 3, gy, 7, 1, gcol);
            dev_canvas_fill(&c, gx, gy - 3, 1, 7, gcol);
        }
    }

    nshvc_image_write(gizmo_img, gizmo_pixels);
    float corners[6] = { vx, vy, vx + vw, vy, vx, vy + vh };
    nshvc_overlay_set(DEV_GIZMO_OVERLAY_ID, gizmo_img, corners, 1.0f);
    gizmo_shown = true;
}
