/*
 * dev_ui_internal.h: private shared state, layout constants, and helpers
 * for the optional CT_LIGHTING_EDITOR overlay modules.
 */
#ifndef CT_DEV_UI_INTERNAL_H
#define CT_DEV_UI_INTERNAL_H

#include <stddef.h>

#include "lighting/lighting_config.h"
#include "system/types.h"

enum {
    DEV_INSPECTOR_OVERLAY_ID = NSHVC_OVERLAYS - 4,
    DEV_GIZMO_OVERLAY_ID = NSHVC_OVERLAYS - 3,
    DEV_OVERLAY_ID = NSHVC_OVERLAYS - 2,
    DEV_FPS_OVERLAY_ID = NSHVC_OVERLAYS - 1,
    KEY_SPACE = 0x20,
    KEY_F7 = 0x76,
    KEY_F8 = 0x77,
    KEY_F9 = 0x78,
    KEY_F10 = 0x79,

    TAB_GLOBAL = 0,
    TAB_SCENE = 1,
    TAB_LIGHT = 2,
    TAB_BLK = 3,
    TAB_SPRITE = 4,
    TAB_FX = 5,
    TAB_COUNT = 6,

    FPS_W = 152,
    FPS_H = 18,
    PANEL_W = 264,
    PANEL_H = 402,
    PAD_X = 8,
    HEADER_H = 22,
    BAR_Y = 26,
    BAR_H = 16,
    BAR_MODE_X = 8,
    BAR_MODE_W = 64,
    BAR_PART_X = 75,
    BAR_PART_W = 60,
    BAR_SHAD_X = 138,
    BAR_SHAD_W = 58,
    BAR_GUIDE_X = 199,
    BAR_GUIDE_W = 57,
    TABS_Y = 46,
    TABS_H = 17,
    STATE_Y = 67,
    STATE_H = 16,
    SUB_Y_BASE = 67,
    SUB_H = 16,
    ACT_H = 16,
    ACT_TYPE_X = 8,
    ACT_TYPE_W = 78,
    ACT_ADD_X = 89,
    ACT_ADD_W = 52,
    ACT_PLACE_X = 144,
    ACT_PLACE_W = 62,
    ACT_DEL_X = 209,
    ACT_DEL_W = 47,
    CP_H = 16,
    CP_COPY_X = 8,
    CP_COPY_W = 34,
    CP_PASTE_NEW_X = 45,
    CP_PASTE_NEW_W = 44,
    CP_PASTE_ON_X = 92,
    CP_PASTE_ON_W = 38,
    CP_SHAD_X = 133,
    CP_SHAD_W = 54,
    CP_MOTES_X = 190,
    CP_MOTES_W = 66,
    PRS_H = 16,
    PRS_ERA_X = 8,
    PRS_ERA_W = 48,
    PRS_PREV_X = 58,
    PRS_PREV_W = 16,
    PRS_NAME_X = 76,
    PRS_NAME_W = 122,
    PRS_NEXT_X = 200,
    PRS_NEXT_W = 16,
    PRS_ADD_X = 218,
    PRS_ADD_W = 18,
    PRS_APPLY_X = 238,
    PRS_APPLY_W = 18,
    PRS_DROP_X = 76,
    PRS_DROP_W = 180,
    PRS_DROP_ROW_H = 15,
    PRS_DROP_MAX_ROWS = 12,
    WHEN_H = 16,
    FX_BAR_H = 15,
    FX_STAMP_COUNT = 8,
    ROW_H_STD = 15,
    ROW_H_LIGHT = 14,
    TRACK_X = 64,
    TRACK_W = 142,
    TRACK_H = 6,
    VAL_X = 212,
    HINT_Y = 359,
    BTN_Y = 374,
    BTN_H = 20
};

