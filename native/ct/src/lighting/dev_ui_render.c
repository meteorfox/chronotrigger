/*
 * dev_ui_render.c: renders the 5-tab F9 lighting editor panel onto a DevCanvas.
 */
#include <math.h>
#include <stdio.h>

#include "lighting/dev_lighting_ui.h"
#include "lighting/dev_ui_internal.h"
#include "system/settings.h"

typedef struct UiPalette {
    u32 bg;
    u32 border;
    u32 header_bg;
    u32 txt;
    u32 txt_dim;
    u32 track_bg;
    u32 track_fill;
    u32 track_hot;
    u32 track_cyan;
    u32 track_green;
    u32 track_red;
    u32 knob_col;
    u32 btn_bg;
    u32 btn_hot;
    u32 tab_active;
    u32 tab_border;
} UiPalette;

static UiPalette ui_palette(void)
{
    return (UiPalette){
        .bg          = dev_rgba(14, 18, 28, 228),
        .border      = dev_rgba(76, 94, 128, 240),
        .header_bg   = dev_rgba(24, 32, 48, 248),
        .txt         = dev_rgba(234, 240, 250, 255),
        .txt_dim     = dev_rgba(156, 172, 198, 255),
        .track_bg    = dev_rgba(38, 46, 64, 255),
        .track_fill  = dev_rgba(240, 152, 62, 255),
        .track_hot   = dev_rgba(255, 196, 96, 255),
        .track_cyan  = dev_rgba(94, 196, 245, 255),
        .track_green = dev_rgba(110, 224, 138, 255),
        .track_red   = dev_rgba(240, 108, 96, 255),
        .knob_col    = dev_rgba(248, 250, 255, 255),
        .btn_bg      = dev_rgba(32, 42, 62, 245),
        .btn_hot     = dev_rgba(56, 74, 110, 255),
        .tab_active  = dev_rgba(64, 86, 128, 255),
        .tab_border  = dev_rgba(134, 170, 224, 255)
    };
}

static void draw_picker_row(DevCanvas *c, const UiPalette *p, int y, int h, const char *label,
                            bool arrows_enabled, int prev_hover, int next_hover,
                            u32 label_col, u32 mid_bg, u32 box_border)
{
    dev_canvas_fill(c, PAD_X, y, 24, h, (arrows_enabled && dev_ui.hover_ctrl == prev_hover) ? p->btn_hot : p->btn_bg);
    dev_canvas_stroke(c, PAD_X, y, 24, h, box_border);
    dev_canvas_text(c, PAD_X + 9, y + 5, "<", arrows_enabled ? p->txt : p->txt_dim);

    int mid_x = PAD_X + 26;
    int mid_w = PANEL_W - 2 * PAD_X - 52;
    dev_canvas_fill(c, mid_x, y, mid_w, h, mid_bg);
    dev_canvas_stroke(c, mid_x, y, mid_w, h, box_border);
    dev_canvas_text_centered(c, mid_x, y + 5, mid_w, label, label_col);

    dev_canvas_fill(c, PANEL_W - PAD_X - 24, y, 24, h,
                    (arrows_enabled && dev_ui.hover_ctrl == next_hover) ? p->btn_hot : p->btn_bg);
    dev_canvas_stroke(c, PANEL_W - PAD_X - 24, y, 24, h, box_border);
    dev_canvas_text(c, PANEL_W - PAD_X - 15, y + 5, ">", arrows_enabled ? p->txt : p->txt_dim);
}

