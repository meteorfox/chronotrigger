/*
 * dev_lighting_ui.c: 6-tab interactive lighting & FX editor HUD lifecycle,
 * input controller, overlay presentation, and lighting.h editor facade.
 *
 * Toggleable with F9 at any time (or launched open via --light-editor / CT_LIGHT_EDITOR=1).
 * Organized into GLOBAL, SCENE, LIGHT, BLK, SPRITE, and FX panes, with live [SAVE], [RELOAD], and [RESET]
 * backed by TOML files in lighting/ and immutable built-in defaults.
 * Keeps no gameplay state (excluded from state/run-ahead in CMakeLists.txt).
 */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input/typing.h"
#include "lighting/dev_lighting_ui.h"
#include "lighting/dev_ui_internal.h"
#include "lighting/lighting.h"
#include "lighting/lighting_config.h"
#include "nshvc/nshvc.h"
#include "system/settings.h"

DevUiState dev_ui = {
    .dirty = true,
    .current_place = 0xFFFF,
    .preset_era = LIGHT_ERA_COMMON,
    .preset_dropdown_hover = -1,
    .preview_state = DEV_STATE_AUTO,
    .current_tab = TAB_SCENE,
    .selected_light = -1,
    .drag_light = -1,
    .drag_tile_rule = -1,
    .active_slider = -1,
    .hover_slider = -1,
    .hover_ctrl = HOVER_NONE,
    .last_mode = LIGHTING_OFF,
    .last_on_mode = LIGHTING_SMOOTH,
    .stamp_kind = -1,
    .blocker_snap_hv = true,
    .inspector_active_slider = -1,
    .inspector_hover_slider = -1
};

static nshvc_image overlay_img;
static u32 panel_pixels[PANEL_W * PANEL_H];

static void panel_rect_window(float *out_x, float *out_y, float *out_scale)
{
    nshvc_display d = nshvc_display_info();
    float s = d.height > 0 ? (float)d.height / 475.0f : 1.0f;
    if (s < 1.0f) {
        s = 1.0f;
    }
    if (s > 2.25f) {
        s = 2.25f;
    }
    *out_scale = s;
    *out_x = 12.0f;
    *out_y = 12.0f;
}

static void ensure_init(void)
{
    if (dev_ui.initialized) {
        return;
    }
    dev_ui.initialized = true;
    lighting_config_init();
    dev_ui.saved_global = *lighting_config_global();
    if (lighting_config_editor_mode()) {
        dev_ui.open = true;
        dev_ui.guides_on = true;
        dev_ui.dirty = true;
    }
    const char *env = getenv("CT_DEV_UI");
    if (env != NULL && env[0] != '\0') {
        dev_ui.open = strcmp(env, "0") != 0;
        dev_ui.dirty = true;
    }
    const char *genv = getenv("CT_DEV_GUIDES");
    if (genv != NULL && genv[0] != '\0') {
        dev_ui.guides_on = strcmp(genv, "0") != 0;
        dev_ui.dirty = true;
    }
    const char *tab = getenv("CT_DEV_TAB");
    if (tab != NULL) {
        if (strcmp(tab, "global") == 0) {
            dev_ui.current_tab = TAB_GLOBAL;
        } else if (strcmp(tab, "scene") == 0) {
            dev_ui.current_tab = TAB_SCENE;
        } else if (strcmp(tab, "light") == 0) {
            dev_ui.current_tab = TAB_LIGHT;
        } else if (strcmp(tab, "blockers") == 0 || strcmp(tab, "blk") == 0) {
            dev_ui.current_tab = TAB_BLK;
        } else if (strcmp(tab, "sprite") == 0) {
            dev_ui.current_tab = TAB_SPRITE;
        } else if (strcmp(tab, "fx") == 0) {
            dev_ui.current_tab = TAB_FX;
        }
    }
    const char *ienv = getenv("CT_DEV_INSPECTOR");
    if (ienv != NULL && ienv[0] != '\0' && strcmp(ienv, "0") != 0) {
        dev_ui.inspector_kind = (dev_ui.current_tab == TAB_LIGHT) ? INSP_LIGHT_BEAM : INSP_SCENE_ATMOS;
        dev_ui.dirty = true;
    }
}

static bool str_ieq_ascii(const char *a, const char *b)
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

static void apply_dev_shadow_env(void)
{
    const char *sh = getenv("CT_DEV_SHADOW");
    if (sh != NULL) {
        if (str_ieq_ascii(sh, "oval")) {
            dev_ui.live_scene.shadow_style = NSHVC_SHADOW_OVAL;
        } else if (str_ieq_ascii(sh, "sprite")) {
            dev_ui.live_scene.shadow_style = NSHVC_SHADOW_SPRITE;
        }
    }
    const char *st_env = getenv("CT_DEV_STATE");
    if (st_env == NULL || st_env[0] == '\0') {
        st_env = lighting_dev_warp_state_override();
    }
    if (st_env != NULL && st_env[0] != '\0') {
        if (str_ieq_ascii(st_env, "auto")) {
            dev_ui.preview_state = DEV_STATE_AUTO;
        } else if (str_ieq_ascii(st_env, "base")) {
            dev_ui.preview_state = DEV_STATE_BASE;
        } else {
            int si = lighting_scene_find_state(&dev_ui.live_scene, st_env);
            if (si >= 0) {
                dev_ui.preview_state = si;
            } else {
                fprintf(stderr, "lighting: CT_DEV_STATE '%s' not found in place 0x%03X\n",
                        st_env, (unsigned)dev_ui.live_scene.place);
            }
        }
    }
}

static void reload_current_scene(void)
{
    dev_ui.saved_global = *lighting_config_global();
    if (dev_ui.current_place != 0xFFFF) {
        lighting_config_load_scene(dev_ui.current_place, &dev_ui.live_scene);
        apply_dev_shadow_env();
        dev_ui_capture_saved_baseline();
        if (dev_ui.selected_source >= dev_ui.live_scene.source_count) {
            dev_ui.selected_source = 0;
        }
        if (dev_ui.selected_emitter >= dev_ui.live_scene.emitter_count) {
            dev_ui.selected_emitter = 0;
        }
        if (dev_ui.preview_state >= dev_ui.live_scene.state_count) {
            dev_ui.preview_state = DEV_STATE_AUTO;
        }
        dev_ui.stamp_kind = -1;
        dev_ui.stamp_dragging = false;
        dev_ui.fx_drag_mode = FX_DRAG_NONE;
        dev_ui_sync_selected_light();
    }
}

