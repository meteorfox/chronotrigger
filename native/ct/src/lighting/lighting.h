/*
 * lighting.h: single integration facade for optional 2D dynamic lighting (CT_LIGHTING)
 * and its optional in-game editor / dev warp tools (CT_LIGHTING_EDITOR).
 *
 * Upstream game files include only this header; every entry point compiles to an inline
 * no-op when disabled, leaving zero hard dependencies on the lighting subsystem.
 */
#ifndef CT_LIGHTING_H
#define CT_LIGHTING_H

#include "nshvc/nshvc.h"
#include "system/types.h"

#ifdef CT_LIGHTING
void lighting_parse_args(int *argc, char **argv);
void lighting_init(void);
void lighting_adjust_sprites(nshvc_sprite *list, uint32_t count);
void lighting_draw_scene(void);
bool lighting_editor_mode_requested(void);
#else
static inline void lighting_parse_args(int *argc, char **argv) { (void)argc; (void)argv; }
static inline void lighting_init(void) {}
static inline void lighting_adjust_sprites(nshvc_sprite *list, uint32_t count) { (void)list; (void)count; }
static inline void lighting_draw_scene(void) {}
static inline bool lighting_editor_mode_requested(void) { return false; }
#endif

#if defined(CT_LIGHTING) && defined(CT_LIGHTING_EDITOR)
bool lighting_editor_available(void);
bool lighting_editor_is_open(void);
void lighting_editor_toggle(void);
bool lighting_update(const nshvc_input *input);
void lighting_draw_overlay(void);
bool lighting_dev_warp(void);
void lighting_dev_warp_settings(const char **out_lighting, const char **out_particles, const char **out_cathode);
#else
static inline bool lighting_editor_available(void) { return false; }
static inline bool lighting_editor_is_open(void) { return false; }
static inline void lighting_editor_toggle(void) {}
static inline bool lighting_update(const nshvc_input *input) { (void)input; return false; }
static inline void lighting_draw_overlay(void) {}
static inline bool lighting_dev_warp(void) { return false; }
static inline void lighting_dev_warp_settings(const char **out_lighting, const char **out_particles, const char **out_cathode)
{
    (void)out_lighting;
    (void)out_particles;
    (void)out_cathode;
}
#endif

#endif
