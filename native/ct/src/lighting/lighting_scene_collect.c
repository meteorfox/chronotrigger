/*
 * lighting_scene_collect.c: reads live Chrono Trigger field, world, and battle state to
 * transform world coordinates into picture dots, collect actor shadow casters and unlit
 * UI rectangles, and evaluate conditional [[states]] triggers with smooth crossfades.
 *
 * Keeps no gameplay state (excluded from state/run-ahead in CMakeLists.txt).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EFFECT_NONE BTLGFX_EFFECT_NONE
#include "btlgfx/btlgfx.h"
#include "btlgfx/btlgfx_figures.h"
#include "btlgfx/btlgfx_screen.h"
#undef EFFECT_NONE
#include "field/field.h"
#include "field/field_frame.h"
#include "field/field_map.h"
#include "field/field_objects.h"
#include "field/field_video.h"
#include "lighting/lighting_scene_internal.h"
#include "system/game.h"
#include "system/system.h"
#include "video/picture.h"
#include "video/view.h"
#define OBJECT_LEADER WORLD_OBJECT_LEADER
#include "world/world.h"
#include "world/world_craft.h"
#include "world/world_map.h"
#include "world/world_objects.h"
#include "world/world_people.h"
#undef OBJECT_LEADER

/* ---- Coordinate Transforms & Mode Queries ---- */

/* Converts a 256x224 field screen coordinate to nativeshvc picture dots (handles widescreen margins). */
static float pic_x(float sx) { return sx + (float)view.margin; }
static float pic_y(float sy) { return sy + (float)picture_rows_above(); }

/* Converts a world-space dot coordinate on a map layer to nativeshvc picture dots (matches FieldScreenShow). */
float ls_layer_world_to_pic_x(unsigned layer, float wx)
{
    bool shakes = !field_map.layers[layer].on_its_own;
    int across = MapLayerX(&field_map.layers[layer])
               + (shakes ? field_screen.shake_x : 0)
               - FieldLayerSlideX((int)layer);
    return pic_x(wx - (float)across);
}

float ls_layer_world_to_pic_y(unsigned layer, float wy)
{
    bool shakes = !field_map.layers[layer].on_its_own;
    int down = MapLayerY(&field_map.layers[layer])
             + (shakes ? field_screen.shake_y : 0)
             - FieldLayerSlideY((int)layer);
    return pic_y(wy - (float)down);
}

static float world_to_pic_x(float wx) { return ls_layer_world_to_pic_x(LAYER_1, wx); }
static float world_to_pic_y(float wy) { return ls_layer_world_to_pic_y(LAYER_1, wy); }

bool ls_in_field(void)
{
    const FrameWork *work = system_frame_work_now();
    return work != NULL && work->run == FieldFrameWork;
}

bool ls_in_battle(void)
{
    const FrameWork *work = system_frame_work_now();
    return work != NULL && work->run == BattleGfxFrameWork;
}

bool ls_in_world(void)
{
    const FrameWork *work = system_frame_work_now();
    return work != NULL && work->run == WorldFrameWork && world_shown == SHOWS_WORLD;
}

bool ls_world_tilted(void)
{
    return world_tilted_ground.on;
}

/* Converts a wrapping overworld dot coordinate to nativeshvc picture dots (matches WorldShowPictureParts). */
static float world_map_to_pic_x(float wx)
{
    int ix = (int)floorf(wx);
    float fx = wx - (float)ix;
    float sx = (float)WorldOnScreenX(ix) + fx - (float)picture.layer[LAYER_2].scroll_x_part / 256.0f;
    return pic_x(sx);
}

static float world_map_to_pic_y(float wy)
{
    int iy = (int)floorf(wy);
    float fy = wy - (float)iy;
    float sy = (float)WorldOnScreenY(iy) + fy - (float)picture.layer[LAYER_2].scroll_y_part / 256.0f;
    return pic_y(sy);
}

float ls_scene_world_to_pic_x(bool world, float wx)
{
    return world ? world_map_to_pic_x(wx) : world_to_pic_x(wx);
}

float ls_scene_world_to_pic_y(bool world, float wy)
{
    return world ? world_map_to_pic_y(wy) : world_to_pic_y(wy);
}

/* ---- Diagnostics ---- */