/* ---- Public dev_lighting_ui.h state accessors ---- */

bool dev_lighting_bypass_particles(void)
{
    return false;
}

bool dev_lighting_is_open(void)
{
    ensure_init();
    return dev_ui.open;
}

void dev_lighting_toggle(void)
{
    ensure_init();
    if (dev_ui.open && dev_ui.quick_hidden) {
        dev_ui.quick_hidden = false;
    } else {
        dev_ui.open = !dev_ui.open;
        dev_ui.quick_hidden = false;
    }
    dev_ui.active_slider = -1;
    dev_ui.inspector_active_slider = -1;
    dev_ui.dirty = true;
}

bool dev_lighting_guides_on(void)
{
    ensure_init();
    return dev_ui.guides_on && !dev_ui.quick_hidden;
}

void dev_lighting_toggle_guides(void)
{
    ensure_init();
    dev_ui.guides_on = !dev_ui.guides_on;
    dev_ui.dirty = true;
}

int dev_lighting_preview_state(void)
{
    ensure_init();
    if (dev_ui.live_scene.state_count <= 0 || dev_ui.preview_state >= dev_ui.live_scene.state_count) {
        return DEV_STATE_AUTO;
    }
    return dev_ui.preview_state;
}

void dev_lighting_set_live_state_mask(u32 mask)
{
    if (mask != dev_ui.live_state_mask) {
        dev_ui.live_state_mask = mask;
        if (dev_ui.open) {
            dev_ui.dirty = true;
        }
    }
}

const LightingScene *dev_lighting_sync_scene(u16 place)
{
    ensure_init();
    if (place != dev_ui.current_place) {
        dev_ui.current_place = place;
        dev_ui.preview_state = DEV_STATE_AUTO;
        dev_ui.live_state_mask = 0;
        lighting_config_load_scene(place, &dev_ui.live_scene);
        apply_dev_shadow_env();
        dev_ui_capture_saved_baseline();
        dev_ui.preset_era = lighting_config_guess_era_for_place(place);
        dev_ui.preset_era_slot = 0;
        dev_ui.preset_dropdown_open = false;
        dev_ui.preset_dropdown_hover = -1;
        dev_ui.selected_source = 0;
        dev_ui.selected_emitter = 0;
        dev_ui.stamp_kind = -1;
        dev_ui.stamp_dragging = false;
        dev_ui.fx_drag_mode = FX_DRAG_NONE;
        dev_ui.dummy_party_placed = false;
        dev_ui_sync_selected_light();
        dev_ui.place_mode = false;
        dev_ui.drag_light = -1;
        dev_ui.drag_tile_rule = -1;
        dev_ui.aiming_light = false;
        dev_ui.active_slider = -1;
        dev_ui.dirty = true;
    }
    return &dev_ui.live_scene;
}

/* ---- Panel hit-testing & input handlers ---- */

