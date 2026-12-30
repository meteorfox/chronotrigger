/*
 * lighting_battle.h: dynamic battle lighting and spell spark effects.
 *
 * Ties live Chrono Trigger battle Tech/Magic positions (effect sprites, layer-3 screen
 * circles/triangles, and caster hand-charge frames) to bright shadow-casting point lights
 * and elemental spark bursts so party members and enemies throw dramatic radial shadows
 * away from active spells.
 *
 * Keeps no gameplay state (excluded from state/run-ahead in CMakeLists.txt).
 */
#ifndef CT_LIGHTING_BATTLE_H
#define CT_LIGHTING_BATTLE_H

#include "lighting/lighting_config.h"
#include "nshvc/nshvc.h"

/* Clears cached battle spell envelopes and afterglow state (call when leaving battle or toggling off). */
void lighting_battle_reset(void);

/* Applies battle mood drama, active Tech/Magic point lights, shadow clarity boost, and spark bursts. */
void lighting_battle_apply(nshvc_lighting *L,
                           nshvc_point_light *lights, uint32_t *light_count,
                           nshvc_shadow_caster *shadows, uint32_t shadow_count,
                           const LightingGlobal *G, double t);

#endif