static void render_header_and_tabs(DevCanvas *c, const UiPalette *p, int esi, int src, int shown_shadow)
{
    const LightingGlobal *G = lighting_config_global();

    dev_canvas_fill(c, 0, 0, PANEL_W, PANEL_H, p->bg);
    dev_canvas_fill(c, 0, 0, PANEL_W, HEADER_H, p->header_bg);
    dev_canvas_stroke(c, 0, 0, PANEL_W, PANEL_H, p->border);
    dev_canvas_fill(c, 0, HEADER_H, PANEL_W, 1, p->border);

    char title[40];
    snprintf(title, sizeof title, "%s 0X%03X [F9/F10]",
             lighting_config_editor_mode() ? "EDIT" : "LIGHT",
             dev_ui.current_place == 0xFFFF ? 0u : (unsigned)dev_ui.current_place);
    dev_canvas_text(c, PAD_X, 7, title, p->txt);

    /* Header swatches: Ambient, Directional Sun/Moon, Active Light Source */
    float sw_ar = (esi >= 0 && (dev_ui.live_scene.states[esi].mood_mask & LIGHT_MOOD_AMBIENT))
                ? dev_ui.live_scene.states[esi].ambient_r : dev_ui.live_scene.ambient_r;
    float sw_ag = (esi >= 0 && (dev_ui.live_scene.states[esi].mood_mask & LIGHT_MOOD_AMBIENT))
                ? dev_ui.live_scene.states[esi].ambient_g : dev_ui.live_scene.ambient_g;
    float sw_ab = (esi >= 0 && (dev_ui.live_scene.states[esi].mood_mask & LIGHT_MOOD_AMBIENT))
                ? dev_ui.live_scene.states[esi].ambient_b : dev_ui.live_scene.ambient_b;
    float sw_dr = (esi >= 0 && (dev_ui.live_scene.states[esi].mood_mask & LIGHT_MOOD_DIR_COLOR))
                ? dev_ui.live_scene.states[esi].dir_r : dev_ui.live_scene.dir_r;
    float sw_dg = (esi >= 0 && (dev_ui.live_scene.states[esi].mood_mask & LIGHT_MOOD_DIR_COLOR))
                ? dev_ui.live_scene.states[esi].dir_g : dev_ui.live_scene.dir_g;
    float sw_db = (esi >= 0 && (dev_ui.live_scene.states[esi].mood_mask & LIGHT_MOOD_DIR_COLOR))
                ? dev_ui.live_scene.states[esi].dir_b : dev_ui.live_scene.dir_b;
    u32 amb_sw = dev_rgba((u8)(dev_clampf(sw_ar + G->ambient_lift, 0, 1) * 255.0f),
                          (u8)(dev_clampf(sw_ag + G->ambient_lift, 0, 1) * 255.0f),
                          (u8)(dev_clampf(sw_ab + G->ambient_lift, 0, 1) * 255.0f), 255);
    u32 dir_sw = dev_rgba((u8)(dev_clampf(sw_dr, 0, 1) * 255.0f),
                          (u8)(dev_clampf(sw_dg, 0, 1) * 255.0f),
                          (u8)(dev_clampf(sw_db, 0, 1) * 255.0f), 255);
    u32 lit_sw = dev_ui.live_scene.source_count > 0
               ? dev_rgba((u8)(dev_clampf(dev_ui.live_scene.sources[src].r, 0, 1) * 255.0f),
                          (u8)(dev_clampf(dev_ui.live_scene.sources[src].g, 0, 1) * 255.0f),
                          (u8)(dev_clampf(dev_ui.live_scene.sources[src].b, 0, 1) * 255.0f), 255)
               : p->track_bg;
    dev_canvas_fill(c, PANEL_W - 49, 5, 11, 11, amb_sw); dev_canvas_stroke(c, PANEL_W - 49, 5, 11, 11, p->border);
    dev_canvas_fill(c, PANEL_W - 34, 5, 11, 11, dir_sw); dev_canvas_stroke(c, PANEL_W - 34, 5, 11, 11, p->border);
    dev_canvas_fill(c, PANEL_W - 19, 5, 11, 11, lit_sw); dev_canvas_stroke(c, PANEL_W - 19, 5, 11, 11, p->border);

    /* Top quick toggles: Lighting Mode, 2D Particles [F7], Shadow Shape, and Debug Guides [F10] */
    LightingMode m = settings_lighting();
    const char *mname = m == LIGHTING_SMOOTH ? "L:SMOOTH" :
                        m == LIGHTING_PIXEL  ? "L:PIXEL"  : "L:OFF";
    dev_canvas_fill(c, BAR_MODE_X, BAR_Y, BAR_MODE_W, BAR_H,
                    dev_ui.hover_ctrl == HOVER_MODE ? p->btn_hot : p->btn_bg);
    dev_canvas_stroke(c, BAR_MODE_X, BAR_Y, BAR_MODE_W, BAR_H, p->border);
    dev_canvas_text_centered(c, BAR_MODE_X, BAR_Y + 5, BAR_MODE_W, mname, m == LIGHTING_OFF ? p->txt_dim : p->track_hot);

    bool part_on = settings_particles();
    const char *pname = part_on ? "PART:ON" : "PART:OFF";
    dev_canvas_fill(c, BAR_PART_X, BAR_Y, BAR_PART_W, BAR_H,
                    part_on ? p->tab_active : (dev_ui.hover_ctrl == HOVER_PARTICLES && m != LIGHTING_OFF ? p->btn_hot : p->btn_bg));
    dev_canvas_stroke(c, BAR_PART_X, BAR_Y, BAR_PART_W, BAR_H, part_on ? p->tab_border : p->border);
    dev_canvas_text_centered(c, BAR_PART_X, BAR_Y + 5, BAR_PART_W, pname,
                             m == LIGHTING_OFF ? p->txt_dim : part_on ? p->track_green : p->txt_dim);

    const char *sname = shown_shadow == NSHVC_SHADOW_SPRITE ? "SH:SPR" : "SH:OVAL";
    dev_canvas_fill(c, BAR_SHAD_X, BAR_Y, BAR_SHAD_W, BAR_H,
                    dev_ui.hover_ctrl == HOVER_SHAD_STYLE ? p->btn_hot : p->btn_bg);
    dev_canvas_stroke(c, BAR_SHAD_X, BAR_Y, BAR_SHAD_W, BAR_H, p->border);
    dev_canvas_text_centered(c, BAR_SHAD_X, BAR_Y + 5, BAR_SHAD_W, sname, p->track_cyan);

    const char *gname = dev_ui.guides_on ? "GD:ON" : "GD:OFF";
    dev_canvas_fill(c, BAR_GUIDE_X, BAR_Y, BAR_GUIDE_W, BAR_H,
                    dev_ui.guides_on ? p->tab_active : (dev_ui.hover_ctrl == HOVER_GUIDES ? p->btn_hot : p->btn_bg));
    dev_canvas_stroke(c, BAR_GUIDE_X, BAR_Y, BAR_GUIDE_W, BAR_H, dev_ui.guides_on ? p->tab_border : p->border);
    dev_canvas_text_centered(c, BAR_GUIDE_X, BAR_Y + 5, BAR_GUIDE_W, gname, dev_ui.guides_on ? p->track_hot : p->txt_dim);

    /* 6 Category Tabs: GLB | SCN | LGT | BLK | SPR | FX */
    static const char *tab_names[TAB_COUNT] = { "GLB", "SCN", "LGT", "BLK", "SPR", "FX" };
    static const int tab_hover_ids[TAB_COUNT] = {
        HOVER_TAB_GLOBAL, HOVER_TAB_SCENE, HOVER_TAB_LIGHT, HOVER_TAB_BLK, HOVER_TAB_SPRITE, HOVER_TAB_FX
    };
    int tab_w = (PANEL_W - 2 * PAD_X - (TAB_COUNT - 1) * 2) / TAB_COUNT;
    for (int t = 0; t < TAB_COUNT; t++) {
        int tx = PAD_X + t * (tab_w + 2);
        bool active = (t == dev_ui.current_tab);
        bool hot = (dev_ui.hover_ctrl == tab_hover_ids[t]);
        dev_canvas_fill(c, tx, TABS_Y, tab_w, TABS_H, active ? p->tab_active : hot ? p->btn_hot : p->btn_bg);
        dev_canvas_stroke(c, tx, TABS_Y, tab_w, TABS_H, active ? p->tab_border : p->border);
        dev_canvas_text_centered(c, tx, TABS_Y + 5, tab_w, tab_names[t], active ? p->txt : p->txt_dim);
    }

    /* Optional State Preview / Selector Bar (shown whenever scene defines [[states]]) */
    if (dev_ui_show_state_bar()) {
        char stbuf[44];
        u32 st_col = p->track_cyan;
        u32 st_bg = p->header_bg;
        if (dev_ui.preview_state == DEV_STATE_AUTO) {
            const char *live_lbl = (esi >= 0) ? dev_ui.live_scene.states[esi].label : "BASE";
            snprintf(stbuf, sizeof stbuf, "AUTO: %s", live_lbl);
            st_col = (esi >= 0) ? p->track_green : p->txt_dim;
        } else if (dev_ui.preview_state == DEV_STATE_BASE) {
            snprintf(stbuf, sizeof stbuf, "PREVIEW: BASE");
            st_col = p->track_hot;
            st_bg = dev_rgba(44, 38, 28, 245);
        } else {
            snprintf(stbuf, sizeof stbuf, "PRV: %s", dev_ui.live_scene.states[dev_ui.preview_state].label);
            st_col = p->track_hot;
            st_bg = dev_rgba(44, 38, 28, 245);
        }
        stbuf[31] = '\0';
        draw_picker_row(c, p, STATE_Y, STATE_H, stbuf, true, HOVER_STATE_PREV, HOVER_STATE_NEXT,
                        st_col, st_bg, dev_ui.preview_state == DEV_STATE_AUTO ? p->border : p->track_hot);
    }
}