void ls_debug_dump_state(void)
{
    static u16 last_place = 0xFFFF;
    static u32 frames = 0;
    const char *dbg = getenv("CT_DEV_DEBUG");
    if (dbg == NULL || dbg[0] == '\0') {
        return;
    }
    if (game.arrival.place != last_place) {
        last_place = game.arrival.place;
        frames = 0;
    }
    frames++;
    if (frames != 60 && frames != 340 && frames != 1050) {
        return;
    }
    if (ls_in_world()) {
        fprintf(stderr, "[light-dbg] f=%u world=0x%03X scroll1=(%u,%u) scroll2=(%u,%u) scroll3=(%d,%d) "
                        "leader=(%u,%u) air=(%u,%u) story0=0x%02X tilted=%d\n",
                frames, (unsigned)(FIRST_WORLD + world_map.number),
                world_map.layers[0].x, world_map.layers[0].y,
                world_map.layers[1].x, world_map.layers[1].y,
                picture.layer[LAYER_3].scroll_x, picture.layer[LAYER_3].scroll_y,
                game.travel.walkers[0].x, game.travel.walkers[0].y,
                game.travel.air_place.x, game.travel.air_place.y,
                game.story[STORY_PROGRESS], (int)world_tilted_ground.on);
        return;
    }
    fprintf(stderr, "[light-dbg] f=%u place=0x%03X scroll1=(%d,%d) scroll2=(%d,%d) scroll3=(%d,%d) objs=%u\n",
            frames, game.arrival.place,
            MapLayerX(&field_map.layers[LAYER_1]), MapLayerY(&field_map.layers[LAYER_1]),
            MapLayerX(&field_map.layers[LAYER_2]), MapLayerY(&field_map.layers[LAYER_2]),
            MapLayerX(&field_map.layers[LAYER_3]), MapLayerY(&field_map.layers[LAYER_3]),
            object_count);
    for (unsigned i = 0; i < object_count && i < FIELD_OBJECTS; i++) {
        const FieldObject *o = &field_objects[i];
        if (o->out_of_play && o->drawing_state <= 0) {
            continue;
        }
        fprintf(stderr, "  obj[%2u] type=%u kind=0x%02X draw=%d in_pic=%d world=(%.1f,%.1f) scr=(%d,%d)\n",
                i, o->type, o->kind, o->drawing_state, o->in_picture,
                (float)o->x / 16.0f, (float)o->y / 16.0f, o->screen_x, o->screen_y);
    }
    if (strcmp(dbg, "tiles") == 0) {
        const MapLayer *ml2 = &field_map.layers[LAYER_2];
        for (unsigned r = 0; r < ml2->rows && r < MAP_SIDE; r++) {
            for (unsigned c = 0; c < ml2->columns && c < MAP_SIDE; c++) {
                u16 tid = field_map.tiles[LAYER_2][r][c];
                if (tid != 0) {
                    fprintf(stderr, "  L2 tile[%u,%u]=0x%03X world=(%u,%u)\n",
                            c, r, tid, c * 16 + 8, r * 16 + 8);
                }
            }
        }
    }
}

/* ---- Actor Shadow Collection ---- */

void ls_push_shadow(nshvc_shadow_caster *shadows, uint32_t *count,
                    float x, float y, float rx, float ry,
                    float height, float opacity, uint8_t kind)
{
    if (*count >= NSHVC_SHADOWS_MAX || opacity <= 0.001f) {
        return;
    }
    shadows[(*count)++] = (nshvc_shadow_caster){
        .x = x, .y = y,
        .radius_x = rx, .radius_y = ry,
        .height = height, .opacity = opacity,
        .kind = kind
    };
}