static void hit_test_panel(float lx, float ly, bool inside, int scount, bool *out_in_dd)
{
    int new_hover_slider = -1;
    int new_hover_ctrl = HOVER_NONE;
    int new_dd_hover = -1;

    int tab_w = (PANEL_W - 2 * PAD_X - (TAB_COUNT - 1) * 2) / TAB_COUNT;
    int foot_w = (PANEL_W - 2 * PAD_X - 8) / 3;
    int sy0 = dev_ui_sliders_y();
    int rh = dev_ui_row_h();
    int sub_y = dev_ui_sub_y();
    int act_y = dev_ui_act_y();
    int cp_y = dev_ui_cp_y();
    int prs_y = dev_ui_prs_y();
    int when_y = dev_ui_when_y();
    bool has_state_bar = dev_ui_show_state_bar();

    int dd_rows = (dev_ui.current_tab == TAB_LIGHT && dev_ui.preset_dropdown_open)
                ? dev_ui_count_templates_in_era(dev_ui.preset_era) : 0;
    if (dd_rows > PRS_DROP_MAX_ROWS) {
        dd_rows = PRS_DROP_MAX_ROWS;
    }
    int dd_y = prs_y + PRS_H + 1;
    int dd_h = dd_rows * PRS_DROP_ROW_H + 4;
    bool in_dd = (dd_rows > 0 && inside &&
                  lx >= PRS_DROP_X && lx < PRS_DROP_X + PRS_DROP_W &&
                  ly >= dd_y && ly < dd_y + dd_h);
    *out_in_dd = in_dd;

    if (in_dd) {
        int row = (int)((ly - (dd_y + 2)) / PRS_DROP_ROW_H);
        if (row >= 0 && row < dd_rows) {
            new_dd_hover = row;
        }
    } else if (inside) {
        if (ly >= BAR_Y && ly < BAR_Y + BAR_H) {
            if (lx >= BAR_MODE_X && lx < BAR_MODE_X + BAR_MODE_W) {
                new_hover_ctrl = HOVER_MODE;
            } else if (lx >= BAR_PART_X && lx < BAR_PART_X + BAR_PART_W) {
                new_hover_ctrl = HOVER_PARTICLES;
            } else if (lx >= BAR_SHAD_X && lx < BAR_SHAD_X + BAR_SHAD_W) {
                new_hover_ctrl = HOVER_SHAD_STYLE;
            } else if (lx >= BAR_GUIDE_X && lx < BAR_GUIDE_X + BAR_GUIDE_W) {
                new_hover_ctrl = HOVER_GUIDES;
            }
        } else if (ly >= TABS_Y && ly < TABS_Y + TABS_H) {
            static const int tab_hover_ids[TAB_COUNT] = {
                HOVER_TAB_GLOBAL, HOVER_TAB_SCENE, HOVER_TAB_LIGHT, HOVER_TAB_BLK, HOVER_TAB_SPRITE, HOVER_TAB_FX
            };
            for (int t = 0; t < TAB_COUNT; t++) {
                int tx = PAD_X + t * (tab_w + 2);
                if (lx >= tx && lx < tx + tab_w) {
                    new_hover_ctrl = tab_hover_ids[t];
                }
            }
        } else if (has_state_bar && ly >= STATE_Y && ly < STATE_Y + STATE_H) {
            if (lx >= PAD_X && lx < PAD_X + 26) {
                new_hover_ctrl = HOVER_STATE_PREV;
            } else if (lx >= PANEL_W - PAD_X - 26 && lx < PANEL_W - PAD_X) {
                new_hover_ctrl = HOVER_STATE_NEXT;
            }
        } else if (dev_ui.current_tab == TAB_BLK &&
                   (new_hover_ctrl = dev_ui_blockers_hit_test_panel(lx, ly)) != HOVER_NONE) {
            /* Handled by Wall Blocker tab controls */
        } else if (dev_ui.current_tab == TAB_FX &&
                   (new_hover_ctrl = dev_ui_fx_hit_test_panel(lx, ly)) != HOVER_NONE) {
            /* Handled by FX tab controls */
        } else if (ly >= sub_y && ly < sub_y + SUB_H) {
            if (dev_ui.current_tab == TAB_SPRITE) {
                if (lx >= PAD_X && lx < PANEL_W - PAD_X) {
                    new_hover_ctrl = HOVER_SHAD_STYLE;
                }
            } else if (dev_ui.current_tab == TAB_GLOBAL || dev_ui.current_tab == TAB_SCENE ||
                       (dev_ui.current_tab == TAB_LIGHT && dev_ui.live_scene.source_count > 0)) {
                if (lx >= PAD_X && lx < PAD_X + 26) {
                    new_hover_ctrl = HOVER_SUB_PREV;
                } else if (lx >= PANEL_W - PAD_X - 26 && lx < PANEL_W - PAD_X) {
                    new_hover_ctrl = HOVER_SUB_NEXT;
                }
            }
        } else if (dev_ui.current_tab == TAB_LIGHT && ly >= act_y && ly < act_y + ACT_H) {
            if (lx >= ACT_TYPE_X && lx < ACT_TYPE_X + ACT_TYPE_W) {
                new_hover_ctrl = HOVER_LIGHT_TYPE;
            } else if (lx >= ACT_ADD_X && lx < ACT_ADD_X + ACT_ADD_W) {
                new_hover_ctrl = HOVER_LIGHT_ADD;
            } else if (lx >= ACT_PLACE_X && lx < ACT_PLACE_X + ACT_PLACE_W) {
                new_hover_ctrl = HOVER_LIGHT_PLACE;
            } else if (lx >= ACT_DEL_X && lx < ACT_DEL_X + ACT_DEL_W) {
                new_hover_ctrl = HOVER_LIGHT_DEL;
            }
        } else if (dev_ui.current_tab == TAB_LIGHT && ly >= cp_y && ly < cp_y + CP_H) {
            if (lx >= CP_COPY_X && lx < CP_COPY_X + CP_COPY_W) {
                new_hover_ctrl = HOVER_LIGHT_COPY;
            } else if (lx >= CP_PASTE_NEW_X && lx < CP_PASTE_NEW_X + CP_PASTE_NEW_W) {
                new_hover_ctrl = HOVER_LIGHT_PASTE_NEW;
            } else if (lx >= CP_PASTE_ON_X && lx < CP_PASTE_ON_X + CP_PASTE_ON_W) {
                new_hover_ctrl = HOVER_LIGHT_PASTE_ON;
            } else if (lx >= CP_SHAD_X && lx < CP_SHAD_X + CP_SHAD_W) {
                new_hover_ctrl = HOVER_LIGHT_SHADOWS;
            } else if (lx >= CP_MOTES_X && lx < CP_MOTES_X + CP_MOTES_W) {
                new_hover_ctrl = HOVER_LIGHT_MOTES;
            }
        } else if (dev_ui.current_tab == TAB_LIGHT && ly >= prs_y && ly < prs_y + PRS_H) {
            if (lx >= PRS_ERA_X && lx < PRS_ERA_X + PRS_ERA_W) {
                new_hover_ctrl = HOVER_PRS_ERA;
            } else if (lx >= PRS_PREV_X && lx < PRS_PREV_X + PRS_PREV_W) {
                new_hover_ctrl = HOVER_PRS_PREV;
            } else if (lx >= PRS_NAME_X && lx < PRS_NAME_X + PRS_NAME_W) {
                new_hover_ctrl = HOVER_PRS_NAME;
            } else if (lx >= PRS_NEXT_X && lx < PRS_NEXT_X + PRS_NEXT_W) {
                new_hover_ctrl = HOVER_PRS_NEXT;
            } else if (lx >= PRS_ADD_X && lx < PRS_ADD_X + PRS_ADD_W) {
                new_hover_ctrl = HOVER_PRS_ADD;
            } else if (lx >= PRS_APPLY_X && lx < PRS_APPLY_X + PRS_APPLY_W) {
                new_hover_ctrl = HOVER_PRS_APPLY;
            }
        } else if (dev_ui.current_tab == TAB_LIGHT && has_state_bar && dev_ui.live_scene.source_count > 0 &&
                   ly >= when_y && ly < when_y + WHEN_H && lx >= PAD_X && lx < PANEL_W - PAD_X) {
            new_hover_ctrl = HOVER_LIGHT_WHEN;
        } else if (ly >= BTN_Y && ly < BTN_Y + BTN_H) {
            int b0 = PAD_X;
            int b1 = PAD_X + foot_w + 4;
            int b2 = PAD_X + 2 * (foot_w + 4);
            if (lx >= b0 && lx < b0 + foot_w) {
                new_hover_ctrl = HOVER_SAVE;
            } else if (lx >= b1 && lx < b1 + foot_w) {
                new_hover_ctrl = HOVER_RELOAD;
            } else if (lx >= b2 && lx < b2 + foot_w) {
                new_hover_ctrl = HOVER_RESET;
            }
        } else if (scount > 0 && ly >= sy0 && ly < sy0 + scount * rh) {
            int row = (int)((ly - sy0) / rh);
            if (row >= 0 && row < scount) {
                new_hover_slider = row;
            }
        } else if (dev_ui.current_tab == TAB_SCENE) {
            int by = sy0 + scount * rh + 10;
            if (ly >= by && ly < by + 18 && lx >= PAD_X && lx < PANEL_W - PAD_X) {
                new_hover_ctrl = HOVER_SCENE_ATMOS;
            }
        }
    }

    if (new_hover_slider != dev_ui.hover_slider ||
        new_hover_ctrl != dev_ui.hover_ctrl ||
        new_dd_hover != dev_ui.preset_dropdown_hover) {
        dev_ui.hover_slider = new_hover_slider;
        dev_ui.hover_ctrl = new_hover_ctrl;
        dev_ui.preset_dropdown_hover = new_dd_hover;
        dev_ui.dirty = true;
    }
}

