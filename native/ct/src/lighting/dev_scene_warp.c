/*
 * dev_scene_warp.c: developer launch warp for quickly inspecting lighting scenes
 * (compiled only when CT_LIGHTING_EDITOR is enabled).
 *
 * Set CT_DEV_SCENE=campfire | magus | magus_gate | 1000ad | 600ad | 2300ad | 65mbc |
 * 12000bc | zeal | fall | 1999ad | 0xNNN (plus optional CT_DEV_X, CT_DEV_Y, CT_DEV_STORY_PROG)
 * to jump straight into a map on startup. Kept out of gameplay state (NOT_STATE).
 */
#include <stdlib.h>
#include <string.h>

#include "field/field.h"
#include "lighting/lighting.h"
#include "menu/menu_core.h"
#include "system/game.h"

bool lighting_dev_warp(void)
{
    const char *scene = getenv("CT_DEV_SCENE");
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
    const char *env_x = getenv("CT_DEV_X");
    const char *env_y = getenv("CT_DEV_Y");
    const char *env_story = getenv("CT_DEV_STORY_PROG");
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