static void scan_sprite_opaque_bounds(const Sprite *sp, int base_x, int base_y,
                                      bool *seen, int *min_x, int *max_x, int *min_y, int *max_y)
{
    const TileSet *set = sp->set == 0 ? picture.sprite_tiles : picture.more_sprite_tiles[sp->set - 1];
    if (set == NULL || set->tiles == NULL) {
        return;
    }
    u32 tile_w = sp->wide != 0 ? sp->wide : (u32)((sp->large ? picture.sprite_large : picture.sprite_small) / 8);
    u32 tile_h = sp->high != 0 ? sp->high : (u32)((sp->large ? picture.sprite_large : picture.sprite_small) / 8);
    int pix_w = (int)(tile_w * 8);
    int pix_h = (int)(tile_h * 8);

    for (u32 ty = 0; ty < tile_h; ty++) {
        for (u32 tx = 0; tx < tile_w; tx++) {
            u32 tid = (u32)sp->tile + ty * 16u + tx;
            if (tid >= set->count) {
                continue;
            }
            const Tile *tile = &set->tiles[tid];
            for (int py = 0; py < 8; py++) {
                for (int px = 0; px < 8; px++) {
                    if (tile->dots[py][px] == 0) {
                        continue;
                    }
                    int lx = (int)(tx * 8u) + px;
                    int ly = (int)(ty * 8u) + py;
                    if (sp->hflip) lx = pix_w - 1 - lx;
                    if (sp->vflip) ly = pix_h - 1 - ly;
                    int sx = base_x + lx;
                    int sy = base_y + ly;
                    if (!*seen) {
                        *seen = true;
                        *min_x = *max_x = sx;
                        *min_y = *max_y = sy;
                    } else {
                        if (sx < *min_x) *min_x = sx;
                        if (sx > *max_x) *max_x = sx;
                        if (sy < *min_y) *min_y = sy;
                        if (sy > *max_y) *max_y = sy;
                    }
                }
            }
        }
    }
}

static void push_bounds_shadow(nshvc_shadow_caster *shadows, uint32_t *count,
                               int min_x, int max_x, int min_y, int max_y, float opacity, bool compact)
{
    float max_pic_x = (float)(SCREEN_WIDTH + view.margin * 2) + 24.0f;
    float max_pic_y = (float)(SCREEN_LINES + picture_rows_above() * 2) + 24.0f;
    float w = (float)(max_x - min_x + 1);
    float h = (float)(max_y - min_y + 1);
    float cx = pic_x(0.5f * (float)(min_x + max_x + 1));
    float foot_y = pic_y((float)(max_y + 1));
    if (cx < -24.0f || cx > max_pic_x || foot_y < -24.0f || foot_y > max_pic_y) {
        return;
    }
    float rx = compact ? ls_clampf(w * 0.45f, 3.0f, 8.5f) : ls_clampf(w * 0.5f, 4.5f, 44.0f);
    float ry = compact ? ls_clampf(rx * 0.48f, 2.0f, 4.5f) : ls_clampf(rx * 0.44f, 3.0f, 14.0f);
    h = compact ? ls_clampf(h, 8.0f, 20.0f) : ls_clampf(h, 10.0f, 80.0f);
    ls_push_shadow(shadows, count, cx, foot_y, rx, ry, h, opacity, 0);
}

static int world_party_member_of_tile(u32 tile)
{
    if (tile >= PARTY_TILES && tile < PARTY_EXTRA_TILES) {
        int m = (int)((tile - PARTY_TILES) / PARTY_MEMBER_TILES);
        return (m >= 0 && m < PARTY) ? m : -1;
    }
    if (tile >= PARTY_EXTRA_TILES && tile < PARTY_TILES + 128u) {
        u32 rel = tile - PARTY_EXTRA_TILES;
        u32 col = rel & 15u;
        if (col < (u32)(PARTY * 2)) {
            return (int)(col / 2u);
        }
    }
    return -1;
}

bool ls_battle_figure_bounds(u8 f, int *min_x, int *max_x, int *min_y, int *max_y)
{
    if (f >= FIGHTERS || picture.sprite_tiles == NULL || picture.sprite_tiles->tiles == NULL) {
        return false;
    }
    const BattleFigure *fig = &figures[f];
    if (!fig->present || fig->hiding != FIGURE_SEEN) {
        return false;
    }
    const Mover *mv = figure_mover(f);
    int bx = mv->x + fig->shift_x + field_slide_x;
    int by = mv->y + fig->shift_y + field_slide_y;
    bool seen = false;
    int lx0 = 0, lx1 = 0, ly0 = 0, ly1 = 0;
    for (unsigned s = 0; s < fig->sprite_count; s++) {
        Sprite part = fig->sprites[s];
        part.large = true;
        scan_sprite_opaque_bounds(&part, bx + part.x, by + part.y,
                                  &seen, &lx0, &lx1, &ly0, &ly1);
    }
    if (!seen) {
        return false;
    }
    if (min_x) *min_x = lx0;
    if (max_x) *max_x = lx1;
    if (min_y) *min_y = ly0;
    if (max_y) *max_y = ly1;
    return true;
}