static void render_light_tab_bars(DevCanvas *c, const UiPalette *p, int src)
{
    int sub_y = dev_ui_sub_y();
    int act_y = dev_ui_act_y();
    int cp_y = dev_ui_cp_y();
    int prs_y = dev_ui_prs_y();
    int when_y = dev_ui_when_y();
    bool has_src = dev_ui.live_scene.source_count > 0;
    bool has_state_bar = dev_ui_show_state_bar();

    if (has_src) {
        bool linked = dev_ui.live_scene.sources[src].preset_id[0] != '\0';
        char sbuf[40];
        snprintf(sbuf, sizeof sbuf, "%d/%d %s%s", src + 1, dev_ui.live_scene.source_count,
                 dev_ui.live_scene.sources[src].name, linked ? " [P]" : "");
        draw_picker_row(c, p, sub_y, SUB_H, sbuf, dev_ui.live_scene.source_count > 1,
                        HOVER_SUB_PREV, HOVER_SUB_NEXT,
                        linked ? p->track_cyan : p->track_hot, p->header_bg, p->border);
    } else {
        draw_picker_row(c, p, sub_y, SUB_H, "NO LIGHTS YET", false,
                        HOVER_SUB_PREV, HOVER_SUB_NEXT, p->txt_dim, p->header_bg, p->border);
    }

    /* Action bar: [TYPE:POINT|SPOT|AREA] [+ADD] [PLACE] [DEL] */
    const char *tname = !has_src ? "TYPE:---"
                      : dev_ui.live_scene.sources[src].shape == NSHVC_LIGHT_AREA ? "TYPE:AREA"
                      : dev_ui.live_scene.sources[src].shape == NSHVC_LIGHT_SPOT ? "TYPE:SPOT"
                      : "TYPE:POINT";
    dev_canvas_fill(c, ACT_TYPE_X, act_y, ACT_TYPE_W, ACT_H,
                    (has_src && dev_ui.hover_ctrl == HOVER_LIGHT_TYPE) ? p->btn_hot : p->btn_bg);
    dev_canvas_stroke(c, ACT_TYPE_X, act_y, ACT_TYPE_W, ACT_H, p->border);
    dev_canvas_text_centered(c, ACT_TYPE_X, act_y + 5, ACT_TYPE_W, tname, has_src ? p->track_cyan : p->txt_dim);

    bool can_add = dev_ui.live_scene.source_count < LIGHT_GROUPS_MAX && dev_ui.live_scene.light_count < LIGHT_PLACED_MAX;
    dev_canvas_fill(c, ACT_ADD_X, act_y, ACT_ADD_W, ACT_H,
                    (can_add && dev_ui.hover_ctrl == HOVER_LIGHT_ADD) ? p->btn_hot : p->btn_bg);
    dev_canvas_stroke(c, ACT_ADD_X, act_y, ACT_ADD_W, ACT_H, can_add ? p->track_green : p->border);
    dev_canvas_text_centered(c, ACT_ADD_X, act_y + 5, ACT_ADD_W, "+ADD", can_add ? p->track_green : p->txt_dim);

    dev_canvas_fill(c, ACT_PLACE_X, act_y, ACT_PLACE_W, ACT_H,
                    dev_ui.place_mode ? p->tab_active
                    : (has_src && dev_ui.hover_ctrl == HOVER_LIGHT_PLACE) ? p->btn_hot : p->btn_bg);
    dev_canvas_stroke(c, ACT_PLACE_X, act_y, ACT_PLACE_W, ACT_H, dev_ui.place_mode ? p->track_hot : p->border);
    dev_canvas_text_centered(c, ACT_PLACE_X, act_y + 5, ACT_PLACE_W,
                             dev_ui.place_mode ? "PLACE:ON" : "PLACE",
                             dev_ui.place_mode ? p->track_hot : (has_src ? p->txt : p->txt_dim));

    dev_canvas_fill(c, ACT_DEL_X, act_y, ACT_DEL_W, ACT_H,
                    (has_src && dev_ui.hover_ctrl == HOVER_LIGHT_DEL) ? p->btn_hot : p->btn_bg);
    dev_canvas_stroke(c, ACT_DEL_X, act_y, ACT_DEL_W, ACT_H, p->border);
    dev_canvas_text_centered(c, ACT_DEL_X, act_y + 5, ACT_DEL_W, "DEL", has_src ? p->track_red : p->txt_dim);

    /* Copy/Paste + Shadow Toggle + Beam Inspector bar: [CPY] [P.NEW] [P.ON] [SHD:..] [BEAM] */
    dev_canvas_fill(c, CP_COPY_X, cp_y, CP_COPY_W, CP_H,
                    (has_src && dev_ui.hover_ctrl == HOVER_LIGHT_COPY) ? p->btn_hot : p->btn_bg);
    dev_canvas_stroke(c, CP_COPY_X, cp_y, CP_COPY_W, CP_H, p->border);
    dev_canvas_text_centered(c, CP_COPY_X, cp_y + 5, CP_COPY_W, "CPY", has_src ? p->txt : p->txt_dim);

    bool can_paste_new = dev_ui.clipboard.valid && dev_ui.live_scene.light_count < LIGHT_PLACED_MAX;
    dev_canvas_fill(c, CP_PASTE_NEW_X, cp_y, CP_PASTE_NEW_W, CP_H,
                    (can_paste_new && dev_ui.hover_ctrl == HOVER_LIGHT_PASTE_NEW) ? p->btn_hot : p->btn_bg);
    dev_canvas_stroke(c, CP_PASTE_NEW_X, cp_y, CP_PASTE_NEW_W, CP_H, can_paste_new ? p->track_green : p->border);
    dev_canvas_text_centered(c, CP_PASTE_NEW_X, cp_y + 5, CP_PASTE_NEW_W, "P.NEW",
                             can_paste_new ? p->track_green : p->txt_dim);

    bool can_paste_on = dev_ui.clipboard.valid && has_src;
    dev_canvas_fill(c, CP_PASTE_ON_X, cp_y, CP_PASTE_ON_W, CP_H,
                    (can_paste_on && dev_ui.hover_ctrl == HOVER_LIGHT_PASTE_ON) ? p->btn_hot : p->btn_bg);
    dev_canvas_stroke(c, CP_PASTE_ON_X, cp_y, CP_PASTE_ON_W, CP_H, can_paste_on ? p->track_cyan : p->border);
    dev_canvas_text_centered(c, CP_PASTE_ON_X, cp_y + 5, CP_PASTE_ON_W, "P.ON",
                             can_paste_on ? p->track_cyan : p->txt_dim);

    bool has_shad_target = false;
    bool shad_on = dev_ui_selected_light_casts_shadows(&has_shad_target);
    dev_canvas_fill(c, CP_SHAD_X, cp_y, CP_SHAD_W, CP_H,
                    (has_shad_target && shad_on) ? p->tab_active
                    : (has_shad_target && dev_ui.hover_ctrl == HOVER_LIGHT_SHADOWS) ? p->btn_hot : p->btn_bg);
    dev_canvas_stroke(c, CP_SHAD_X, cp_y, CP_SHAD_W, CP_H,
                      (has_shad_target && shad_on) ? p->track_green : p->border);
    dev_canvas_text_centered(c, CP_SHAD_X, cp_y + 5, CP_SHAD_W,
                             !has_shad_target ? "SHD:--" : (shad_on ? "SHD:ON" : "SHD:OFF"),
                             !has_shad_target ? p->txt_dim : (shad_on ? p->track_green : p->txt_dim));

    bool has_beam_fx = has_src && (dev_ui.live_scene.sources[src].shaft_strength > 0.005f ||
                                   dev_ui.live_scene.sources[src].shaft_gobo > 0.005f ||
                                   dev_ui.live_scene.sources[src].has_particles);
    bool insp_open = (dev_ui.inspector_kind == INSP_LIGHT_BEAM);
    const char *mote_lbl = !has_src ? "BEAM"
                         : insp_open ? "BEAM <"
                         : has_beam_fx ? "BEAM:ON"
                         : "BEAM >";
    dev_canvas_fill(c, CP_MOTES_X, cp_y, CP_MOTES_W, CP_H,
                    insp_open ? p->tab_active
                    : (has_src && dev_ui.hover_ctrl == HOVER_LIGHT_MOTES) ? p->btn_hot : p->btn_bg);
    dev_canvas_stroke(c, CP_MOTES_X, cp_y, CP_MOTES_W, CP_H,
                      (insp_open || has_beam_fx) ? p->track_hot : p->border);
    dev_canvas_text_centered(c, CP_MOTES_X, cp_y + 5, CP_MOTES_W, mote_lbl,
                             (insp_open || has_beam_fx) ? p->track_hot : (has_src ? p->txt : p->txt_dim));

    /* Era Light Presets bar: [ERA] [<] [PRESET NAME] [>] [+] [=] */
    int era_n = dev_ui_count_templates_in_era(dev_ui.preset_era);
    if (era_n > 0 && dev_ui.preset_era_slot >= era_n) {
        dev_ui.preset_era_slot = 0;
    }
    const LightTemplate *cur_lt = era_n > 0 ? dev_ui_nth_template_in_era(dev_ui.preset_era, dev_ui.preset_era_slot) : NULL;
    dev_canvas_fill(c, PRS_ERA_X, prs_y, PRS_ERA_W, PRS_H,
                    dev_ui.hover_ctrl == HOVER_PRS_ERA ? p->btn_hot : p->tab_active);
    dev_canvas_stroke(c, PRS_ERA_X, prs_y, PRS_ERA_W, PRS_H,
                      dev_ui.hover_ctrl == HOVER_PRS_ERA ? p->tab_border : p->border);
    dev_canvas_text_centered(c, PRS_ERA_X, prs_y + 5, PRS_ERA_W, lighting_config_era_label(dev_ui.preset_era), p->track_hot);

    dev_canvas_fill(c, PRS_PREV_X, prs_y, PRS_PREV_W, PRS_H,
                    (era_n > 1 && dev_ui.hover_ctrl == HOVER_PRS_PREV) ? p->btn_hot : p->btn_bg);
    dev_canvas_stroke(c, PRS_PREV_X, prs_y, PRS_PREV_W, PRS_H, p->border);
    dev_canvas_text_centered(c, PRS_PREV_X, prs_y + 5, PRS_PREV_W, "<", era_n > 1 ? p->txt : p->txt_dim);

    bool can_add_prs = cur_lt != NULL && dev_ui.live_scene.light_count < LIGHT_PLACED_MAX;
    dev_canvas_fill(c, PRS_NAME_X, prs_y, PRS_NAME_W, PRS_H,
                    dev_ui.preset_dropdown_open ? p->tab_active
                    : (cur_lt != NULL && dev_ui.hover_ctrl == HOVER_PRS_NAME) ? p->btn_hot : p->header_bg);
    dev_canvas_stroke(c, PRS_NAME_X, prs_y, PRS_NAME_W, PRS_H,
                      dev_ui.preset_dropdown_open ? p->track_cyan : p->border);
    if (cur_lt != NULL) {
        u32 psw = dev_rgba((u8)(dev_clampf(cur_lt->tuning.r, 0, 1) * 255.0f),
                           (u8)(dev_clampf(cur_lt->tuning.g, 0, 1) * 255.0f),
                           (u8)(dev_clampf(cur_lt->tuning.b, 0, 1) * 255.0f), 255);
        dev_canvas_fill(c, PRS_NAME_X + 4, prs_y + 5, 6, 6, psw);
        dev_canvas_stroke(c, PRS_NAME_X + 4, prs_y + 5, 6, 6, p->border);
        char pbuf[18];
        snprintf(pbuf, sizeof pbuf, "%.15s", cur_lt->tuning.name);
        dev_canvas_text(c, PRS_NAME_X + 13, prs_y + 5, pbuf, p->txt);

        int cx = PRS_NAME_X + PRS_NAME_W - 10;
        int cy = prs_y + 7;
        u32 ccol = dev_ui.preset_dropdown_open ? p->track_cyan : p->txt_dim;
        if (dev_ui.preset_dropdown_open) {
            dev_canvas_fill(c, cx + 2, cy,     1, 1, ccol);
            dev_canvas_fill(c, cx + 1, cy + 1, 3, 1, ccol);
            dev_canvas_fill(c, cx,     cy + 2, 5, 1, ccol);
        } else {
            dev_canvas_fill(c, cx,     cy,     5, 1, ccol);
            dev_canvas_fill(c, cx + 1, cy + 1, 3, 1, ccol);
            dev_canvas_fill(c, cx + 2, cy + 2, 1, 1, ccol);
        }
    } else {
        dev_canvas_text_centered(c, PRS_NAME_X, prs_y + 5, PRS_NAME_W, "NO PRESETS", p->txt_dim);
    }

    dev_canvas_fill(c, PRS_NEXT_X, prs_y, PRS_NEXT_W, PRS_H,
                    (era_n > 1 && dev_ui.hover_ctrl == HOVER_PRS_NEXT) ? p->btn_hot : p->btn_bg);
    dev_canvas_stroke(c, PRS_NEXT_X, prs_y, PRS_NEXT_W, PRS_H, p->border);
    dev_canvas_text_centered(c, PRS_NEXT_X, prs_y + 5, PRS_NEXT_W, ">", era_n > 1 ? p->txt : p->txt_dim);

    dev_canvas_fill(c, PRS_ADD_X, prs_y, PRS_ADD_W, PRS_H,
                    (can_add_prs && dev_ui.hover_ctrl == HOVER_PRS_ADD) ? p->btn_hot : p->btn_bg);
    dev_canvas_stroke(c, PRS_ADD_X, prs_y, PRS_ADD_W, PRS_H, can_add_prs ? p->track_green : p->border);
    dev_canvas_text_centered(c, PRS_ADD_X, prs_y + 5, PRS_ADD_W, "+", can_add_prs ? p->track_green : p->txt_dim);

    bool can_apply_prs = cur_lt != NULL && has_src;
    dev_canvas_fill(c, PRS_APPLY_X, prs_y, PRS_APPLY_W, PRS_H,
                    (can_apply_prs && dev_ui.hover_ctrl == HOVER_PRS_APPLY) ? p->btn_hot : p->btn_bg);
    dev_canvas_stroke(c, PRS_APPLY_X, prs_y, PRS_APPLY_W, PRS_H, can_apply_prs ? p->track_cyan : p->border);
    dev_canvas_text_centered(c, PRS_APPLY_X, prs_y + 5, PRS_APPLY_W, "=", can_apply_prs ? p->track_cyan : p->txt_dim);

    if (has_state_bar) {
        const char *cond = has_src ? dev_ui_selected_source_only_when() : "";
        char wbuf[44];
        if (!has_src) {
            snprintf(wbuf, sizeof wbuf, "WHEN: ---");
        } else if (cond[0] == '\0') {
            snprintf(wbuf, sizeof wbuf, "WHEN: ALWAYS");
        } else {
            bool neg = (cond[0] == '!');
            int si = lighting_scene_find_state(&dev_ui.live_scene, neg ? (cond + 1) : cond);
            const char *lbl = si >= 0 ? dev_ui.live_scene.states[si].label : (neg ? (cond + 1) : cond);
            snprintf(wbuf, sizeof wbuf, "WHEN: %s%s", neg ? "NOT " : "", lbl);
        }
        wbuf[38] = '\0';
        u32 wcol = !has_src ? p->txt_dim
                 : cond[0] == '\0' ? p->txt
                 : dev_ui_only_when_active(cond) ? p->track_green : p->track_red;
        dev_canvas_fill(c, PAD_X, when_y, PANEL_W - 2 * PAD_X, WHEN_H,
                        (has_src && dev_ui.hover_ctrl == HOVER_LIGHT_WHEN) ? p->btn_hot : p->btn_bg);
        dev_canvas_stroke(c, PAD_X, when_y, PANEL_W - 2 * PAD_X, WHEN_H, p->border);
        dev_canvas_text_centered(c, PAD_X, when_y + 5, PANEL_W - 2 * PAD_X, wbuf, wcol);
    }

    if (!has_src) {
        int sy_empty = dev_ui_sliders_y();
        dev_canvas_text(c, PAD_X + 6, sy_empty + 16, "NO LOCAL LIGHTS IN SCENE.", p->txt_dim);
        dev_canvas_text(c, PAD_X + 6, sy_empty + 32, "CLICK [+ADD] TO DROP ONE", p->track_green);
        dev_canvas_text(c, PAD_X + 6, sy_empty + 46, "THEN CYCLE TYPE:", p->txt_dim);
        dev_canvas_text(c, PAD_X + 6, sy_empty + 62, "POINT = BULB / TORCH 360", p->track_hot);
        dev_canvas_text(c, PAD_X + 6, sy_empty + 76, "SPOT  = CONE / SCONCE", p->track_cyan);
        dev_canvas_text(c, PAD_X + 6, sy_empty + 90, "AREA  = WINDOW / PANEL", p->track_cyan);
    }
}