static void toggle_shadow_style(void)
{
    if (dev_ui.current_tab == TAB_GLOBAL) {
        LightingGlobal *g = lighting_config_global();
        g->shadow_style = (g->shadow_style == NSHVC_SHADOW_SPRITE) ? NSHVC_SHADOW_OVAL : NSHVC_SHADOW_SPRITE;
        dev_ui.live_scene.shadow_style = g->shadow_style;
    } else {
        int esi = dev_ui_editing_state_index();
        if (esi >= 0) {
            LightingState *st = &dev_ui.live_scene.states[esi];
            int cur_sh = (st->mood_mask & LIGHT_MOOD_SHADOW_STYLE) ? st->shadow_style : dev_ui.live_scene.shadow_style;
            st->shadow_style = (cur_sh == NSHVC_SHADOW_SPRITE) ? NSHVC_SHADOW_OVAL : NSHVC_SHADOW_SPRITE;
            st->mood_mask |= LIGHT_MOOD_SHADOW_STYLE;
        } else {
            dev_ui.live_scene.shadow_style = (dev_ui.live_scene.shadow_style == NSHVC_SHADOW_SPRITE)
                                           ? NSHVC_SHADOW_OVAL : NSHVC_SHADOW_SPRITE;
        }
    }
    dev_ui.dirty = true;
}