enum {
    LS_OBJECT_PERSON_TYPE     = 4,
    LS_TIME_GATE_OPEN_KIND    = 0x57,
    LS_TIME_GATE_SPARKLE_KIND = 0x58,
    LS_TIME_GATE_ORB_KIND     = 0x97
};

/* Confirm this map carries a Time Gate portal (0x57) before treating 0x57/0x58/0x97 as Time Gate objects. */
static bool map_has_time_gate_portal(void)
{
    for (unsigned oi = 0; oi < object_count && oi < FIELD_OBJECTS; oi++) {
        const FieldObject *o = &field_objects[oi];
        if (o->type == LS_OBJECT_PERSON_TYPE && o->kind == LS_TIME_GATE_OPEN_KIND) {
            return true;
        }
    }
    return false;
}

static bool is_time_gate_object(const FieldObject *o)
{
    return o->type == LS_OBJECT_PERSON_TYPE &&
           (o->kind == LS_TIME_GATE_OPEN_KIND ||
            o->kind == LS_TIME_GATE_SPARKLE_KIND ||
            o->kind == LS_TIME_GATE_ORB_KIND);
}

/* Collects shadow casters for visible field party/NPCs, battle fighters, or grounded overworld party walkers. */
void ls_collect_actor_shadows(nshvc_shadow_caster *shadows, uint32_t *count, float opacity, bool world)
{
    if (opacity <= 0.001f || picture.sprite_tiles == NULL || picture.sprite_tiles->tiles == NULL) {
        return;
    }

    if (world) {
        /* Overworld: cast compact shadows ONLY for grounded party walkers (skip Epoch/Dactyl flight which
           already draws its own shadow sprites, skip Mode 7 tilted ground, skip place-name banners & props). */
        if (world_tilted_ground.on || game.travel.by != BY_FOOT) {
            return;
        }
        struct {
            bool seen;
            int min_x, max_x, min_y, max_y;
        } pbounds[PARTY];
        memset(pbounds, 0, sizeof pbounds);

        for (unsigned pass = 0; pass < 2; pass++) {
            const Sprite *arr = pass == 0 ? picture.sprites : picture.side_sprites;
            u32 n = pass == 0 ? SPRITES : picture.side_sprite_count;
            if (arr == NULL) {
                continue;
            }
            for (u32 i = 0; i < n; i++) {
                const Sprite *sp = &arr[i];
                if (!sp->shown) {
                    continue;
                }
                int m = world_party_member_of_tile(sp->tile);
                if (m < 0) {
                    continue;
                }
                scan_sprite_opaque_bounds(sp, sp->x, sp->y,
                                          &pbounds[m].seen, &pbounds[m].min_x, &pbounds[m].max_x,
                                          &pbounds[m].min_y, &pbounds[m].max_y);
            }
        }
        for (int m = 0; m < PARTY; m++) {
            if (pbounds[m].seen) {
                push_bounds_shadow(shadows, count,
                                   pbounds[m].min_x, pbounds[m].max_x,
                                   pbounds[m].min_y, pbounds[m].max_y, opacity, true);
            }
        }
        return;
    }

    if (ls_in_battle()) {
        for (unsigned n = 0; n < FIGHTERS; n++) {
            int min_x = 0, max_x = 0, min_y = 0, max_y = 0;
            if (ls_battle_figure_bounds((u8)n, &min_x, &max_x, &min_y, &max_y)) {
                /* Fade grounded silhouette shadow smoothly while a fighter leaps into mid-air
                   so airborne sprites do not project detached floating shadows. */
                float lift = (float)(-figures[n].shift_y);
                float ground_w = 1.0f - ls_clampf((lift - 3.0f) / 10.0f, 0.0f, 0.85f);
                if (ground_w > 0.05f) {
                    push_bounds_shadow(shadows, count, min_x, max_x, min_y, max_y,
                                       opacity * ground_w, false);
                }
            }
        }
        return;
    }

    struct {
        bool seen;
        int min_x, max_x, min_y, max_y;
    } bounds[FIELD_OBJECTS];
    memset(bounds, 0, sizeof bounds);

    const bool has_time_gate = map_has_time_gate_portal();

    for (unsigned i = 0; i < SPRITES; i++) {
        const Sprite *sp = &picture.sprites[i];
        if (!sp->shown) {
            continue;
        }
        if (sp->palette < FIELD_FIGURE_PALETTES || sp->palette >= FIELD_FIGURE_PALETTES + FIELD_OBJECTS) {
            continue;
        }
        unsigned obj = (unsigned)(sp->palette - FIELD_FIGURE_PALETTES);
        if (obj >= object_count) {
            continue;
        }
        const FieldObject *o = &field_objects[obj];
        if (o->out_of_play || o->drawing_state <= 0 || o->type == OBJECT_BARE || o->type == OBJECT_FREE) {
            continue;
        }
        /* Floating Time Gate orbs, portals, and opening sparkles are pure energy and never cast ground shadows. */
        if (has_time_gate && is_time_gate_object(o)) {
            continue;
        }
        scan_sprite_opaque_bounds(sp, sp->x, sp->y,
                                  &bounds[obj].seen, &bounds[obj].min_x, &bounds[obj].max_x,
                                  &bounds[obj].min_y, &bounds[obj].max_y);
    }

    for (unsigned obj = 0; obj < object_count && obj < FIELD_OBJECTS; obj++) {
        if (bounds[obj].seen) {
            push_bounds_shadow(shadows, count,
                               bounds[obj].min_x, bounds[obj].max_x,
                               bounds[obj].min_y, bounds[obj].max_y, opacity, false);
        }
    }
}