static void render_tab_sub_header(DevCanvas *c, const UiPalette *p, int esi, int src, int shown_shadow)
{
    const LightingGlobal *G = lighting_config_global();
    int sub_y = dev_ui_sub_y();

    if (dev_ui.current_tab == TAB_GLOBAL) {
        int pidx = lighting_config_find_preset(G->default_preset);
        const char *plabel = pidx >= 0 ? lighting_config_preset_at(pidx)->label : G->default_preset;
        char sbuf[40];
        snprintf(sbuf, sizeof sbuf, "DEF: %s", plabel);
        draw_picker_row(c, p, sub_y, SUB_H, sbuf, lighting_config_preset_count() > 1,
                        HOVER_SUB_PREV, HOVER_SUB_NEXT, p->track_cyan, p->header_bg, p->border);
    } else if (dev_ui.current_tab == TAB_SCENE) {
        const char *cur_pid = (esi >= 0) ? dev_ui.live_scene.states[esi].preset_id : dev_ui.live_scene.preset_id;
        int pidx = lighting_config_find_preset(cur_pid);
        const char *plabel = pidx >= 0 ? lighting_config_preset_at(pidx)->label
                           : (cur_pid[0] != '\0' ? cur_pid : (esi >= 0 ? "OVERRIDE" : "CUSTOM"));
        char sbuf[40];
        snprintf(sbuf, sizeof sbuf, "MOOD: %s", plabel);
        draw_picker_row(c, p, sub_y, SUB_H, sbuf, lighting_config_preset_count() > 1,
                        HOVER_SUB_PREV, HOVER_SUB_NEXT, p->track_hot, p->header_bg, p->border);
    } else if (dev_ui.current_tab == TAB_LIGHT) {
        render_light_tab_bars(c, p, src);
    } else if (dev_ui.current_tab == TAB_BLK) {
        dev_ui_blockers_render_bars(c);
    } else if (dev_ui.current_tab == TAB_FX) {
        dev_ui_fx_render_bars(c);
    } else {
        const char *sh_desc = shown_shadow == NSHVC_SHADOW_SPRITE
                            ? "SHAPE: SPRITE SILHOUETTE"
                            : "SHAPE: SOFT OVAL";
        dev_canvas_fill(c, PAD_X, sub_y, PANEL_W - 2 * PAD_X, SUB_H,
                        dev_ui.hover_ctrl == HOVER_SHAD_STYLE ? p->btn_hot : p->btn_bg);
        dev_canvas_stroke(c, PAD_X, sub_y, PANEL_W - 2 * PAD_X, SUB_H, p->border);
        dev_canvas_text_centered(c, PAD_X, sub_y + 5, PANEL_W - 2 * PAD_X, sh_desc, p->track_cyan);
    }
}