static void handle_panel_click(float lx)
{
    if (dev_ui.current_tab == TAB_BLK && dev_ui_blockers_handle_panel_click(dev_ui.hover_ctrl)) {
        return;
    }
    if (dev_ui.current_tab == TAB_FX && dev_ui_fx_handle_panel_click(dev_ui.hover_ctrl)) {
        return;
    }
    switch (dev_ui.hover_ctrl) {
    case HOVER_MODE:
        settings_cycle_lighting();
        dev_ui.last_mode = (int)settings_lighting();
        dev_ui.last_particles = settings_particles();
        dev_ui.dirty = true;
        break;
    case HOVER_PARTICLES:
        if (settings_lighting() == LIGHTING_OFF) {
            dev_ui_set_status_flash("ENABLE LIGHTING FIRST");
        } else {
            settings_switch_particles();
            dev_ui.last_particles = settings_particles();
            dev_ui.dirty = true;
        }
        break;
    case HOVER_SHAD_STYLE:
        toggle_shadow_style();
        break;
    case HOVER_STATE_PREV:
        dev_ui_cycle_preview_state(-1);
        break;
    case HOVER_STATE_NEXT:
        dev_ui_cycle_preview_state(1);
        break;
    case HOVER_LIGHT_WHEN:
        dev_ui_cycle_selected_light_only_when();
        break;
    case HOVER_GUIDES:
        dev_lighting_toggle_guides();
        break;
    case HOVER_TAB_GLOBAL:
    case HOVER_TAB_SCENE:
    case HOVER_TAB_LIGHT:
    case HOVER_TAB_BLK:
    case HOVER_TAB_SPRITE:
    case HOVER_TAB_FX:
        dev_ui.current_tab = (dev_ui.hover_ctrl == HOVER_TAB_FX)     ? TAB_FX
                           : (dev_ui.hover_ctrl == HOVER_TAB_BLK)    ? TAB_BLK
                           : (dev_ui.hover_ctrl == HOVER_TAB_SPRITE) ? TAB_SPRITE
                           : (dev_ui.hover_ctrl - HOVER_TAB_GLOBAL);
        dev_ui.active_slider = -1;
        dev_ui.preset_dropdown_open = false;
        dev_ui.preset_dropdown_hover = -1;
        if (dev_ui.current_tab != TAB_LIGHT) {
            dev_ui.place_mode = false;
            dev_ui.drag_light = -1;
            dev_ui.drag_tile_rule = -1;
            dev_ui.aiming_light = false;
        } else {
            dev_ui_sync_selected_light();
        }
        if (dev_ui.current_tab != TAB_BLK) {
            dev_ui.blocker_draw_mode = false;
            dev_ui.blocker_drag_mode = BLK_DRAG_NONE;
        }
        if (dev_ui.current_tab != TAB_FX) {
            dev_ui.stamp_kind = -1;
            dev_ui.stamp_dragging = false;
            dev_ui.fx_drag_mode = FX_DRAG_NONE;
        }
        dev_ui_inspector_sync_tab(dev_ui.current_tab);
        dev_ui.dirty = true;
        break;
    case HOVER_SUB_PREV:
        if (dev_ui.current_tab == TAB_GLOBAL) {
            dev_ui_cycle_default_preset(-1);
        } else if (dev_ui.current_tab == TAB_SCENE) {
            dev_ui_cycle_scene_preset(-1);
        } else if (dev_ui.current_tab == TAB_LIGHT && dev_ui.live_scene.source_count > 1) {
            dev_ui.selected_source = (dev_ui.selected_source + dev_ui.live_scene.source_count - 1)
                                   % dev_ui.live_scene.source_count;
            dev_ui_sync_selected_light();
            dev_ui.active_slider = -1;
            dev_ui.dirty = true;
        }
        break;
    case HOVER_SUB_NEXT:
        if (dev_ui.current_tab == TAB_GLOBAL) {
            dev_ui_cycle_default_preset(1);
        } else if (dev_ui.current_tab == TAB_SCENE) {
            dev_ui_cycle_scene_preset(1);
        } else if (dev_ui.current_tab == TAB_LIGHT && dev_ui.live_scene.source_count > 1) {
            dev_ui.selected_source = (dev_ui.selected_source + 1) % dev_ui.live_scene.source_count;
            dev_ui_sync_selected_light();
            dev_ui.active_slider = -1;
            dev_ui.dirty = true;
        }
        break;
    case HOVER_LIGHT_TYPE:
        if (dev_ui.live_scene.source_count > 0 &&
            dev_ui.selected_source >= 0 && dev_ui.selected_source < dev_ui.live_scene.source_count) {
            LightSourceTuning *s = &dev_ui.live_scene.sources[dev_ui.selected_source];
            s->shape = (s->shape + 1) % 3;
            lighting_source_detach_if_modified(s);
            dev_ui.guides_on = true;
            dev_ui.active_slider = -1;
            dev_ui.dirty = true;
        }
        break;
    case HOVER_LIGHT_ADD:
        dev_ui_add_new_light();
        break;
    case HOVER_LIGHT_PLACE:
        if (dev_ui.live_scene.source_count > 0) {
            dev_ui.place_mode = !dev_ui.place_mode;
            if (dev_ui.place_mode) {
                dev_ui.guides_on = true;
            }
            dev_ui.dirty = true;
        }
        break;
    case HOVER_LIGHT_DEL:
        dev_ui_delete_selected_light();
        break;
    case HOVER_LIGHT_COPY:
        dev_ui_copy_selected_light();
        break;
    case HOVER_LIGHT_PASTE_NEW:
        dev_ui_paste_new_light();
        break;
    case HOVER_LIGHT_PASTE_ON:
        dev_ui_paste_onto_selected_light();
        break;
    case HOVER_LIGHT_SHADOWS:
        dev_ui_toggle_selected_light_shadows();
        break;
    case HOVER_LIGHT_MOTES:
        if (dev_ui.live_scene.source_count > 0) {
            dev_ui_inspector_toggle(INSP_LIGHT_BEAM);
        }
        break;
    case HOVER_SCENE_ATMOS:
        dev_ui_inspector_toggle(INSP_SCENE_ATMOS);
        break;
    case HOVER_PRS_ERA:
        dev_ui_cycle_preset_era(1);
        dev_ui.preset_dropdown_hover = -1;
        break;
    case HOVER_PRS_PREV:
        dev_ui_cycle_preset_slot(-1);
        break;
    case HOVER_PRS_NEXT:
        dev_ui_cycle_preset_slot(1);
        break;
    case HOVER_PRS_NAME:
        if (dev_ui_count_templates_in_era(dev_ui.preset_era) > 0) {
            dev_ui.preset_dropdown_open = !dev_ui.preset_dropdown_open;
            dev_ui.preset_dropdown_hover = -1;
            dev_ui.dirty = true;
        }
        break;
    case HOVER_PRS_ADD:
        dev_ui.preset_dropdown_open = false;
        dev_ui.preset_dropdown_hover = -1;
        dev_ui_add_preset_light();
        break;
    case HOVER_PRS_APPLY:
        dev_ui.preset_dropdown_open = false;
        dev_ui.preset_dropdown_hover = -1;
        dev_ui_apply_preset_light();
        break;
    case HOVER_SAVE: {
        bool ok = (dev_ui.current_tab == TAB_GLOBAL)
                ? lighting_config_save_global()
                : (dev_ui.current_place != 0xFFFF && lighting_config_save_scene(&dev_ui.live_scene));
        if (ok) {
            if (dev_ui.current_tab == TAB_GLOBAL) {
                dev_ui.saved_global = *lighting_config_global();
            } else {
                dev_ui_capture_saved_baseline();
            }
        }
        dev_ui_set_flash(ok ? FLASH_SAVED : FLASH_SAVE_ERR);
        break;
    }
    case HOVER_RELOAD:
        lighting_config_reload_all();
        reload_current_scene();
        dev_ui_set_flash(FLASH_RELOADED);
        break;
    case HOVER_RESET:
        if (dev_ui.current_tab == TAB_GLOBAL) {
            lighting_config_reset_global();
        } else if (dev_ui.current_place != 0xFFFF) {
            dev_ui.preview_state = DEV_STATE_AUTO;
            lighting_config_factory_scene(dev_ui.current_place, &dev_ui.live_scene);
            for (int i = 0; i < dev_ui.live_scene.source_count && i < LIGHT_GROUPS_MAX; i++) {
                dev_ui.source_baselines[i] = dev_ui.live_scene.sources[i];
            }
            if (dev_ui.selected_source >= dev_ui.live_scene.source_count) {
                dev_ui.selected_source = 0;
            }
            if (dev_ui.selected_emitter >= dev_ui.live_scene.emitter_count) {
                dev_ui.selected_emitter = 0;
            }
            dev_ui.stamp_kind = -1;
            dev_ui.stamp_dragging = false;
            dev_ui.fx_drag_mode = FX_DRAG_NONE;
            dev_ui.blocker_draw_mode = false;
            dev_ui.blocker_drag_mode = BLK_DRAG_NONE;
            if (dev_ui.selected_blocker >= dev_ui.live_scene.blocker_count) {
                dev_ui.selected_blocker = 0;
            }
            dev_ui_sync_selected_light();
        }
        dev_ui_set_flash(FLASH_RESET);
        break;
    default:
        if (dev_ui.hover_slider >= 0 && lx >= TRACK_X - 8) {
            dev_ui.active_slider = dev_ui.hover_slider;
        }
        break;
    }
}

