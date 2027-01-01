/*
 * dev_lighting_ui.h: tabbed real-time lighting editor HUD (toggle via F9 or --light-editor).
 *
 * Organized into 4 panes backed by TOML files in lighting/:
 *   GLOBAL - Master multipliers (shadow, rim, light, ambient lift) & fallback default preset
 *   SCENE  - Curated mood preset picker (< PRESET >), ambient, directional sun/moon, glow
 *   LIGHT  - Per-light-source tuning (< 1/N NAME >) for colour, radius, intensity, falloff, flicker, core
 *   SPRITE - Cast shadow shape (OVAL vs SPRITE silhouette), opacity, length, softness, rim, body shading, AO
 */
#ifndef CT_DEV_LIGHTING_UI_H
#define CT_DEV_LIGHTING_UI_H

#include "nshvc/nshvc.h"
#include "system/types.h"
#include "lighting/lighting_config.h"

enum {
    DEV_STATE_AUTO = -2,    /* Live runtime triggers evaluate states automatically */
    DEV_STATE_BASE = -1     /* Force-preview base [scene] (all states inactive) */
};

bool dev_lighting_is_open(void);
void dev_lighting_toggle(void);
bool dev_lighting_guides_on(void);
void dev_lighting_toggle_guides(void);
/* True while the user holds Space in the editor to A/B compare without particles/water glints. */
bool dev_lighting_bypass_particles(void);
/* Returns DEV_STATE_AUTO (-2), DEV_STATE_BASE (-1), or forced preview state index 0..state_count-1. */
int dev_lighting_preview_state(void);
/* Called each frame by picture_lighting with the bitmask of live-triggered states. */
void dev_lighting_set_live_state_mask(u32 mask);
/* Returns true if the dev panel consumed pointer input this frame. */
bool dev_lighting_update(const nshvc_input *input);
void dev_lighting_draw(void);

/* Optional state override from Android dev_scene.txt (state=<id|base|auto>). */
const char *lighting_dev_warp_state_override(void);

/* Loads the TOML/factory config when entering a new place and returns the live editable scene. */
const LightingScene *dev_lighting_sync_scene(u16 place);

#endif