static void render_sliders(DevCanvas *c, const UiPalette *p)
{
    const SliderDef *defs = NULL;
    int scount = 0;
    dev_ui_tab_sliders(&defs, &scount);
    int sy0 = dev_ui_sliders_y();
    int rh = dev_ui_row_h();

    for (int i = 0; i < scount; i++) {
        const SliderDef *s = &defs[i];
        int ry = sy0 + i * rh;
        bool hot = (i == dev_ui.active_slider || i == dev_ui.hover_slider);
        bool st_ovr = dev_ui_slider_is_state_overridden(s);
        float val = dev_ui_slider_get(i);
        float frac = dev_clampf((val - s->min_v) / (s->max_v - s->min_v), 0.0f, 1.0f);

        if (hot) {
            dev_canvas_fill(c, PAD_X - 2, ry - 1, PANEL_W - 2 * PAD_X + 4, rh - 1, dev_rgba(30, 38, 56, 200));
        }
        dev_canvas_text(c, PAD_X, ry + 3, s->label, hot ? p->txt : st_ovr ? p->track_hot : p->txt_dim);

        int ty = ry + 4;
        dev_canvas_fill(c, TRACK_X, ty, TRACK_W, TRACK_H, p->track_bg);
        int fill_w = (int)roundf(frac * (float)TRACK_W);
        u32 bar_col = hot ? p->track_hot : p->track_fill;
        if (s->color_tag == 1) {
            bar_col = dev_rgba(230, 88, 76, 255);
        } else if (s->color_tag == 2) {
            bar_col = dev_rgba(96, 210, 118, 255);
        } else if (s->color_tag == 3) {
            bar_col = dev_rgba(94, 152, 245, 255);
        } else if (s->color_tag == 4) {
            bar_col = hot ? dev_rgba(142, 224, 255, 255) : p->track_cyan;
        }
        dev_canvas_fill(c, TRACK_X, ty, fill_w, TRACK_H, bar_col);

        /* Saved / default baseline tick mark */
        bool has_base = false;
        float base_val = dev_ui_slider_get_saved(i, &has_base);
        bool modified = false;
        if (has_base) {
            float bfrac = dev_clampf((base_val - s->min_v) / (s->max_v - s->min_v), 0.0f, 1.0f);
            int bx = TRACK_X + (int)roundf(bfrac * (float)TRACK_W);
            modified = fabsf(val - base_val) > s->step * 0.12f;
            u32 tick_frame = dev_rgba(14, 18, 28, 230);
            u32 tick_col   = modified ? dev_rgba(255, 224, 120, 255) : dev_rgba(210, 224, 245, 220);
            dev_canvas_fill(c, bx - 2, ty - 2, 1, TRACK_H + 4, tick_frame);
            dev_canvas_fill(c, bx + 1, ty - 2, 1, TRACK_H + 4, tick_frame);
            dev_canvas_fill(c, bx - 1, ty - 2, 2, TRACK_H + 4, tick_col);
        }

        int kx = TRACK_X + fill_w - 2;
        dev_canvas_fill(c, kx, ty - 2, 4, TRACK_H + 4, p->knob_col);

        char vbuf[16];
        if (s->decimals == 0) {
            snprintf(vbuf, sizeof vbuf, "%3.0f", val);
        } else if (s->decimals == 1) {
            snprintf(vbuf, sizeof vbuf, "%4.1f", val);
        } else {
            snprintf(vbuf, sizeof vbuf, "%.2f", val);
        }
        dev_canvas_text(c, VAL_X, ry + 3, vbuf, modified ? p->track_hot : p->txt);
    }

    if (dev_ui.current_tab == TAB_SCENE) {
        int by = sy0 + scount * rh + 10;
        bool open_atmos = (dev_ui.inspector_kind == INSP_SCENE_ATMOS);
        bool any_atmos = dev_ui.live_scene.warmth_lift > 0.005f
                      || dev_ui.live_scene.cloud_shadow > 0.005f
                      || dev_ui.live_scene.water_shimmer > 0.005f
                      || dev_ui.live_scene.canopy_dapple > 0.005f;
        dev_canvas_fill(c, PAD_X, by, PANEL_W - 2 * PAD_X, 18,
                        open_atmos ? p->tab_active
                        : (dev_ui.hover_ctrl == HOVER_SCENE_ATMOS ? p->btn_hot : p->btn_bg));
        dev_canvas_stroke(c, PAD_X, by, PANEL_W - 2 * PAD_X, 18,
                          (open_atmos || any_atmos) ? p->track_cyan : p->border);
        dev_canvas_text_centered(c, PAD_X, by + 6, PANEL_W - 2 * PAD_X,
                                 open_atmos ? "ATMOSPHERE & CANOPY  <" : "ATMOSPHERE & CANOPY  >",
                                 (open_atmos || any_atmos) ? p->track_cyan : p->txt);
    }

    if (dev_ui.current_tab == TAB_GLOBAL) {
        int iy = sy0 + scount * rh + 8;
        dev_canvas_fill(c, PAD_X, iy, PANEL_W - 2 * PAD_X, 1, p->border);
        dev_canvas_text(c, PAD_X, iy + 8,  "GLOBAL MULTIPLIERS APPLY TO", p->txt_dim);
        dev_canvas_text(c, PAD_X, iy + 20, "EVERY SCENE IN THE GAME.", p->txt_dim);
        dev_canvas_text(c, PAD_X, iy + 36, "SAVE: LIGHTING/GLOBAL.TOML", p->track_green);
        dev_canvas_text(c, PAD_X, iy + 48, "DROP .TOML FILES TO SHARE!", p->txt_dim);
        char sinfo[44];
        snprintf(sinfo, sizeof sinfo, "SCENE: %s", dev_ui.live_scene.name[0] ? dev_ui.live_scene.name : "DEFAULT");
        sinfo[39] = '\0';
        dev_canvas_text(c, PAD_X, iy + 64, sinfo, p->track_cyan);
    }
}