static bool handle_world_click(const nshvc_input *input, bool pressed, bool rpressed)
{
    float wx = 0.0f, wy = 0.0f, pic_mx = 0.0f, pic_my = 0.0f;
    if (!dev_ui_pointer_to_world(input->pointer.x, input->pointer.y, &wx, &wy, &pic_mx, &pic_my)) {
        return false;
    }
    bool consumed = false;

    if (pressed && dev_ui.active_slider < 0) {
        int hit = -1;
        int hit_tile = -1;
        float hit_twx = 0.0f, hit_twy = 0.0f;
        float best_d2 = 14.0f * 14.0f;

        for (int i = 0; i < dev_ui.live_scene.light_count; i++) {
            if (!dev_ui_only_when_active(dev_ui.live_scene.lights[i].only_when)) {
                continue;
            }
            float lpx = 0.0f, lpy = 0.0f;
            if (!dev_ui_world_to_picture(dev_ui.live_scene.lights[i].wx, dev_ui.live_scene.lights[i].wy, &lpx, &lpy)) {
                continue;
            }
            float dx = pic_mx - lpx;
            float dy = pic_my - lpy;
            float d2 = dx * dx + dy * dy;
            if (d2 < best_d2) {
                best_d2 = d2;
                hit = i;
            }
        }
        for (int ri = 0; ri < dev_ui.live_scene.tile_rule_count; ri++) {
            if (!dev_ui_only_when_active(dev_ui.live_scene.tile_rules[ri].only_when)) {
                continue;
            }
            float twx = 0.0f, twy = 0.0f, lpx = 0.0f, lpy = 0.0f;
            if (!dev_ui_find_visible_tile_rule_pos(ri, &twx, &twy, &lpx, &lpy)) {
                continue;
            }
            float dx = pic_mx - lpx;
            float dy = pic_my - lpy;
            float d2 = dx * dx + dy * dy;
            if (d2 < best_d2) {
                best_d2 = d2;
                hit = -1;
                hit_tile = ri;
                hit_twx = twx;
                hit_twy = twy;
            }
        }

        if (hit >= 0) {
            dev_ui.drag_light = hit;
            dev_ui.drag_tile_rule = -1;
            dev_ui.selected_light = hit;
            int sidx = lighting_scene_find_source(&dev_ui.live_scene, dev_ui.live_scene.lights[hit].source_name);
            if (sidx >= 0) {
                dev_ui.selected_source = sidx;
            }
            dev_ui.dirty = true;
            consumed = true;
        } else if (hit_tile >= 0) {
            dev_ui.drag_tile_rule = hit_tile;
            dev_ui.drag_tile_wx = hit_twx;
            dev_ui.drag_tile_wy = hit_twy;
            dev_ui.drag_light = -1;
            int sidx = lighting_scene_find_source(&dev_ui.live_scene, dev_ui.live_scene.tile_rules[hit_tile].source_name);
            if (sidx >= 0) {
                dev_ui.selected_source = sidx;
                dev_ui_sync_selected_light();
            }
            dev_ui.dirty = true;
            consumed = true;
        } else if (dev_ui.place_mode && dev_ui.live_scene.source_count > 0 &&
                   dev_ui.selected_source >= 0 && dev_ui.selected_source < dev_ui.live_scene.source_count) {
            const char *sname = dev_ui.live_scene.sources[dev_ui.selected_source].name;
            if (dev_ui_source_has_tile_rule(sname)) {
                for (int ri = 0; ri < dev_ui.live_scene.tile_rule_count; ri++) {
                    float twx = 0.0f, twy = 0.0f;
                    if (strcmp(dev_ui.live_scene.tile_rules[ri].source_name, sname) == 0 &&
                        dev_ui_find_visible_tile_rule_pos(ri, &twx, &twy, NULL, NULL)) {
                        dev_ui.live_scene.tile_rules[ri].offset_x = dev_clampf(wx - twx, -64.0f, 64.0f);
                        dev_ui.live_scene.tile_rules[ri].offset_y = dev_clampf(wy - twy, -64.0f, 64.0f);
                        dev_ui.drag_tile_rule = ri;
                        dev_ui.drag_tile_wx = twx;
                        dev_ui.drag_tile_wy = twy;
                        dev_ui.dirty = true;
                        consumed = true;
                        break;
                    }
                }
            } else if (dev_ui.selected_light >= 0 && dev_ui.selected_light < dev_ui.live_scene.light_count &&
                       strcmp(dev_ui.live_scene.lights[dev_ui.selected_light].source_name, sname) == 0) {
                dev_ui.live_scene.lights[dev_ui.selected_light].wx = dev_clampf(wx, -512.0f, 4096.0f);
                dev_ui.live_scene.lights[dev_ui.selected_light].wy = dev_clampf(wy, -512.0f, 4096.0f);
                dev_ui.drag_light = dev_ui.selected_light;
                dev_ui.dirty = true;
                consumed = true;
            } else if (dev_ui.live_scene.light_count < LIGHT_PLACED_MAX) {
                int li = dev_ui.live_scene.light_count++;
                dev_ui.live_scene.lights[li] = (PlacedLight){
                    .wx = dev_clampf(wx, -512.0f, 4096.0f),
                    .wy = dev_clampf(wy, -512.0f, 4096.0f),
                    .radius_scale = 1.0f, .intensity_scale = 1.0f,
                    .phase = (float)li * 0.7f,
                    .casts_shadows = true, .jitter = false
                };
                snprintf(dev_ui.live_scene.lights[li].source_name,
                         sizeof dev_ui.live_scene.lights[li].source_name, "%s", sname);
                dev_ui.selected_light = li;
                dev_ui.drag_light = li;
                dev_ui.dirty = true;
                consumed = true;
            }
        }
    }

    if (rpressed && dev_ui.live_scene.source_count > 0 &&
        dev_ui.selected_source >= 0 && dev_ui.selected_source < dev_ui.live_scene.source_count &&
        dev_ui.live_scene.sources[dev_ui.selected_source].shape != NSHVC_LIGHT_POINT) {
        dev_ui.aiming_light = true;
        consumed = true;
    }
    return consumed;
}

