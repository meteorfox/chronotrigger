/*
 * dev_scene_warp.c: developer launch warp for quickly inspecting lighting scenes
 * (compiled only when CT_LIGHTING_EDITOR is enabled).
 *
 * Set CT_DEV_SCENE=campfire | magus | magus_gate | gate | battle | 1000ad | 600ad | 2300ad | 65mbc |
 * 12000bc | zeal | fall | 1999ad | 0xNNN (plus optional CT_DEV_X, CT_DEV_Y, CT_DEV_STORY_PROG,
 * CT_DEV_STATE) to jump straight into a map on startup. On Android, falls back to reading
 * key=value lines (scene, x, y, story_prog, state, lighting, particles, cathode) from
 * /sdcard/Android/data/com.nativeshvc.ct/files/dev_scene.txt.
 * Kept out of gameplay state (NOT_STATE).
 */
#ifdef __ANDROID__
#include <stdio.h>
#endif
#include <stdlib.h>
#include <string.h>

#include "field/field.h"
#include "lighting/dev_lighting_ui.h"
#include "lighting/lighting.h"
#include "menu/menu_core.h"
#include "system/game.h"

static char dev_warp_state_buf[32];

#ifdef __ANDROID__
static char dev_warp_lighting_buf[16];
static char dev_warp_particles_buf[16];
static char dev_warp_cathode_buf[16];

typedef struct {
    char scene[64];
    char x[16];
    char y[16];
    char story_prog[16];
    char state[32];
    char lighting[16];
    char particles[16];
    char cathode[16];
} AndroidDevWarp;

static bool read_android_dev_warp(AndroidDevWarp *out)
{
    static const char *const paths[] = {
        "/sdcard/Android/data/com.nativeshvc.ct/files/dev_scene.txt",
        "/storage/emulated/0/Android/data/com.nativeshvc.ct/files/dev_scene.txt",
    };
    memset(out, 0, sizeof(*out));
    FILE *fp = NULL;
    for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); i++) {
        fp = fopen(paths[i], "r");
        if (fp != NULL) {
            break;
        }
    }
    if (fp == NULL) {
        return false;
    }
    char line[128];
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r' || line[len - 1] == ' ' || line[len - 1] == '\t')) {
            line[--len] = '\0';
        }
        if (len == 0 || line[0] == '#') {
            continue;
        }
        char *eq = strchr(line, '=');
        if (eq == NULL) {
            if (out->scene[0] == '\0') {
                snprintf(out->scene, sizeof(out->scene), "%s", line);
            }
            continue;
        }
        *eq = '\0';
        const char *key = line;
        const char *val = eq + 1;
        if (strcmp(key, "scene") == 0) {
            snprintf(out->scene, sizeof(out->scene), "%s", val);
        } else if (strcmp(key, "x") == 0) {
            snprintf(out->x, sizeof(out->x), "%s", val);
        } else if (strcmp(key, "y") == 0) {
            snprintf(out->y, sizeof(out->y), "%s", val);
        } else if (strcmp(key, "story_prog") == 0) {
            snprintf(out->story_prog, sizeof(out->story_prog), "%s", val);
        } else if (strcmp(key, "state") == 0) {
            snprintf(out->state, sizeof(out->state), "%s", val);
        } else if (strcmp(key, "lighting") == 0) {
            snprintf(out->lighting, sizeof(out->lighting), "%s", val);
        } else if (strcmp(key, "particles") == 0) {
            snprintf(out->particles, sizeof(out->particles), "%s", val);
        } else if (strcmp(key, "cathode") == 0) {
            snprintf(out->cathode, sizeof(out->cathode), "%s", val);
        }
    }
    fclose(fp);
    return true;
}
#endif

void lighting_dev_warp_settings(const char **out_lighting, const char **out_particles, const char **out_cathode)
{
#ifdef __ANDROID__
    dev_warp_lighting_buf[0] = '\0';
    dev_warp_particles_buf[0] = '\0';
    dev_warp_cathode_buf[0] = '\0';

    AndroidDevWarp file_warp;
    if (!read_android_dev_warp(&file_warp)) {
        return;
    }
    if (file_warp.lighting[0] != '\0') {
        snprintf(dev_warp_lighting_buf, sizeof(dev_warp_lighting_buf), "%s", file_warp.lighting);
        if (out_lighting != NULL && (*out_lighting == NULL || (*out_lighting)[0] == '\0')) {
            *out_lighting = dev_warp_lighting_buf;
        }
    }
    if (file_warp.particles[0] != '\0') {
        snprintf(dev_warp_particles_buf, sizeof(dev_warp_particles_buf), "%s", file_warp.particles);
        if (out_particles != NULL && (*out_particles == NULL || (*out_particles)[0] == '\0')) {
            *out_particles = dev_warp_particles_buf;
        }
    }
    if (file_warp.cathode[0] != '\0') {
        snprintf(dev_warp_cathode_buf, sizeof(dev_warp_cathode_buf), "%s", file_warp.cathode);
        if (out_cathode != NULL && (*out_cathode == NULL || (*out_cathode)[0] == '\0')) {
            *out_cathode = dev_warp_cathode_buf;
        }
    }
#else
    (void)out_lighting;
    (void)out_particles;
    (void)out_cathode;
#endif
}