static void render_footer(DevCanvas *c, const UiPalette *p, int esi, int src)
{
    dev_canvas_fill(c, PAD_X, HINT_Y - 4, PANEL_W - 2 * PAD_X, 1, p->border);
    if (dev_ui.flash_timer > 0 && dev_ui.flash_kind == FLASH_STATUS && dev_ui.flash_msg[0] != '\0') {
        dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, dev_ui.flash_msg, p->track_green);
    } else if (dev_ui.hover_ctrl == HOVER_PARTICLES) {
        dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X,
                                 settings_lighting() == LIGHTING_OFF ? "PARTICLES REQUIRE LIGHTING ON"
                                                                     : "TOGGLE 2D PARTICLES [F7]",
                                 settings_lighting() == LIGHTING_OFF ? p->txt_dim : p->track_green);
    } else if (dev_ui.hover_ctrl == HOVER_LIGHT_COPY) {
        dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, "COPY LIGHT (WORKS ACROSS SCENES)", p->track_cyan);
    } else if (dev_ui.hover_ctrl == HOVER_LIGHT_PASTE_NEW) {
        dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X,
                                 dev_ui.clipboard.valid ? "PASTE COPIED LIGHT AS NEW COPY" : "COPY A LIGHT FIRST TO PASTE",
                                 dev_ui.clipboard.valid ? p->track_green : p->txt_dim);
    } else if (dev_ui.hover_ctrl == HOVER_LIGHT_PASTE_ON) {
        dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X,
                                 dev_ui.clipboard.valid ? "APPLY COPIED SETTINGS TO CURRENT" : "COPY A LIGHT FIRST TO APPLY",
                                 dev_ui.clipboard.valid ? p->track_cyan : p->txt_dim);
    } else if (dev_ui.current_tab == TAB_LIGHT && dev_ui.preset_dropdown_open && dev_ui.preset_dropdown_hover >= 0) {
        const LightTemplate *hlt = dev_ui_nth_template_in_era(dev_ui.preset_era, dev_ui.preset_dropdown_hover);
        if (hlt != NULL) {
            const char *shp = (hlt->tuning.shape == NSHVC_LIGHT_AREA) ? "AREA"
                            : (hlt->tuning.shape == NSHVC_LIGHT_SPOT) ? "SPOT" : "POINT";
            char hbuf[44];
            snprintf(hbuf, sizeof hbuf, "%s | R:%.0f | I:%.2f | CLICK=PICK",
                     shp, hlt->tuning.radius, hlt->tuning.intensity);
            dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, hbuf, p->track_cyan);
        }
    } else if (dev_ui.hover_ctrl == HOVER_PRS_ERA) {
        dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, "CYCLE ERA LIGHT PRESET PACK", p->track_hot);
    } else if (dev_ui.hover_ctrl == HOVER_PRS_NAME) {
        dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X,
                                 dev_ui.preset_dropdown_open ? "CLICK TO CLOSE PRESET LIST" : "CLICK TO BROWSE ERA PRESETS",
                                 p->track_cyan);
    } else if (dev_ui.hover_ctrl == HOVER_PRS_ADD) {
        dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, "ADD SELECTED PRESET TO MAP", p->track_green);
    } else if (dev_ui.hover_ctrl == HOVER_PRS_APPLY) {
        dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, "APPLY PRESET TO SELECTED LIGHT", p->track_cyan);
    } else if (dev_ui.hover_ctrl >= HOVER_FX_STAMP_0 && dev_ui.hover_ctrl <= HOVER_FX_STAMP_7) {
        const char *fmsg = (dev_ui.hover_ctrl == HOVER_FX_STAMP_7) ? "DELETE SELECTED PARTICLE EMITTER"
                         : (dev_ui.hover_ctrl == HOVER_FX_STAMP_0 + 6) ? "CLICK/DRAG TO STAMP ERA FX (CYCLES)"
                         : "DRAG OR CLICK MAP TO STAMP FX";
        dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, fmsg,
                                 dev_ui.hover_ctrl == HOVER_FX_STAMP_7 ? p->track_red : p->track_green);
    } else if (dev_ui.hover_ctrl >= HOVER_FX_Z_BEHIND && dev_ui.hover_ctrl <= HOVER_FX_Z_FRONT) {
        const char *zmsg = (dev_ui.hover_ctrl == HOVER_FX_Z_BEHIND) ? "BEHIND SCENERY & CHARACTERS"
                         : (dev_ui.hover_ctrl == HOVER_FX_Z_FLOOR)  ? "FLOOR LAYER (UNDER PARTY)"
                         : "FOREGROUND (OVER SPRITES)";
        dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, zmsg, p->track_cyan);
    } else if (dev_ui.hover_ctrl == HOVER_FX_EXCL) {
        dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, "TOGGLE RED NO-FLY EXCLUSION RING", p->track_red);
    } else if (dev_ui.hover_ctrl == HOVER_FX_CEIL) {
        dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, "TOGGLE DESPAWN CEILING LINE", p->track_hot);
    } else if (dev_ui.hover_ctrl == HOVER_FX_DLG) {
        dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, "TOGGLE DIALOGUE BOX GHOST CHECK", p->track_cyan);
    } else if (dev_ui.hover_ctrl == HOVER_FX_PARTY) {
        dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, "TOGGLE DRAGGABLE PARTY SILHOUETTES", p->track_green);
    } else if (dev_ui.hover_slider >= 0) {
        dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, "TICK=SAVED/DEF | R-CLICK: SNAP", p->txt_dim);
    } else if (dev_ui.current_tab == TAB_FX) {
        if (dev_ui.stamp_kind >= 0) {
            dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, "CLICK MAP: DROP | R-CLICK: CANCEL", p->track_green);
        } else {
            dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, "DRAG HANDLES | F7:FX | SPACE: HIDE", p->track_cyan);
        }
    } else if (dev_ui.current_tab == TAB_LIGHT) {
        if (dev_ui.live_scene.source_count <= 0) {
            dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, "USE +ADD OR PRESET + FOR LIGHTS", p->txt_dim);
        } else if (!dev_ui_source_is_active_on_screen(dev_ui.live_scene.sources[src].name)) {
            const char *msg = dev_ui_source_has_tile_rule(dev_ui.live_scene.sources[src].name)
                            ? "INACTIVE (TILE NOT ON SCREEN)"
                            : "INACTIVE IN CURRENT STATE";
            dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, msg, p->txt_dim);
        } else if (dev_ui.place_mode) {
            dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, "L-DRAG MAP: MOVE | R-DRAG: AIM", p->track_hot);
        } else if (dev_ui.live_scene.sources[src].shape != NSHVC_LIGHT_POINT) {
            dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, "DRAG DOT: MOVE | R-DRAG: AIM", p->track_cyan);
        } else {
            dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, "DRAG MARKER OR [PLACE] TO MOVE", p->txt_dim);
        }
    } else if (dev_ui.current_tab == TAB_SCENE) {
        char hbuf[44];
        if (esi >= 0) {
            snprintf(hbuf, sizeof hbuf, "EDITING STATE: %s", dev_ui.live_scene.states[esi].label);
        } else {
            snprintf(hbuf, sizeof hbuf, "%s%s",
                     dev_ui.live_scene.name[0] ? dev_ui.live_scene.name : "DEFAULT SCENE",
                     dev_ui.live_scene.indoor ? " (INDOOR)" : "");
        }
        hbuf[41] = '\0';
        dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, hbuf, esi >= 0 ? p->track_hot : p->track_cyan);
    } else {
        dev_canvas_text_centered(c, PAD_X, HINT_Y, PANEL_W - 2 * PAD_X, "F7:PART | F8:LGT | F9:UI | F10:GD", p->txt_dim);
    }

    int foot_w = (PANEL_W - 2 * PAD_X - 8) / 3;
    int b0 = PAD_X;
    int b1 = PAD_X + foot_w + 4;
    int b2 = PAD_X + 2 * (foot_w + 4);

    const char *save_lbl = (dev_ui.flash_timer > 0 && dev_ui.flash_kind == FLASH_SAVED)    ? "SAVED!"
                         : (dev_ui.flash_timer > 0 && dev_ui.flash_kind == FLASH_SAVE_ERR) ? "ERROR!"
                         : "SAVE";
    u32 save_col = (dev_ui.flash_timer > 0 && dev_ui.flash_kind == FLASH_SAVED)    ? p->track_green
                 : (dev_ui.flash_timer > 0 && dev_ui.flash_kind == FLASH_SAVE_ERR) ? p->track_red
                 : p->txt;
    dev_canvas_fill(c, b0, BTN_Y, foot_w, BTN_H, dev_ui.hover_ctrl == HOVER_SAVE ? p->btn_hot : p->btn_bg);
    dev_canvas_stroke(c, b0, BTN_Y, foot_w, BTN_H,
                      (dev_ui.flash_timer > 0 && dev_ui.flash_kind == FLASH_SAVED) ? p->track_green : p->border);
    dev_canvas_text_centered(c, b0, BTN_Y + 6, foot_w, save_lbl, save_col);

    const char *reload_lbl = (dev_ui.flash_timer > 0 && dev_ui.flash_kind == FLASH_RELOADED) ? "LOADED!" : "RELOAD";
    u32 reload_col = (dev_ui.flash_timer > 0 && dev_ui.flash_kind == FLASH_RELOADED) ? p->track_cyan : p->txt;
    dev_canvas_fill(c, b1, BTN_Y, foot_w, BTN_H, dev_ui.hover_ctrl == HOVER_RELOAD ? p->btn_hot : p->btn_bg);
    dev_canvas_stroke(c, b1, BTN_Y, foot_w, BTN_H,
                      (dev_ui.flash_timer > 0 && dev_ui.flash_kind == FLASH_RELOADED) ? p->track_cyan : p->border);
    dev_canvas_text_centered(c, b1, BTN_Y + 6, foot_w, reload_lbl, reload_col);

    const char *reset_lbl = (dev_ui.flash_timer > 0 && dev_ui.flash_kind == FLASH_RESET) ? "RESET!" : "RESET";
    u32 reset_col = (dev_ui.flash_timer > 0 && dev_ui.flash_kind == FLASH_RESET) ? p->track_hot : p->txt;
    dev_canvas_fill(c, b2, BTN_Y, foot_w, BTN_H, dev_ui.hover_ctrl == HOVER_RESET ? p->btn_hot : p->btn_bg);
    dev_canvas_stroke(c, b2, BTN_Y, foot_w, BTN_H,
                      (dev_ui.flash_timer > 0 && dev_ui.flash_kind == FLASH_RESET) ? p->track_hot : p->border);
    dev_canvas_text_centered(c, b2, BTN_Y + 6, foot_w, reset_lbl, reset_col);
}