static bool handle_active_drags(const nshvc_input *input, float lx, bool inside, bool down, bool rdown,
                                const SliderDef *defs, int scount)
{
    bool canvas_consumed = false;

    if (!down) {
        if (dev_ui.active_slider >= 0) {
            dev_ui.active_slider = -1;
            dev_ui.dirty = true;
        }
        if (dev_ui.drag_light >= 0) {
            dev_ui.drag_light = -1;
            dev_ui.dirty = true;
        }
        if (dev_ui.drag_tile_rule >= 0) {
            dev_ui.drag_tile_rule = -1;
            dev_ui.dirty = true;
        }
    } else if (dev_ui.active_slider >= 0 && dev_ui.active_slider < scount) {
        const SliderDef *s = &defs[dev_ui.active_slider];
        float frac = dev_clampf((lx - (float)TRACK_X) / (float)TRACK_W, 0.0f, 1.0f);
        float val = s->min_v + frac * (s->max_v - s->min_v);
        if (fabsf(dev_ui_slider_get(dev_ui.active_slider) - val) > 0.0001f) {
            dev_ui_slider_set(dev_ui.active_slider, val);
            dev_ui.dirty = true;
        }
    } else if (dev_ui.drag_light >= 0 && dev_ui.drag_light < dev_ui.live_scene.light_count) {
        float wx = 0.0f, wy = 0.0f;
        if (dev_ui_pointer_to_world(input->pointer.x, input->pointer.y, &wx, &wy, NULL, NULL)) {
            dev_ui.live_scene.lights[dev_ui.drag_light].wx = dev_clampf(wx, -512.0f, 4096.0f);
            dev_ui.live_scene.lights[dev_ui.drag_light].wy = dev_clampf(wy, -512.0f, 4096.0f);
            dev_ui.dirty = true;
        }
        canvas_consumed = true;
    } else if (dev_ui.drag_tile_rule >= 0 && dev_ui.drag_tile_rule < dev_ui.live_scene.tile_rule_count) {
        float wx = 0.0f, wy = 0.0f;
        if (dev_ui_pointer_to_world(input->pointer.x, input->pointer.y, &wx, &wy, NULL, NULL)) {
            dev_ui.live_scene.tile_rules[dev_ui.drag_tile_rule].offset_x = dev_clampf(wx - dev_ui.drag_tile_wx, -64.0f, 64.0f);
            dev_ui.live_scene.tile_rules[dev_ui.drag_tile_rule].offset_y = dev_clampf(wy - dev_ui.drag_tile_wy, -64.0f, 64.0f);
            dev_ui.dirty = true;
        }
        canvas_consumed = true;
    }

    if (!rdown) {
        dev_ui.aiming_light = false;
    } else if (dev_ui.aiming_light && dev_ui.selected_source >= 0 &&
               dev_ui.selected_source < dev_ui.live_scene.source_count) {
        float wx = 0.0f, wy = 0.0f, ax = 0.0f, ay = 0.0f;
        if (dev_ui_pointer_to_world(input->pointer.x, input->pointer.y, &wx, &wy, NULL, NULL) &&
            dev_ui_find_selected_source_anchor(&ax, &ay)) {
            float dx = wx - ax;
            float dy = wy - ay;
            if (dx * dx + dy * dy > 4.0f) {
                float deg = atan2f(dy, dx) * 57.2957795f;
                if (deg < 0.0f) deg += 360.0f;
                dev_ui_set_selected_light_angle(deg);
                dev_ui.dirty = true;
            }
        }
        canvas_consumed = true;
    }

    if (inside && dev_ui.hover_slider >= 0 && dev_ui.hover_slider < scount && fabsf(input->pointer.wheel_y) > 0.01f) {
        const SliderDef *s = &defs[dev_ui.hover_slider];
        float cur = dev_ui_slider_get(dev_ui.hover_slider);
        float dir = input->pointer.wheel_y > 0.0f ? 1.0f : -1.0f;
        float val = dev_clampf(cur + dir * s->step, s->min_v, s->max_v);
        if (fabsf(cur - val) > 0.0001f) {
            dev_ui_slider_set(dev_ui.hover_slider, val);
            dev_ui.dirty = true;
        }
    }

    return canvas_consumed;
}

