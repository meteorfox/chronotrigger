/* settings.c: the settings of the program itself, their file, and full screen (settings.h). */
#ifdef CT_LIGHTING
#include <stdlib.h>
#endif
#include <string.h>

#include "input/controls.h"
#include "lighting/lighting.h"
#include "nshvc/nshvc.h"
#include "system/settings.h"

/* FILE_VERSION goes up when SavedSettings changes. The language was a yes or no to Japanese before there were three:
   its numbers mean what they did. */
enum { FILE_VERSION = 1, LIGHTING_MODE_MASK = 0x03, LIGHTING_NO_PARTICLES = 0x80 };
typedef struct SavedSettings {
    u32 version, size;                  /* FILE_VERSION, and that of this record */
    u8 full_screen;
    u8 language;                        /* Language */
    Bindings bindings;
    u8 cathode_ray;                     /* 0 in the files from before there was one: they had no use for this byte */
    u8 lighting;                        /* low bits: LightingMode; bit 0x80: particles off; 0 in older files */
} SavedSettings;
_Static_assert(sizeof(SavedSettings) == 48, "a record of another size is not read, and the player's choices are lost");

static const char settings_file[] = "settings.sav";
static bool wants_full_screen = true;   /* until the player chooses a window */
static Language wants_language = LANGUAGE_RESTORED;     /* until the player chooses another */
static bool wants_cathode_ray;
static LightingMode wants_lighting = LIGHTING_OFF;
static bool wants_particles = true;     /* enabled by default whenever lighting is on */

/* A file that is not whole, or whose controls could not be played with, is left alone, and everything is as usual. */
static void settings_load(void)
{
    SavedSettings file;

    if (nshvc_save_read(settings_file, &file, sizeof file) != (int)sizeof file || file.version != FILE_VERSION
        || file.size != sizeof file || !controls_valid(&file.bindings)) {
        return;
    }
    wants_full_screen = file.full_screen != 0;
    wants_language = file.language < LANGUAGES ? (Language)file.language : LANGUAGE_RESTORED;
    wants_cathode_ray = file.cathode_ray != 0;
    u8 lmode = (u8)(file.lighting & LIGHTING_MODE_MASK);
    wants_lighting = lmode < LIGHTING_MODES ? (LightingMode)lmode : LIGHTING_OFF;
    wants_particles = (file.lighting & LIGHTING_NO_PARTICLES) == 0;
    bindings = file.bindings;
}

void settings_save(void)
{
    SavedSettings file;

    memset(&file, 0, sizeof file);
    file.version = FILE_VERSION;
    file.size = sizeof file;
    file.full_screen = wants_full_screen;
    file.language = (u8)wants_language;
    file.cathode_ray = wants_cathode_ray;
    file.lighting = (u8)((u8)wants_lighting | (wants_particles ? 0u : LIGHTING_NO_PARTICLES));
    file.bindings = bindings;
    nshvc_save_write(settings_file, &file, sizeof file);
}

#ifdef CT_FILTER
bool settings_has_filter(void)
{
    return true;
}

static void show_cathode_ray(void)
{
    nshvc_display_filter(wants_cathode_ray ? NSHVC_FILTER_CRT : NSHVC_FILTER_NONE);
}
#else
bool settings_has_filter(void)
{
    return false;
}

static void show_cathode_ray(void) {}
#endif

#ifdef CT_LIGHTING
bool settings_has_lighting(void)
{
    return true;
}
#else
bool settings_has_lighting(void)
{
    return false;
}
#endif

void settings_start(void)
{
    controls_defaults();
    settings_load();
#ifdef CT_LIGHTING
    if (lighting_editor_mode_requested() && wants_lighting == LIGHTING_OFF) {
        wants_lighting = LIGHTING_SMOOTH;
    }
    {
        const char *env_light = getenv("CT_DEV_LIGHTING");
        const char *env_part = getenv("CT_DEV_PARTICLES");
        const char *env_crt = getenv("CT_DEV_CATHODE");
        lighting_dev_warp_settings(&env_light, &env_part, &env_crt);
        if (env_light != NULL) {
            if (strcmp(env_light, "smooth") == 0) {
                wants_lighting = LIGHTING_SMOOTH;
            } else if (strcmp(env_light, "pixel") == 0) {
                wants_lighting = LIGHTING_PIXEL;
            } else if (strcmp(env_light, "off") == 0) {
                wants_lighting = LIGHTING_OFF;
            }
        }
        if (env_part != NULL) {
            if (strcmp(env_part, "on") == 0 || strcmp(env_part, "1") == 0) {
                wants_particles = true;
            } else if (strcmp(env_part, "off") == 0 || strcmp(env_part, "0") == 0) {
                wants_particles = false;
            }
        }
        if (env_crt != NULL) {
            if (strcmp(env_crt, "on") == 0 || strcmp(env_crt, "1") == 0) {
                wants_cathode_ray = true;
            } else if (strcmp(env_crt, "off") == 0 || strcmp(env_crt, "0") == 0) {
                wants_cathode_ray = false;
            }
        }
    }
#endif
    show_cathode_ray();
    if (settings_has_window() && settings_full_screen() != wants_full_screen) {
        nshvc_full_screen(wants_full_screen);
    }
}

void settings_update(void)
{
    if (settings_has_window() && settings_full_screen() != wants_full_screen) {
        wants_full_screen = !wants_full_screen;
        settings_save();
    }
}

bool settings_has_window(void)
{
    return nshvc_display_info().full_screen_switch != 0;
}

bool settings_full_screen(void)
{
    return nshvc_display_info().full_screen != 0;
}

void settings_switch_full_screen(void)
{
    if (settings_has_window()) {
        wants_full_screen = !settings_full_screen();
        nshvc_full_screen(wants_full_screen);
        settings_save();
    }
}

bool settings_cathode_ray(void)
{
    return wants_cathode_ray;
}

void settings_switch_cathode_ray(void)
{
    wants_cathode_ray = !wants_cathode_ray;
    show_cathode_ray();
    settings_save();
}

LightingMode settings_lighting(void)
{
    return settings_has_lighting() ? wants_lighting : LIGHTING_OFF;
}

void settings_cycle_lighting(void)
{
    wants_lighting = (LightingMode)((wants_lighting + 1) % LIGHTING_MODES);
    settings_save();
}

void settings_set_lighting(LightingMode mode)
{
    if (mode < LIGHTING_MODES && wants_lighting != mode) {
        wants_lighting = mode;
        settings_save();
    }
}

bool settings_particles(void)
{
    return settings_has_lighting() && wants_lighting != LIGHTING_OFF && wants_particles;
}

void settings_switch_particles(void)
{
    wants_particles = !wants_particles;
    settings_save();
}

void settings_set_particles(bool on)
{
    if (wants_particles != on) {
        wants_particles = on;
        settings_save();
    }
}

Language settings_language(void)
{
    return wants_language;
}

void settings_choose_language(Language of)
{
    wants_language = of;
    settings_save();
}