/* ---- Unlit UI Rect Collection ---- */

/* Collects screen-space rectangles of Chrono Trigger dialogue boxes, battle HUD windows, and overworld
   place-name banners so lighting, shadows, and particles never tint or draw over crisp UI text. */
void ls_collect_unlit_rects(nshvc_rect *rects, uint32_t *count, bool battle, bool world)
{
    if (world) {
        bool seen = false;
        int min_x = 0, max_x = 0, min_y = 0, max_y = 0;
        for (unsigned pass = 0; pass < 2; pass++) {
            const Sprite *arr = pass == 0 ? picture.sprites : picture.side_sprites;
            u32 n = pass == 0 ? SPRITES : picture.side_sprite_count;
            if (arr == NULL) {
                continue;
            }
            for (u32 i = 0; i < n; i++) {
                const Sprite *sp = &arr[i];
                if (!sp->shown || sp->tile < NAME_TILES || sp->tile >= 512u) {
                    continue;
                }
                int sz = sp->large ? picture.sprite_large : picture.sprite_small;
                int x0 = sp->x, y0 = sp->y, x1 = sp->x + sz, y1 = sp->y + sz;
                if (!seen) {
                    seen = true;
                    min_x = x0; max_x = x1; min_y = y0; max_y = y1;
                } else {
                    if (x0 < min_x) min_x = x0;
                    if (x1 > max_x) max_x = x1;
                    if (y0 < min_y) min_y = y0;
                    if (y1 > max_y) max_y = y1;
                }
            }
        }
        if (seen && *count < NSHVC_UNLIT_RECTS_MAX) {
            rects[(*count)++] = (nshvc_rect){
                .x0 = pic_x((float)(min_x - 2)),
                .y0 = pic_y((float)(min_y - 2)),
                .x1 = pic_x((float)(max_x + 2)),
                .y1 = pic_y((float)(max_y + 2))
            };
        }
        return;
    }
    if (!battle || battle_screen.stage != STAGE_WHOLE) {
        if (dialogue_is_open() && dialogue.open_lines > 0 && *count < NSHVC_UNLIT_RECTS_MAX) {
            enum { TOP_MIDDLE = 48, BOTTOM_MIDDLE = 171 };
            int mid = dialogue.place == DIALOGUE_BOTTOM ? BOTTOM_MIDDLE : TOP_MIDDLE;
            rects[(*count)++] = (nshvc_rect){
                .x0 = pic_x(0.0f),
                .y0 = pic_y((float)(mid - dialogue.open_lines)),
                .x1 = pic_x((float)SCREEN_WIDTH),
                .y1 = pic_y((float)(mid + dialogue.open_lines))
            };
        }
    }

    if (battle && battle_screen.stage == STAGE_WHOLE &&
        battle_screen.layout != LAYOUT_LEAVING && battle_screen.layout != LAYOUT_NO_WINDOWS) {
        WindowPlaces places = battle_window_places();
        bool moving = battle_screen.layout == LAYOUT_OPENING || battle_screen.layout == LAYOUT_CLOSING;
        int rows = moving ? battle_screen.windows_rows : WINDOW_LINES;
        int first = (WINDOW_LINES - rows) / 2;

        if (rows > 0 && *count < NSHVC_UNLIT_RECTS_MAX) {
            rects[(*count)++] = (nshvc_rect){
                .x0 = pic_x(0.0f),
                .y0 = pic_y((float)(places.windows + first)),
                .x1 = pic_x((float)SCREEN_WIDTH),
                .y1 = pic_y((float)(places.windows + first + rows))
            };
        }
        if (battle_screen.band_shown && !moving && *count < NSHVC_UNLIT_RECTS_MAX) {
            rects[(*count)++] = (nshvc_rect){
                .x0 = pic_x(0.0f),
                .y0 = pic_y((float)places.band),
                .x1 = pic_x((float)SCREEN_WIDTH),
                .y1 = pic_y((float)(places.band + BAND_WINDOW_LINES))
            };
        }
    }
}