enum {
    HOVER_NONE = 0,
    HOVER_MODE = 1,
    HOVER_SHAD_STYLE = 2,
    HOVER_GUIDES = 3,
    HOVER_PARTICLES = 29,
    HOVER_TAB_GLOBAL = 4,
    HOVER_TAB_SCENE = 5,
    HOVER_TAB_LIGHT = 6,
    HOVER_TAB_SPRITE = 7,
    HOVER_TAB_FX = 30,
    HOVER_SUB_PREV = 8,
    HOVER_SUB_NEXT = 9,
    HOVER_SAVE = 10,
    HOVER_RELOAD = 11,
    HOVER_RESET = 12,
    HOVER_LIGHT_TYPE = 13,
    HOVER_LIGHT_ADD = 14,
    HOVER_LIGHT_PLACE = 15,
    HOVER_LIGHT_DEL = 16,
    HOVER_STATE_PREV = 17,
    HOVER_STATE_NEXT = 18,
    HOVER_LIGHT_WHEN = 19,
    HOVER_LIGHT_COPY = 20,
    HOVER_LIGHT_PASTE_NEW = 21,
    HOVER_LIGHT_PASTE_ON = 22,
    HOVER_PRS_ERA = 23,
    HOVER_PRS_PREV = 24,
    HOVER_PRS_NAME = 25,
    HOVER_PRS_NEXT = 26,
    HOVER_PRS_ADD = 27,
    HOVER_PRS_APPLY = 28,
    HOVER_FX_STAMP_0 = 31,
    HOVER_FX_STAMP_7 = 38,
    HOVER_FX_Z_BEHIND = 39,
    HOVER_FX_Z_FLOOR = 40,
    HOVER_FX_Z_FRONT = 41,
    HOVER_FX_EXCL = 42,
    HOVER_FX_CEIL = 43,
    HOVER_FX_DLG = 44,
    HOVER_FX_PARTY = 45,
    HOVER_TAB_BLK = 46,
    HOVER_LIGHT_MOTES = 47,
    HOVER_BLK_ADD = 48,
    HOVER_BLK_DRAW = 49,
    HOVER_BLK_SNAP = 50,
    HOVER_BLK_DEL = 51,
    HOVER_BLK_WHEN = 52,
    HOVER_SCENE_ATMOS = 53,
    HOVER_LIGHT_SHADOWS = 54
};

enum {
    INSP_NONE = 0,
    INSP_LIGHT_BEAM = 1,
    INSP_SCENE_ATMOS = 2
};

enum {
    BLK_DRAG_NONE = 0,
    BLK_DRAG_P0   = 1,
    BLK_DRAG_P1   = 2,
    BLK_DRAG_MOVE = 3
};

enum {
    FX_DRAG_NONE = 0,
    FX_DRAG_MOVE = 1,
    FX_DRAG_CORNER_TL = 2,
    FX_DRAG_CORNER_TR = 3,
    FX_DRAG_CORNER_BL = 4,
    FX_DRAG_CORNER_BR = 5,
    FX_DRAG_EXCL_MOVE = 6,
    FX_DRAG_EXCL_RAD = 7,
    FX_DRAG_CEIL = 8,
    FX_DRAG_DUMMY_0 = 9,
    FX_DRAG_DUMMY_1 = 10,
    FX_DRAG_DUMMY_2 = 11
};

enum {
    FLASH_NONE = 0,
    FLASH_SAVED = 1,
    FLASH_SAVE_ERR = 2,
    FLASH_RELOADED = 3,
    FLASH_RESET = 4,
    FLASH_STATUS = 5
};

typedef struct SliderDef {
    const char *label;
    float min_v, max_v, step;
    int decimals;
    int color_tag;          /* 0 orange, 1 red, 2 green, 3 blue, 4 cyan */
    size_t offset;
    u32 mood_bit;           /* LIGHT_MOOD_* bit for SCENE/SPRITE sliders, else 0 */
    size_t state_offset;    /* offsetof(LightingState, field) when mood_bit != 0 */
} SliderDef;

typedef struct LightClipboard {
    bool valid;
    LightSourceTuning source;
    float radius_scale;
    float intensity_scale;
    bool has_angle;
    float dir_angle;
    bool has_shaft_mirror;
    bool shaft_mirror;
    bool has_shaft_offset;
    float shaft_uv_offset;
    bool casts_shadows;
    bool jitter;
    char only_when[32];
} LightClipboard;

typedef struct DevCanvas {
    u32 *pixels;
    int w;
    int h;
} DevCanvas;

