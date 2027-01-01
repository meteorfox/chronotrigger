/*
 * lighting_scene_internal.h: private declarations shared between the runtime lighting
 * director (picture_lighting.c) and the game-state/geometry collector (lighting_scene_collect.c).
 */
#ifndef CT_LIGHTING_SCENE_INTERNAL_H
#define CT_LIGHTING_SCENE_INTERNAL_H

#include "lighting/lighting_config.h"
#include "nshvc/nshvc.h"
#include "system/types.h"

/* Matches DEV_STATE_AUTO / DEV_STATE_BASE in dev_lighting_ui.h. */
enum {
    LS_STATE_PREVIEW_AUTO = -2,
    LS_STATE_PREVIEW_BASE = -1
};

static inline float ls_clampf(float v, float lo, float hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

/* Active game mode queries */
bool ls_in_field(void);
bool ls_in_battle(void);
bool ls_in_world(void);
bool ls_world_tilted(void);

/* World / map-layer to nativeshvc picture-dot coordinate transforms */
float ls_layer_world_to_pic_x(unsigned layer, float wx);
float ls_layer_world_to_pic_y(unsigned layer, float wy);
float ls_scene_world_to_pic_x(bool world, float wx);
float ls_scene_world_to_pic_y(bool world, float wy);

/* Shadow caster and unlit UI rect collection */
void ls_push_shadow(nshvc_shadow_caster *shadows, uint32_t *count,
                    float x, float y, float rx, float ry,
                    float height, float opacity, uint8_t kind);
void ls_collect_actor_shadows(nshvc_shadow_caster *shadows, uint32_t *count,
                              float opacity, bool world);
bool ls_battle_figure_bounds(u8 f, int *min_x, int *max_x, int *min_y, int *max_y);
void ls_collect_unlit_rects(nshvc_rect *rects, uint32_t *count, bool battle, bool world);

/* 2D wall light blocker projection & shared CPU occlusion helper (for light-attached particles) */
void ls_collect_light_blockers(const LightingScene *S, const float smooth_w[LIGHT_STATES_MAX],
                               bool world, nshvc_light_blocker *out, uint32_t *out_count);
bool ls_point_blocked_by_wall(const LightingScene *S, const float smooth_w[LIGHT_STATES_MAX],
                              float lx, float ly, float px, float py);

/* Conditional [[states]] trigger evaluation and smoothstep crossfade tracking */
void ls_update_scene_states(const LightingScene *S, float pic_w, float pic_h, double t,
                            int preview_mode, float smooth_w[LIGHT_STATES_MAX],
                            u32 *out_live_mask);
float ls_eval_only_when_weight(const LightingScene *S, const char *cond,
                               const float smooth_w[LIGHT_STATES_MAX]);

/* Live field Time Gate detection (shared by spatial lighting, lensing ring, and spiral particles) */
enum { LS_TIME_GATES_MAX = 8 };

typedef struct LiveTimeGate {
    bool  expanded; /* false: resting 0x97 orb (~7.5px); true: open 0x57 vortex + SHAPE_HOLE */
    float wx, wy;   /* portal center in field world dots */
    float px, py;   /* portal center in picture dots */
    float rim_r;    /* live circular rim radius in dots */
} LiveTimeGate;

int ls_collect_time_gates(LiveTimeGate out[LS_TIME_GATES_MAX]);

/* Optional CT_DEV_DEBUG diagnostics dump */
void ls_debug_dump_state(void);

#endif