const char *lighting_dev_warp_state_override(void)
{
    return dev_warp_state_buf[0] != '\0' ? dev_warp_state_buf : NULL;
}

bool lighting_dev_warp(void)
{
    const char *scene = getenv("CT_DEV_SCENE");
    const char *env_x = getenv("CT_DEV_X");
    const char *env_y = getenv("CT_DEV_Y");
    const char *env_story = getenv("CT_DEV_STORY_PROG");
    dev_warp_state_buf[0] = '\0';
#ifdef __ANDROID__
    AndroidDevWarp file_warp;
    if ((scene == NULL || scene[0] == '\0') && read_android_dev_warp(&file_warp)) {
        if (file_warp.scene[0] != '\0') {
            scene = file_warp.scene;
        }
        if ((env_x == NULL || env_x[0] == '\0') && file_warp.x[0] != '\0') {
            env_x = file_warp.x;
        }
        if ((env_y == NULL || env_y[0] == '\0') && file_warp.y[0] != '\0') {
            env_y = file_warp.y;
        }
        if ((env_story == NULL || env_story[0] == '\0') && file_warp.story_prog[0] != '\0') {
            env_story = file_warp.story_prog;
        }
        if (file_warp.state[0] != '\0') {
            snprintf(dev_warp_state_buf, sizeof(dev_warp_state_buf), "%s", file_warp.state);
        }
    }
#endif
    if (scene == NULL || scene[0] == '\0') {
        return false;
    }
    MenuNewGameMemory();
    game.begun = true;
    game.joined = 0xFE;                 /* all 7 characters */
    game.march[0] = CRONO;
    game.march[1] = LUCCA;
    game.march[2] = MARLE;
    game.march[3] = ROBO;
    game.march[4] = FROG;
    game.march[5] = AYLA;
    game.march[6] = MAGUS;

    if (strcmp(scene, "campfire") == 0) {
        /* Fiona's Forest campfire clearing (0x1B4): Lucca, Crono, Marle, Robo, Frog, Ayla around the fire */
        game.march[0] = LUCCA;
        game.march[1] = CRONO;
        game.march[2] = MARLE;
        game.arrival = (Arrival){ .place = 0x1B4, .x = 0x08, .y = 0x0A, .facing = 0 };
    } else if (strcmp(scene, "magus") == 0) {
        /* Magus's Castle Inner Sanctum (0x0AC): dark hall where flames ignite along the walkway */
        game.march[0] = CRONO;
        game.march[1] = FROG;
        game.march[2] = LUCCA;
        game.arrival = (Arrival){ .place = 0x0AC, .x = 0x08, .y = 0x1B, .facing = 0 };
    } else if (strcmp(scene, "magus_gate") == 0) {
        /* Magus's Castle exterior gate (0x0A5) */
        game.march[0] = CRONO;
        game.march[1] = FROG;
        game.march[2] = LUCCA;
        game.arrival = (Arrival){ .place = 0x0A5, .x = 0x08, .y = 0x16, .facing = 0 };
    } else if (strcmp(scene, "gate") == 0) {
        /* Guardia Forest 1000 A.D. (0x014): resting Time Gate orb in the clearing (walk right to open) */
        game.march[0] = CRONO;
        game.march[1] = MARLE;
        game.march[2] = LUCCA;
        game.story[STORY_PROGRESS] = 0x40;
        game.arrival = (Arrival){ .place = 0x014, .x = 0x07, .y = 0x0B, .facing = 3 };
    } else if (strcmp(scene, "fair") == 0) {
        /* Millennial Fair / Leene Square 1000 A.D. (0x005) */
        game.march[0] = CRONO;
        game.march[1] = MARLE;
        game.march[2] = LUCCA;
        game.arrival = (Arrival){ .place = 0x005, .x = 0x10, .y = 0x10, .facing = 0 };
    } else if (strcmp(scene, "woods") == 0) {
        /* Cursed Woods 600 A.D. (0x08C) */
        game.march[0] = CRONO;
        game.march[1] = FROG;
        game.march[2] = LUCCA;
        game.story[STORY_PROGRESS] = 0x40;
        game.arrival = (Arrival){ .place = 0x08C, .x = 0x10, .y = 0x10, .facing = 0 };
    } else if (strcmp(scene, "ruins") == 0) {
        /* Site 16 Ruins 2300 A.D. (0x0D2) */
        game.march[0] = CRONO;
        game.march[1] = MARLE;
        game.march[2] = LUCCA;
        game.story[STORY_PROGRESS] = 0x40;
        game.arrival = (Arrival){ .place = 0x0D2, .x = 0x10, .y = 0x10, .facing = 0 };
    } else if (strcmp(scene, "enhasa") == 0) {
        /* Enhasa 12,000 B.C. (0x141) */
        game.march[0] = CRONO;
        game.march[1] = MARLE;
        game.march[2] = LUCCA;
        game.story[STORY_PROGRESS] = 0x90;
        game.arrival = (Arrival){ .place = 0x141, .x = 0x10, .y = 0x12, .facing = 0 };
    } else if (strcmp(scene, "mystic") == 0) {
        /* Mystic Mountains 65,000,000 B.C. (0x110) */
        game.march[0] = CRONO;
        game.march[1] = MARLE;
        game.march[2] = LUCCA;
        game.story[STORY_PROGRESS] = 0x40;
        game.arrival = (Arrival){ .place = 0x110, .x = 0x0A, .y = 0x0C, .facing = 0 };
    } else if (strcmp(scene, "battle") == 0) {
        /* Truce Canyon 600 A.D. (0x070): immediate enemy encounter with Crono, Lucca, and Marle
           at full MP and all single/dual techs unlocked for testing dynamic battle spell lighting. */
        game.march[0] = CRONO;
        game.march[1] = LUCCA;
        game.march[2] = MARLE;
        for (int c = 0; c < CHARACTERS; c++) {
            game.characters[c].level = 20;
            game.characters[c].hp = 320;
            game.characters[c].hp_most = 320;
            game.characters[c].hp_most_with_gear = 320;
            game.characters[c].mp = 99;
            game.characters[c].mp_most = 99;
            game.characters[c].abilities.speed = 14;
            game.characters[c].with_gear.speed = 14;
            game.characters[c].abilities.magic = 20;
            game.characters[c].with_gear.magic = 20;
            game.techniques[c] = 0xFF;
            game.techniques_counted[c] = 8;
        }
        for (int g = CHARACTERS; g < TECH_GROUPS; g++) {
            game.techniques[g] = 0xE0;
        }
        game.settings.active_mode = false;
        game.arrival = (Arrival){ .place = 0x070, .x = 0x0B, .y = 0x1A, .facing = 0 };
    } else if (strcmp(scene, "1000ad") == 0) {
        game.arrival = (Arrival){ .place = 0x1F0, .x = 52, .y = 35, .facing = 0 };
    } else if (strcmp(scene, "600ad") == 0) {
        game.arrival = (Arrival){ .place = 0x1F1, .x = 85, .y = 62, .facing = 0 };
    } else if (strcmp(scene, "2300ad") == 0) {
        game.arrival = (Arrival){ .place = 0x1F2, .x = 33, .y = 48, .facing = 0 };
    } else if (strcmp(scene, "65mbc") == 0) {
        game.arrival = (Arrival){ .place = 0x1F3, .x = 65, .y = 62, .facing = 0 };
    } else if (strcmp(scene, "12000bc") == 0) {
        game.arrival = (Arrival){ .place = 0x1F4, .x = 52, .y = 50, .facing = 0 };
    } else if (strcmp(scene, "zeal") == 0) {
        game.arrival = (Arrival){ .place = 0x1F5, .x = 100, .y = 54, .facing = 0 };
    } else if (strcmp(scene, "fall") == 0) {
        game.arrival = (Arrival){ .place = 0x1F6, .x = 142, .y = 50, .facing = 0 };
    } else if (strcmp(scene, "1999ad") == 0) {
        game.arrival = (Arrival){ .place = 0x1F7, .x = 52, .y = 35, .facing = 0 };
    } else {
        char *end = NULL;
        unsigned long id = strtoul(scene, &end, 0);
        if (end == scene || id >= WORLDS_END) {
            return false;
        }
        u8 sx = 0x08, sy = 0x0A;
        if (id >= FIRST_WORLD) {
            static const u8 world_spawns[8][2] = {
                { 52, 35 }, { 85, 62 }, { 33, 48 }, { 65, 62 },
                { 52, 50 }, { 100, 54 }, { 142, 50 }, { 52, 35 }
            };
            unsigned wi = (unsigned)(id - FIRST_WORLD);
            if (wi < 8) {
                sx = world_spawns[wi][0];
                sy = world_spawns[wi][1];
            }
        }
        game.arrival = (Arrival){ .place = (u16)id, .x = sx, .y = sy, .facing = 0 };
    }
    if (env_x != NULL && env_x[0] != '\0') {
        game.arrival.x = (u8)strtoul(env_x, NULL, 0);
    }
    if (env_y != NULL && env_y[0] != '\0') {
        game.arrival.y = (u8)strtoul(env_y, NULL, 0);
    }
    if (env_story != NULL && env_story[0] != '\0') {
        u8 prog = (u8)strtoul(env_story, NULL, 0);
        game.story[STORY_PROGRESS] = prog;
        if (prog >= 0xD4) {
            /* Enable Black Omen active flags for all four eras (12000 BC Fall, 600 AD, 1000 AD, 2300 AD). */
            game.story[0x1F7] |= 0x1E;
        }
    }
    return true;
}