static void render_preset_dropdown(DevCanvas *c, const UiPalette *p)
{
    if (dev_ui.current_tab != TAB_LIGHT || !dev_ui.preset_dropdown_open) {
        return;
    }
    int era_n = dev_ui_count_templates_in_era(dev_ui.preset_era);
    if (era_n > PRS_DROP_MAX_ROWS) {
        era_n = PRS_DROP_MAX_ROWS;
    }
    if (era_n <= 0) {
        return;
    }
    int dd_y = dev_ui_prs_y() + PRS_H + 1;
    int dd_h = era_n * PRS_DROP_ROW_H + 4;
    dev_canvas_fill(c, PRS_DROP_X + 2, dd_y + 2, PRS_DROP_W, dd_h, dev_rgba(4, 6, 12, 190));
    dev_canvas_fill(c, PRS_DROP_X, dd_y, PRS_DROP_W, dd_h, dev_rgba(16, 21, 34, 250));
    dev_canvas_stroke(c, PRS_DROP_X, dd_y, PRS_DROP_W, dd_h, p->track_cyan);

    for (int i = 0; i < era_n; i++) {
        const LightTemplate *lt = dev_ui_nth_template_in_era(dev_ui.preset_era, i);
        if (lt == NULL) {
            continue;
        }
        int ry = dd_y + 2 + i * PRS_DROP_ROW_H;
        bool is_hov = (i == dev_ui.preset_dropdown_hover);
        bool is_sel = (i == dev_ui.preset_era_slot);
        if (is_hov) {
            dev_canvas_fill(c, PRS_DROP_X + 2, ry, PRS_DROP_W - 4, PRS_DROP_ROW_H, p->btn_hot);
        } else if (is_sel) {
            dev_canvas_fill(c, PRS_DROP_X + 2, ry, PRS_DROP_W - 4, PRS_DROP_ROW_H, p->tab_active);
        }
        if (is_sel) {
            dev_canvas_fill(c, PRS_DROP_X + 2, ry + 1, 2, PRS_DROP_ROW_H - 2, p->track_cyan);
        }
        u32 sw = dev_rgba((u8)(dev_clampf(lt->tuning.r, 0, 1) * 255.0f),
                          (u8)(dev_clampf(lt->tuning.g, 0, 1) * 255.0f),
                          (u8)(dev_clampf(lt->tuning.b, 0, 1) * 255.0f), 255);
        dev_canvas_fill(c, PRS_DROP_X + 7, ry + 4, 6, 6, sw);
        dev_canvas_stroke(c, PRS_DROP_X + 7, ry + 4, 6, 6, p->border);

        char nbuf[20];
        snprintf(nbuf, sizeof nbuf, "%.18s", lt->tuning.name);
        dev_canvas_text(c, PRS_DROP_X + 17, ry + 4, nbuf, is_hov || is_sel ? p->txt : p->txt_dim);

        const char *tag = (lt->tuning.shape == NSHVC_LIGHT_AREA) ? "AR"
                        : (lt->tuning.shape == NSHVC_LIGHT_SPOT) ? "SP" : "PT";
        u32 tcol = (lt->tuning.shape == NSHVC_LIGHT_AREA) ? p->track_green
                 : (lt->tuning.shape == NSHVC_LIGHT_SPOT) ? p->track_cyan : p->track_hot;
        dev_canvas_text(c, PRS_DROP_X + PRS_DROP_W - 18, ry + 4, tag, tcol);
    }
}

void dev_ui_render_panel(DevCanvas *c)
{
    UiPalette p = ui_palette();
    const LightingGlobal *G = lighting_config_global();
    int esi = dev_ui_editing_state_index();
    int src = (dev_ui.selected_source >= 0 && dev_ui.selected_source < dev_ui.live_scene.source_count)
            ? dev_ui.selected_source : 0;
    int shown_shadow = (dev_ui.current_tab == TAB_GLOBAL) ? G->shadow_style
                     : (esi >= 0 && (dev_ui.live_scene.states[esi].mood_mask & LIGHT_MOOD_SHADOW_STYLE))
                       ? dev_ui.live_scene.states[esi].shadow_style
                       : dev_ui.live_scene.shadow_style;

    render_header_and_tabs(c, &p, esi, src, shown_shadow);
    render_tab_sub_header(c, &p, esi, src, shown_shadow);
    render_sliders(c, &p);
    render_footer(c, &p, esi, src);
    render_preset_dropdown(c, &p);
}