typedef struct DevUiState {
    bool initialized;
    bool open;
    bool quick_hidden;
    bool guides_on;
    bool dirty;
    bool overlay_shown;
    u16 current_place;
    LightingScene live_scene;
    LightingScene saved_scene;
    LightingGlobal saved_global;
    LightSourceTuning source_baselines[LIGHT_GROUPS_MAX];
    LightClipboard clipboard;
    int preset_era;
    int preset_era_slot;
    bool preset_dropdown_open;
    int preset_dropdown_hover;
    int preview_state;
    u32 live_state_mask;
    int current_tab;
    int selected_source;
    int selected_light;
    bool place_mode;
    int drag_light;
    int drag_tile_rule;
    float drag_tile_wx;
    float drag_tile_wy;
    bool aiming_light;
    int active_slider;
    int hover_slider;
    int hover_ctrl;
    bool mouse_was_down;
    bool rmouse_was_down;
    int flash_timer;
    int flash_kind;
    char flash_msg[44];
    int last_mode;
    int last_on_mode;
    bool last_particles;
    bool last_src_active;

    /* Live 2D Wall Light Blocker tab & canvas drag state */
    int selected_blocker;
    bool blocker_draw_mode;
    bool blocker_snap_hv;
    int blocker_drag_mode;
    float blocker_drag_wx;
    float blocker_drag_wy;

    /* Live FX (Particles + Water Glints) tab & direct canvas gizmo state */
    int selected_emitter;
    int stamp_kind;         /* -1 = idle, else PARTICLE_* kind ready to drop on map */
    int era_stamp_cycle;    /* cycles through era ambient recipes when clicking ERA FX */
    bool stamp_dragging;
    int fx_drag_mode;
    float fx_drag_off_x;
    float fx_drag_off_y;
    bool dlg_ghost_on;
    bool dummy_party_on;
    bool dummy_party_placed;
    float dummy_wx[3];
    float dummy_wy[3];
    bool hover_in_pic;
    float hover_pic_x;
    float hover_pic_y;

    /* Reusable right-side secondary inspector drawer */
    int inspector_kind;
    int inspector_beam_tab; /* 0 = SHAFT, 1 = GOBO, 2 = MOTES */
    int inspector_active_slider;
    int inspector_hover_slider;
    int inspector_hover_ctrl;
} DevUiState;

extern DevUiState dev_ui;

