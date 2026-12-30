/*
 * settings.h: what the player has chosen for the program itself, apart from any saved game: the language, full screen
 * or a window, the picture as a television with a tube shows it, and the player's controls (input/controls.h). They are
 * a file of their own beside the saved games.
 */
#ifndef CT_SETTINGS_H
#define CT_SETTINGS_H

#include "system/types.h"

void settings_start(void);              /* at the start of the program: reads them and sets the window by them */
void settings_update(void);             /* once an update: a switch made by the system's own keys or menu is kept too */
void settings_save(void);

bool settings_has_window(void);         /* a computer's: it can be full screen or not, and be closed */
bool settings_full_screen(void);
void settings_switch_full_screen(void);

bool settings_has_filter(void);         /* whether the engine has one (CMakeLists.txt) */
bool settings_cathode_ray(void);        /* the engine's CRT filter; off until the player chooses it */
void settings_switch_cathode_ray(void);

typedef enum LightingMode { LIGHTING_OFF, LIGHTING_SMOOTH, LIGHTING_PIXEL, LIGHTING_MODES } LightingMode;
bool settings_has_lighting(void);       /* whether optional 2D lighting was compiled in (CMakeLists.txt) */
LightingMode settings_lighting(void);   /* optional 2D dynamic lighting pass */
void settings_cycle_lighting(void);
void settings_set_lighting(LightingMode mode);
bool settings_particles(void);          /* optional 2D atmospheric particles (requires lighting != OFF) */
void settings_switch_particles(void);
void settings_set_particles(bool on);

Language settings_language(void);       /* the one asked for, there or not: the game follows when it can (system/language.h) */
void settings_choose_language(Language of);

#endif