/* ---- Conditional Scene States ([[states]]) Evaluation & Smooth Blending ---- */

static u16 state_place = 0xFFFF;
static float state_raw_w[LIGHT_STATES_MAX];
static double state_last_t = -1.0;

static float smoothstep01(float x)
{
    x = ls_clampf(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

static bool eval_state_triggers(const LightingScene *S, const LightingState *st,
                                float pic_w, float pic_h)
{
    if (!st->has_when_tile && !st->has_when_flag &&
        !st->has_when_scroll_x && !st->has_when_scroll_y) {
        return false;
    }

    if (st->has_when_tile) {
        bool found = false;
        if (ls_in_field() && st->tile_layer < 3) {
            const MapLayer *ml = &field_map.layers[st->tile_layer];
            if (st->tile_col >= 0 && st->tile_row >= 0) {
                unsigned c = (unsigned)st->tile_col;
                unsigned r = (unsigned)st->tile_row;
                if (c < ml->columns && c < MAP_SIDE && r < ml->rows && r < MAP_SIDE) {
                    found = (field_map.tiles[st->tile_layer][r][c] == st->tile_id);
                }
            } else {
                float pad = S->indoor ? 32.0f : 64.0f;
                for (unsigned r = st->tile_min_row; r < ml->rows && r < MAP_SIDE && !found; r++) {
                    for (unsigned c = 0; c < ml->columns && c < MAP_SIDE; c++) {
                        if (field_map.tiles[st->tile_layer][r][c] != st->tile_id) {
                            continue;
                        }
                        float lx = ls_layer_world_to_pic_x(st->tile_layer, (float)(c * 16 + 8));
                        float ly = ls_layer_world_to_pic_y(st->tile_layer, (float)(r * 16 + 8));
                        if (lx >= -pad && lx <= pic_w + pad && ly >= -pad && ly <= pic_h + pad) {
                            found = true;
                            break;
                        }
                    }
                }
            }
        }
        if (st->tile_absent) {
            found = !found;
        }
        if (!found) {
            return false;
        }
    }

    if (st->has_when_flag) {
        if (st->flag_addr >= STORY_BYTES) {
            return false;
        }
        u8 v = game.story[st->flag_addr] & st->flag_mask;
        bool ok;
        if (st->has_flag_equals) {
            ok = (v == (u8)(st->flag_equals & st->flag_mask));
        } else if (st->has_flag_min || st->has_flag_max) {
            ok = (!st->has_flag_min || v >= st->flag_min) &&
                 (!st->has_flag_max || v <= st->flag_max);
            if (st->flag_clear) {
                ok = !ok;
            }
        } else {
            ok = st->flag_clear ? (v == 0) : (v != 0);
        }
        if (!ok) {
            return false;
        }
    }

    if (st->has_when_scroll_x) {
        float sx;
        if (ls_in_field()) {
            sx = (float)MapLayerX(&field_map.layers[LAYER_1]);
        } else if (ls_in_world()) {
            sx = (float)world_map.layers[1].x;
        } else {
            return false;
        }
        if (sx < st->scroll_x_min || sx > st->scroll_x_max) {
            return false;
        }
    }

    if (st->has_when_scroll_y) {
        float sy;
        if (ls_in_field()) {
            sy = (float)MapLayerY(&field_map.layers[LAYER_1]);
        } else if (ls_in_world()) {
            sy = (float)world_map.layers[1].y;
        } else {
            return false;
        }
        if (sy < st->scroll_y_min || sy > st->scroll_y_max) {
            return false;
        }
    }

    return true;
}

void ls_update_scene_states(const LightingScene *S, float pic_w, float pic_h, double t,
                            int preview_mode, float smooth_w[LIGHT_STATES_MAX],
                            u32 *out_live_mask)
{
    bool place_changed = (S->place != state_place);
    double dt = (state_last_t >= 0.0 && t >= state_last_t) ? (t - state_last_t) : (1.0 / 60.0);
    if (dt > 0.25) dt = 0.25;
    state_last_t = t;
    if (place_changed) {
        state_place = S->place;
        memset(state_raw_w, 0, sizeof state_raw_w);
    }

    u32 live_mask = 0;

    for (int i = 0; i < S->state_count && i < LIGHT_STATES_MAX; i++) {
        const LightingState *st = &S->states[i];
        bool live_on = eval_state_triggers(S, st, pic_w, pic_h);
        if (live_on) {
            live_mask |= (1u << i);
        }

        bool want_on = live_on;
        bool instant = place_changed || st->transition <= 0.001f;
        if (preview_mode == LS_STATE_PREVIEW_BASE) {
            want_on = false;
            instant = true;
        } else if (preview_mode >= 0 && preview_mode < S->state_count) {
            want_on = (i == preview_mode);
            instant = true;
        }

        float target = want_on ? 1.0f : 0.0f;
        if (instant) {
            state_raw_w[i] = target;
        } else {
            float step = (float)(dt / (double)st->transition);
            if (state_raw_w[i] < target) {
                state_raw_w[i] = ls_clampf(state_raw_w[i] + step, 0.0f, target);
            } else if (state_raw_w[i] > target) {
                state_raw_w[i] = ls_clampf(state_raw_w[i] - step, target, 1.0f);
            }
        }
        smooth_w[i] = smoothstep01(state_raw_w[i]);
    }

    if (out_live_mask != NULL) {
        *out_live_mask = live_mask;
    }
}

float ls_eval_only_when_weight(const LightingScene *S, const char *cond,
                               const float smooth_w[LIGHT_STATES_MAX])
{
    if (cond == NULL || cond[0] == '\0') {
        return 1.0f;
    }
    bool neg = (cond[0] == '!');
    const char *id = neg ? (cond + 1) : cond;
    int idx = lighting_scene_find_state(S, id);
    if (idx < 0 || idx >= LIGHT_STATES_MAX) {
        return neg ? 1.0f : 0.0f;
    }
    float w = smooth_w[idx];
    return neg ? (1.0f - w) : w;
}

int ls_collect_time_gates(LiveTimeGate out[LS_TIME_GATES_MAX])
{
    if (!map_has_time_gate_portal()) {
        return 0;
    }

    float circle_px = pic_x((float)(field_effect.circle_x + field_slide_x));
    float circle_py = pic_y((float)(field_effect.circle_y + field_slide_y));
    float live_circle_r = (float)field_effect.radius;

    int count = 0;
    for (unsigned oi = 0; oi < object_count && oi < FIELD_OBJECTS; oi++) {
        const FieldObject *o = &field_objects[oi];
        if (o->type != LS_OBJECT_PERSON_TYPE || o->drawing_state <= 0 || o->in_picture == 0) {
            continue;
        }

        bool expanded = false;
        float wx = 0.0f, wy = 0.0f, px = 0.0f, py = 0.0f, rim_r = 0.0f;

        if (o->kind == LS_TIME_GATE_OPEN_KIND) {
            /* Open portal: require an active SHAPE_HOLE circle matching this gate so effects
               track cleanly down to 4px and vanish completely when FF 91 finishes closing it. */
            if (live_circle_r < 4.0f) {
                continue;
            }
            wx = (float)o->x / 16.0f - 1.0f;
            wy = (float)o->y / 16.0f + 8.0f;
            float gx = world_to_pic_x(wx);
            float gy = world_to_pic_y(wy);
            float dx = circle_px - gx;
            float dy = circle_py - gy;
            if (dx * dx + dy * dy > 32.0f * 32.0f) {
                continue;
            }
            wx += dx;
            wy += dy;
            px = circle_px;
            py = circle_py;
            rim_r = live_circle_r;
            expanded = true;
        } else if (o->kind == LS_TIME_GATE_ORB_KIND) {
            /* Resting 14x15 floating Time Gate orb (measured center offset: -0.5, -7.5). */
            wx = (float)o->x / 16.0f - 0.5f;
            wy = (float)o->y / 16.0f - 7.5f;
            px = world_to_pic_x(wx);
            py = world_to_pic_y(wy);
            rim_r = 7.5f;
            expanded = false;
        } else {
            continue;
        }

        /* Deduplicate co-located gate sprites; prefer expanded vortex if both overlap on a transition frame. */
        int dup = -1;
        for (int g = 0; g < count; g++) {
            float dx = out[g].wx - wx;
            float dy = out[g].wy - wy;
            if (dx * dx + dy * dy <= 24.0f * 24.0f) {
                dup = g;
                break;
            }
        }
        if (dup >= 0) {
            if (expanded && !out[dup].expanded) {
                out[dup] = (LiveTimeGate){
                    .expanded = expanded, .wx = wx, .wy = wy, .px = px, .py = py, .rim_r = rim_r
                };
            }
        } else if (count < LS_TIME_GATES_MAX) {
            out[count++] = (LiveTimeGate){
                .expanded = expanded, .wx = wx, .wy = wy, .px = px, .py = py, .rim_r = rim_r
            };
        }
    }
    return count;
}

void ls_collect_light_blockers(const LightingScene *S, const float smooth_w[LIGHT_STATES_MAX],
                               bool world, nshvc_light_blocker *out, uint32_t *out_count)
{
    if (S == NULL || out == NULL || out_count == NULL) {
        return;
    }
    uint32_t n = 0;
    for (int i = 0; i < S->blocker_count && n < NSHVC_BLOCKERS_MAX; i++) {
        const LightBlocker *bl = &S->blockers[i];
        float w = ls_eval_only_when_weight(S, bl->only_when, smooth_w);
        float op = bl->opacity * w;
        if (op <= 0.005f) {
            continue;
        }
        out[n++] = (nshvc_light_blocker){
            .x0 = ls_scene_world_to_pic_x(world, bl->x0),
            .y0 = ls_scene_world_to_pic_y(world, bl->y0),
            .x1 = ls_scene_world_to_pic_x(world, bl->x1),
            .y1 = ls_scene_world_to_pic_y(world, bl->y1),
            .opacity = ls_clampf(op, 0.0f, 1.0f),
            .softness = ls_clampf(bl->softness, 0.5f, 32.0f)
        };
    }
    *out_count = n;
}

bool ls_point_blocked_by_wall(const LightingScene *S, const float smooth_w[LIGHT_STATES_MAX],
                              float lx, float ly, float px, float py)
{
    if (S == NULL || S->blocker_count <= 0) {
        return false;
    }
    for (int i = 0; i < S->blocker_count; i++) {
        const LightBlocker *bl = &S->blockers[i];
        if (bl->opacity * ls_eval_only_when_weight(S, bl->only_when, smooth_w) <= 0.25f) {
            continue;
        }
        float sx = bl->x1 - bl->x0;
        float sy = bl->y1 - bl->y0;
        float slen2 = sx * sx + sy * sy;
        if (slen2 < 0.25f) {
            continue;
        }
        float side_l = (lx - bl->x0) * sy - (ly - bl->y0) * sx;
        float side_p = (px - bl->x0) * sy - (py - bl->y0) * sx;
        if (side_l * side_p >= 0.0f || fabsf(side_l) < 0.001f) {
            continue;
        }
        float u = side_l / (side_l - side_p);
        float hx = lx + (px - lx) * u;
        float hy = ly + (py - ly) * u;
        float v = ((hx - bl->x0) * sx + (hy - bl->y0) * sy) / slen2;
        if (v >= 0.0f && v <= 1.0f) {
            return true;
        }
    }
    return false;
}