bool dev_lighting_update(const nshvc_input *input)
{
    ensure_init();
    if (NSHVC_KEY_PRESSED(input, KEY_F7)) {
        if (settings_lighting() != LIGHTING_OFF) {
            settings_switch_particles();
            dev_ui.last_particles = settings_particles();
            dev_ui.dirty = true;
        }
    }
    if (NSHVC_KEY_PRESSED(input, KEY_F8)) {
        LightingMode cur = settings_lighting();
        if (cur == LIGHTING_OFF) {
            settings_set_lighting(dev_ui.last_on_mode != LIGHTING_OFF ? (LightingMode)dev_ui.last_on_mode : LIGHTING_SMOOTH);
        } else {
            dev_ui.last_on_mode = (int)cur;
            settings_set_lighting(LIGHTING_OFF);
        }
        dev_ui.last_mode = (int)settings_lighting();
        dev_ui.last_particles = settings_particles();
        dev_ui.dirty = true;
    }
    if (NSHVC_KEY_PRESSED(input, KEY_F9)) {
        dev_lighting_toggle();
    }
    if (NSHVC_KEY_PRESSED(input, KEY_F10)) {
        dev_lighting_toggle_guides();
    }
    if (dev_ui.flash_timer > 0) {
        dev_ui.flash_timer--;
        if (dev_ui.flash_timer == 0) {
            dev_ui.flash_kind = FLASH_NONE;
            dev_ui.dirty = true;
        }
    }
    LightingMode m = settings_lighting();
    bool p_on = settings_particles();
    if ((int)m != dev_ui.last_mode || p_on != dev_ui.last_particles) {
        dev_ui.last_mode = (int)m;
        dev_ui.last_particles = p_on;
        dev_ui.dirty = true;
    }
    if (dev_ui.active_slider < 0 && dev_ui.inspector_active_slider < 0 &&
        dev_ui.drag_light < 0 && dev_ui.drag_tile_rule < 0 &&
        !dev_ui.aiming_light && dev_ui.fx_drag_mode == FX_DRAG_NONE && !dev_ui.stamp_dragging &&
        dev_ui.blocker_drag_mode == BLK_DRAG_NONE &&
        lighting_config_poll_changes()) {
        reload_current_scene();
        dev_ui_set_flash(FLASH_RELOADED);
    }
    bool sp_hide = dev_ui.open && !typing_on() && NSHVC_KEY_HELD(input, KEY_SPACE);
    if (sp_hide != dev_ui.quick_hidden) {
        dev_ui.quick_hidden = sp_hide;
        dev_ui.active_slider = -1;
        dev_ui.inspector_active_slider = -1;
        dev_ui.dirty = true;
    }
    if (!dev_ui.open || dev_ui.quick_hidden) {
        dev_ui.mouse_was_down = (input->pointer.buttons & 1) != 0;
        dev_ui.rmouse_was_down = (input->pointer.buttons & 2) != 0;
        dev_ui.preset_dropdown_open = false;
        dev_ui.preset_dropdown_hover = -1;
        dev_ui.drag_light = -1;
        dev_ui.drag_tile_rule = -1;
        dev_ui.aiming_light = false;
        dev_ui.stamp_kind = -1;
        dev_ui.stamp_dragging = false;
        dev_ui.fx_drag_mode = FX_DRAG_NONE;
        dev_ui.blocker_draw_mode = false;
        dev_ui.blocker_drag_mode = BLK_DRAG_NONE;
        return false;
    }

    if (dev_ui.current_tab == TAB_LIGHT && dev_ui.live_scene.source_count > 0) {
        int sidx = dev_ui.selected_source < dev_ui.live_scene.source_count ? dev_ui.selected_source : 0;
        bool act = dev_ui_source_is_active_on_screen(dev_ui.live_scene.sources[sidx].name);
        if (act != dev_ui.last_src_active) {
            dev_ui.last_src_active = act;
            dev_ui.dirty = true;
        }
    }

    float px, py, scale;
    panel_rect_window(&px, &py, &scale);
    float lx = (input->pointer.x - px) / scale;
    float ly = (input->pointer.y - py) / scale;
    bool inside = input->pointer.inside && lx >= 0.0f && lx < (float)PANEL_W && ly >= 0.0f && ly < (float)PANEL_H;
    bool down = (input->pointer.buttons & 1) != 0;
    bool pressed = down && !dev_ui.mouse_was_down;
    bool rdown = (input->pointer.buttons & 2) != 0;
    bool rpressed = rdown && !dev_ui.rmouse_was_down;

    const SliderDef *defs = NULL;
    int scount = 0;
    dev_ui_tab_sliders(&defs, &scount);

    bool in_inspector = dev_ui_inspector_handle_input(input, px, py, scale, pressed, down, rpressed);
    if (in_inspector) {
        dev_ui.mouse_was_down = down;
        dev_ui.rmouse_was_down = rdown;
        return true;
    }

    bool in_dd = false;
    hit_test_panel(lx, ly, inside, scount, &in_dd);

    bool dd_consumed_press = false;
    if (dev_ui.preset_dropdown_open && (pressed || rpressed)) {
        if (in_dd && pressed && dev_ui.preset_dropdown_hover >= 0) {
            dev_ui.preset_era_slot = dev_ui.preset_dropdown_hover;
            dev_ui.preset_dropdown_open = false;
            dev_ui.preset_dropdown_hover = -1;
            dev_ui.dirty = true;
            dd_consumed_press = true;
        } else if (inside && (dev_ui.hover_ctrl == HOVER_PRS_NAME || dev_ui.hover_ctrl == HOVER_PRS_ERA ||
                              dev_ui.hover_ctrl == HOVER_PRS_PREV || dev_ui.hover_ctrl == HOVER_PRS_NEXT)) {
            /* Let the preset bar handle toggling/browsing normally. */
        } else {
            dev_ui.preset_dropdown_open = false;
            dev_ui.preset_dropdown_hover = -1;
            dev_ui.dirty = true;
            if (!inside || (dev_ui.hover_ctrl != HOVER_PRS_ADD && dev_ui.hover_ctrl != HOVER_PRS_APPLY)) {
                dd_consumed_press = true;
            }
        }
    }

    if (pressed && inside && !dd_consumed_press) {
        handle_panel_click(lx);
    }

    /* Right-click on any slider snaps it back to its saved/default tick mark. */
    if (rpressed && inside && !dd_consumed_press && !dev_ui.preset_dropdown_open &&
        dev_ui.hover_slider >= 0 && dev_ui.hover_slider < scount) {
        bool has_base = false;
        float base_val = dev_ui_slider_get_saved(dev_ui.hover_slider, &has_base);
        if (has_base) {
            dev_ui_slider_set(dev_ui.hover_slider, base_val);
            dev_ui.dirty = true;
        }
    }

    bool canvas_consumed = dd_consumed_press;
    if ((dev_ui.current_tab == TAB_BLK || dev_ui.blocker_drag_mode != BLK_DRAG_NONE) &&
        !dd_consumed_press && dev_ui.active_slider < 0) {
        if (dev_ui_blockers_handle_world(input, pressed, down, rdown, inside)) {
            canvas_consumed = true;
        }
    }
    if ((dev_ui.current_tab == TAB_FX || dev_ui.dummy_party_on ||
         dev_ui.fx_drag_mode != FX_DRAG_NONE || dev_ui.stamp_dragging) &&
        !dd_consumed_press && dev_ui.active_slider < 0) {
        if (dev_ui_fx_handle_world(input, pressed, down, rpressed, inside)) {
            canvas_consumed = true;
        }
    }
    if (dev_ui.current_tab == TAB_LIGHT && !inside && !dd_consumed_press &&
        !canvas_consumed && input->pointer.inside && dev_ui_in_editable_scene()) {
        if (handle_world_click(input, pressed, rpressed)) {
            canvas_consumed = true;
        }
    }

    if (handle_active_drags(input, lx, inside, down, rdown, defs, scount)) {
        canvas_consumed = true;
    }

    dev_ui.mouse_was_down = down;
    dev_ui.rmouse_was_down = rdown;
    return inside || dev_ui.active_slider >= 0 || canvas_consumed;
}

void dev_lighting_draw(void)
{
    ensure_init();
    dev_fps_tick();
    if (!dev_ui.open || dev_ui.quick_hidden) {
        if (dev_ui.overlay_shown) {
            nshvc_overlay_set(DEV_OVERLAY_ID, (nshvc_image){ 0 }, NULL, 0.0f);
            dev_ui_inspector_hide();
            dev_fps_hide();
            dev_ui_fx_hide_gizmos();
            dev_ui.overlay_shown = false;
        }
        return;
    }
    dev_ui_fx_draw_gizmos();
    if (overlay_img.id == 0) {
        overlay_img = nshvc_image_create(PANEL_W, PANEL_H, NSHVC_IMAGE_RGBA);
        dev_ui.dirty = true;
    }
    if (dev_ui.dirty) {
        DevCanvas canvas = { panel_pixels, PANEL_W, PANEL_H };
        dev_ui_render_panel(&canvas);
        nshvc_image_write(overlay_img, panel_pixels);
        dev_ui.dirty = false;
    }

    float px, py, scale;
    panel_rect_window(&px, &py, &scale);
    float w = (float)PANEL_W * scale;
    float h = (float)PANEL_H * scale;
    float corners[6] = { px, py, px + w, py, px, py + h };
    nshvc_overlay_set(DEV_OVERLAY_ID, overlay_img, corners, 1.0f);
    dev_ui_inspector_draw(px, py, scale);
    dev_fps_draw(px, py, h, scale);
    dev_ui.overlay_shown = true;
}

/* ---- Public lighting.h facade entry points (editor) ---- */

bool lighting_editor_available(void) { return true; }
bool lighting_editor_is_open(void) { return dev_lighting_is_open(); }
void lighting_editor_toggle(void) { dev_lighting_toggle(); }
bool lighting_update(const nshvc_input *input) { return dev_lighting_update(input); }
void lighting_draw_overlay(void) { dev_lighting_draw(); }