static inline float dev_clampf(float v, float lo, float hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static inline u32 dev_rgba(u8 r, u8 g, u8 b, u8 a)
{
    return ((u32)a << 24) | ((u32)r << 16) | ((u32)g << 8) | (u32)b;
}

static inline bool dev_ui_show_state_bar(void)
{
    return dev_ui.current_tab != TAB_GLOBAL && dev_ui.live_scene.state_count > 0;
}

static inline int dev_ui_sub_y(void)
{
    return dev_ui_show_state_bar() ? (STATE_Y + STATE_H + 3) : SUB_Y_BASE;
}

static inline int dev_ui_act_y(void)  { return dev_ui_sub_y() + SUB_H + 3; }
static inline int dev_ui_cp_y(void)   { return dev_ui_act_y() + ACT_H + 3; }
static inline int dev_ui_prs_y(void)  { return dev_ui_cp_y() + CP_H + 3; }
static inline int dev_ui_when_y(void) { return dev_ui_prs_y() + PRS_H + 3; }

static inline int dev_ui_fx_stamp0_y(void) { return dev_ui_sub_y() + SUB_H + 3; }
static inline int dev_ui_fx_stamp1_y(void) { return dev_ui_fx_stamp0_y() + FX_BAR_H + 2; }
static inline int dev_ui_fx_z_y(void)      { return dev_ui_fx_stamp1_y() + FX_BAR_H + 3; }
static inline int dev_ui_fx_tool_y(void)   { return dev_ui_fx_z_y() + FX_BAR_H + 3; }

static inline int dev_ui_sliders_y(void)
{
    if (dev_ui.current_tab == TAB_LIGHT) {
        return dev_ui_show_state_bar() ? (dev_ui_when_y() + WHEN_H + 4) : (dev_ui_prs_y() + PRS_H + 4);
    }
    if (dev_ui.current_tab == TAB_BLK) {
        int base = dev_ui_act_y() + ACT_H + 3;
        return dev_ui_show_state_bar() ? (base + WHEN_H + 4) : (base + 2);
    }
    if (dev_ui.current_tab == TAB_FX) {
        return dev_ui_fx_tool_y() + FX_BAR_H + 5;
    }
    return dev_ui_sub_y() + SUB_H + 5;
}

static inline int dev_ui_row_h(void)
{
    if (dev_ui.current_tab == TAB_LIGHT) {
        return (dev_ui.live_scene.source_count > 0 &&
                dev_ui.selected_source >= 0 && dev_ui.selected_source < dev_ui.live_scene.source_count &&
                dev_ui.live_scene.sources[dev_ui.selected_source].shape == NSHVC_LIGHT_AREA)
             ? 13 : ROW_H_LIGHT;
    }
    return (dev_ui.current_tab == TAB_FX) ? ROW_H_LIGHT : ROW_H_STD;
}

/* ---- dev_ui_canvas.c ---- */
void dev_canvas_fill(DevCanvas *c, int x, int y, int w, int h, u32 col);
void dev_canvas_stroke(DevCanvas *c, int x, int y, int w, int h, u32 col);
void dev_canvas_text(DevCanvas *c, int x, int y, const char *s, u32 col);
void dev_canvas_text_centered(DevCanvas *c, int x, int y, int w, const char *s, u32 col);
void dev_fps_tick(void);
void dev_fps_draw(float panel_x, float panel_y, float panel_h_win, float scale);
void dev_fps_hide(void);

/* ---- dev_ui_actions.c ---- */
int dev_ui_editing_state_index(void);
bool dev_ui_only_when_active(const char *cond);
void dev_ui_tab_sliders(const SliderDef **out_defs, int *out_count);
bool dev_ui_slider_is_state_overridden(const SliderDef *s);
float dev_ui_slider_get(int idx);
float dev_ui_slider_get_saved(int idx, bool *out_has_baseline);
void dev_ui_slider_set(int idx, float val);
void dev_ui_set_selected_light_angle(float deg);
void dev_ui_capture_saved_baseline(void);
void dev_ui_set_flash(int kind);
void dev_ui_set_status_flash(const char *msg);

bool dev_ui_in_editable_scene(void);
bool dev_ui_world_to_picture(float wx, float wy, float *out_px, float *out_py);
bool dev_ui_pointer_to_world(float win_x, float win_y, float *out_wx, float *out_wy, float *out_px, float *out_py);
void dev_ui_sync_selected_light(void);
bool dev_ui_source_has_tile_rule(const char *sname);
bool dev_ui_find_visible_tile_rule_pos(int rule_idx, float *out_tile_wx, float *out_tile_wy,
                                       float *out_light_px, float *out_light_py);
bool dev_ui_source_is_active_on_screen(const char *sname);
const char *dev_ui_selected_source_only_when(void);
bool dev_ui_find_selected_source_anchor(float *out_wx, float *out_wy);

int dev_ui_count_templates_in_era(int era);
const LightTemplate *dev_ui_nth_template_in_era(int era, int slot);
void dev_ui_cycle_preset_era(int delta);
void dev_ui_cycle_preset_slot(int delta);
void dev_ui_add_preset_light(void);
void dev_ui_apply_preset_light(void);
void dev_ui_add_new_light(void);
void dev_ui_copy_selected_light(void);
void dev_ui_paste_new_light(void);
void dev_ui_paste_onto_selected_light(void);
void dev_ui_delete_selected_light(void);
bool dev_ui_selected_light_casts_shadows(bool *out_has_target);
void dev_ui_toggle_selected_light_shadows(void);
void dev_ui_cycle_selected_light_only_when(void);
void dev_ui_cycle_preview_state(int delta);
void dev_ui_cycle_default_preset(int delta);
void dev_ui_cycle_scene_preset(int delta);

/* ---- dev_ui_render.c ---- */
void dev_ui_render_panel(DevCanvas *c);

/* ---- dev_ui_blockers.c ---- */
void dev_ui_blockers_sliders(const SliderDef **out_defs, int *out_count);
void dev_ui_blockers_render_bars(DevCanvas *c);
int dev_ui_blockers_hit_test_panel(float lx, float ly);
bool dev_ui_blockers_handle_panel_click(int hover_ctrl);
bool dev_ui_blockers_handle_world(const nshvc_input *input, bool pressed, bool down, bool rdown, bool inside_panel);

/* ---- dev_ui_inspector.c ---- */
void dev_ui_inspector_toggle(int kind);
void dev_ui_inspector_sync_tab(int tab);
bool dev_ui_inspector_handle_input(const nshvc_input *input, float left_x, float left_y, float scale,
                                   bool pressed, bool down, bool rpressed);
void dev_ui_inspector_draw(float left_x, float left_y, float scale);
void dev_ui_inspector_hide(void);

/* ---- dev_ui_fx.c ---- */
const char *dev_ui_fx_kind_label(int kind);
int dev_ui_fx_effective_z(const ParticleEmitter *em);
void dev_ui_fx_render_bars(DevCanvas *c);
int dev_ui_fx_hit_test_panel(float lx, float ly);
bool dev_ui_fx_handle_panel_click(int hover_ctrl);
bool dev_ui_fx_handle_world(const nshvc_input *input, bool pressed, bool down, bool rpressed, bool inside_panel);
void dev_ui_fx_draw_gizmos(void);
void dev_ui_fx_hide_gizmos(void);

#endif
