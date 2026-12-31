/*
 * picture_ground.c: the ground and the figures of picture.h, as triangles that are drawn at the window's resolution
 * (shaders/turned.shade). As picture_draw.c it changes nothing of the picture, and what it keeps is for the drawing
 * alone.
 */
#include <math.h>
#include <stdlib.h>

#include "video/picture.h"
#include "video/picture_lines.h"

enum { TILE_DOTS = 8, SHEET_TILES = 16, CORNERS_OF_TWO = 6 };

u32 picture_version(void)
{
    static u32 last;

    return ++last;
}

/* ---- the art as images ---- */

/* An image made of a set's tiles: the plane of a map, or without one the tiles as a sheet with one palette. */
typedef struct Made {
    const TileSet *tiles;
    const TileMap *map;
    u32 tiles_version, map_version, first_colour;
    u32 width, height;
    u32 last_used;
    nshvc_image image;
    nshvc_image coloured;               /* a plane in its colours, for when it is seen from afar (in_colours); 0 until it was */
    nshvc_draw_list colouring;
    u64 colours;                        /* a sum of those it has there; 0 with new dots */
} Made;

static Made *made;
static u32 made_count, uses;

/* The image for this art, `fresh` when its dots have to be put in: one that has them already, else the one of this size
   that was used longest ago and not in this picture, else a new one. */
static Made *made_for(const TileSet *tiles, const TileMap *map, u32 first_colour, u32 width, u32 height, bool *fresh)
{
    enum { PICTURES_KEPT = 4 };
    Made *old = NULL;

    *fresh = false;
    for (u32 i = 0; i < made_count; i++) {
        Made *m = &made[i];

        if (m->width != width || m->height != height) {
            continue;
        }
        if (m->tiles == tiles && m->map == map && m->first_colour == first_colour && m->tiles_version == tiles->version
            && m->map_version == (map != NULL ? map->version : 0)) {
            m->last_used = uses;
            return m;
        }
        if (uses - m->last_used >= PICTURES_KEPT && (old == NULL || m->last_used < old->last_used)) {
            old = m;
        }
    }
    if (old == NULL) {
        made = realloc(made, (made_count + 1) * sizeof *made);
        if (made == NULL) {
            abort();
        }
        old = &made[made_count++];
        *old = (Made){ .image = nshvc_image_create(width, height, NSHVC_IMAGE_INDEXED) };
    }
    *old = (Made){
        .tiles = tiles, .map = map, .first_colour = first_colour, .width = width, .height = height, .last_used = uses,
        .tiles_version = tiles->version, .map_version = map != NULL ? map->version : 0, .image = old->image,
        .coloured = old->coloured, .colouring = old->colouring
    };
    *fresh = true;
    return old;
}

static u8 *dots_room(size_t size)
{
    static u8 *room;
    static size_t had;

    if (size > had) {
        free(room);
        room = malloc(size);
        if (room == NULL) {
            abort();
        }
        had = size;
    }
    return room;
}

static void put_tile(u8 *to, u32 width, const Tile *tile, u32 first_colour, bool hflip, bool vflip)
{
    for (u32 row = 0; row < TILE_DOTS; row++) {
        const u8 *from = tile->dots[vflip ? TILE_DOTS - 1 - row : row];

        for (u32 column = 0; column < TILE_DOTS; column++) {
            u8 dot = from[hflip ? TILE_DOTS - 1 - column : column];

            to[row * width + column] = (u8)(dot != 0 ? dot + first_colour : 0);
        }
    }
}

static Made *plane_image(const TileSet *tiles, const TileMap *map)
{
    u32 width = map->width * (u32)TILE_DOTS, height = map->height * (u32)TILE_DOTS;
    bool fresh;
    Made *plane = made_for(tiles, map, 0, width, height, &fresh);

    if (fresh) {
        u8 *dots = dots_room((size_t)width * height);

        for (u32 y = 0; y < map->height; y++) {
            for (u32 x = 0; x < map->width; x++) {
                const Cell *cell = &map->cells[y * map->width + x];

                put_tile(&dots[(size_t)y * TILE_DOTS * width + x * TILE_DOTS], width, &tiles->tiles[cell->tile % tiles->count],
                         tiles->colours == 256 ? 0 : (u32)cell->palette * tiles->colours, cell->hflip, cell->vflip);
            }
        }
        nshvc_image_write(plane->image, dots);
    }
    return plane;
}

/* Two triangles between the corners upper left, upper right, lower left and lower right. */
static void put_quad(nshvc_vertex *to, const nshvc_vertex corner[4])
{
    static const u8 order[CORNERS_OF_TWO] = { 0, 1, 2, 2, 1, 3 };

    for (unsigned i = 0; i < CORNERS_OF_TWO; i++) {
        to[i] = corner[order[i]];
    }
}

/* A plane seen from afar has many of its dots under each pixel. To look each one's colour up again for every pixel of every
   picture is half the work of it, so there is a copy of the plane in its colours. The graphics chip draws it, and again
   only when the plane or a colour is another. */
static nshvc_image in_colours(Made *plane)
{
    enum { DOTS_MOST = 2048 * 2048, SIDE_MOST = 4096 };
    u64 colours = 1469598103934665603u;
    float width = (float)plane->width, height = (float)plane->height;
    const nshvc_vertex corner[4] = {
        { 0 }, { .x = width, .u = width }, { .y = height, .v = height }, { .x = width, .y = height, .u = width, .v = height }
    };
    nshvc_vertex corners[CORNERS_OF_TWO];

    if (plane->width > SIDE_MOST || plane->height > SIDE_MOST || (size_t)plane->width * plane->height > DOTS_MOST) {
        return plane->image;
    }
    for (u32 i = 0; i < COUNT(picture.colours); i++) {
        colours = (colours ^ picture.colours[i]) * 1099511628211u;
    }
    if (plane->coloured.id == 0) {
        plane->coloured = nshvc_image_create(plane->width, plane->height, NSHVC_IMAGE_RGBA);
        plane->colouring = nshvc_draw_list_create();
        nshvc_draw_samples(plane->colouring, 1);
    } else if (plane->colours == colours) {
        return plane->coloured;
    }
    put_quad(corners, corner);
    nshvc_draw_list_clear(plane->colouring, plane->width, plane->height);
    nshvc_draw_tris(plane->colouring, corners, CORNERS_OF_TWO, &(nshvc_material){ .image = plane->image });
    nshvc_draw_list_to_image(plane->colouring, plane->coloured);
    plane->colours = colours;
    return plane->coloured;
}

static const Made *sheet_image(const TileSet *tiles, u32 first_colour)
{
    u32 width = SHEET_TILES * TILE_DOTS, rows = (tiles->count + SHEET_TILES - 1) / SHEET_TILES;
    bool fresh;
    Made *sheet = made_for(tiles, NULL, first_colour, width, rows * TILE_DOTS, &fresh);

    if (fresh) {
        size_t size = (size_t)width * rows * TILE_DOTS;
        u8 *dots = dots_room(size);

        for (size_t i = 0; i < size; i++) {
            dots[i] = 0;
        }
        for (u32 i = 0; i < tiles->count; i++) {
            put_tile(&dots[(size_t)(i / SHEET_TILES) * TILE_DOTS * width + i % SHEET_TILES * TILE_DOTS], width,
                     &tiles->tiles[i], first_colour, false, false);
        }
        nshvc_image_write(sheet->image, dots);
    }
    return sheet;
}

/* ---- the drawing ---- */

static nshvc_shader turned;

/* Before the first picture: the graphics chip makes a shader ready the first time it is used, and a picture would wait for it. */
void picture_ground_start(void)
{
    turned = nshvc_shader_load("turned");
}

/* What turned.shade is told: what is past the edges, and the part of the image that is the art. */
static nshvc_material material_of(const Made *art, GroundOutside outside, float x, float y, float width, float height)
{
    return (nshvc_material){
        .image = art->image, .shader = turned, .inputs = { (float)outside, x, y, width, height }
    };
}

/* One end of an edge. Where the next column is twice as far on, the ground is twice as far away: with that as the depth
   a ground in depth is right between the edges too, and not only on them. */
static nshvc_vertex ground_corner(const GroundEdge *edge, int row, float column, float back_x, float back_y)
{
    const float behind = 0.5f;          /* the figures, at depth 0: no rounding brings the ground before one of them */
    float away = hypotf(edge->across_x, edge->across_y);

    return (nshvc_vertex){
        .x = column + (float)view.margin, .y = (float)(row + picture_rows_above()), .z = behind,
        .w = away > 0.0f ? away : 1.0f,
        .u = edge->x + edge->across_x * column - back_x, .v = edge->y + edge->across_y * column - back_y
    };
}

/* How many parts a row is drawn in. Where its two edges run in different directions, as in a ripple, two triangles bend
   the ground along the line between them, a quarter of what the edges part over their length: in so many parts it is not
   seen. */
static int parts_of(const GroundEdge *upper, const GroundEdge *lower, int columns)
{
    enum { PARTS_MOST = 256 };
    const float seen = 1.0f / 8;        /* of the plane's dots */
    float far = fmaxf(hypotf(upper->across_x, upper->across_y), hypotf(lower->across_x, lower->across_y));
    float turned = fabsf(upper->across_x * lower->across_y - upper->across_y * lower->across_x);
    float parts = far > 0.0f ? ceilf(turned / far * (float)columns / (4 * seen)) : 1.0f;

    return parts < 1.0f ? 1 : parts > PARTS_MOST ? PARTS_MOST : (int)parts;
}

static void draw_ground(nshvc_draw_list list)
{
    static nshvc_vertex *corners;
    static int room;
    const Ground *ground = &picture.ground;
    const GroundEdge *edges = ground_edges + MARGIN_ROWS_MOST;
    int first = -picture_rows_above(), end = SCREEN_LINES + picture_rows_below(), count = 0;
    int quads = 0, left = -view.margin, right = SCREEN_WIDTH + view.margin;
    const float afar = 3.0f;            /* dots of the plane to one of the screen's */
    Made *plane = plane_image(ground->tiles, ground->map);
    float width = (float)plane->width, height = (float)plane->height;
    float back_x = 0.0f, back_y = 0.0f, away = 0.0f;
    nshvc_material material = material_of(plane, (GroundOutside)ground->outside, 0.0f, 0.0f, width, height);

    first = ground->first > first ? ground->first : first;
    end = ground->end < end ? ground->end : end;
    if (first >= end) {
        return;
    }
    for (int row = first; row < end; row++) {
        quads += parts_of(&edges[row], &edges[row + 1], right - left);
        away = fmaxf(away, hypotf(edges[row].across_x, edges[row].across_y));
    }
    if (room < quads) {
        room = quads;
        corners = realloc(corners, (size_t)room * CORNERS_OF_TWO * sizeof *corners);
        if (corners == NULL) {
            abort();
        }
    }
    if (away >= afar) {
        material.image = in_colours(plane);
        material.inputs[5] = material.image.id != plane->image.id;
    }
    if (ground->outside == GROUND_REPEATS) {    /* small numbers have the finest fractions */
        back_x = width * floorf(edges[end].x / width);
        back_y = height * floorf(edges[end].y / height);
    }
    for (int row = first; row < end; row++) {
        const GroundEdge *upper = &edges[row], *lower = &edges[row + 1];
        int parts = parts_of(upper, lower, right - left);

        for (int part = 0; part < parts; part++) {
            float from = (float)left + (float)((right - left) * part) / (float)parts;
            float to = (float)left + (float)((right - left) * (part + 1)) / (float)parts;
            const nshvc_vertex corner[4] = {
                ground_corner(upper, row, from, back_x, back_y), ground_corner(upper, row, to, back_x, back_y),
                ground_corner(lower, row + 1, from, back_x, back_y), ground_corner(lower, row + 1, to, back_x, back_y)
            };

            put_quad(&corners[count], corner);
            count += CORNERS_OF_TWO;
        }
    }
    nshvc_draw_tris(list, corners, (u32)count, &material);
}

static void draw_figure(nshvc_draw_list list, const Figure *figure)
{
    const Made *sheet = sheet_image(figure->tiles, figure->first_colour);
    float x = (float)(figure->tile % SHEET_TILES * TILE_DOTS), y = (float)(figure->tile / SHEET_TILES * TILE_DOTS);
    float width = (float)(figure->wide * TILE_DOTS), height = (float)(figure->high * TILE_DOTS);
    nshvc_material material = material_of(sheet, GROUND_ENDS, x, y, width, height);
    nshvc_vertex corner[4], corners[CORNERS_OF_TWO];

    for (unsigned i = 0; i < 4; i++) {
        corner[i] = (nshvc_vertex){
            .x = figure->corner[i].x + (float)view.margin, .y = figure->corner[i].y + (float)picture_rows_above(),
            .u = i & 1 ? width : 0.0f, .v = i & 2 ? height : 0.0f
        };
    }
    put_quad(corners, corner);
    nshvc_draw_tris(list, corners, CORNERS_OF_TWO, &material);
}

nshvc_draw_list picture_turned(unsigned layer)
{
    static nshvc_draw_list lists[LAYERS];
    bool ground = picture.ground.on && picture.ground.layer == layer, any = ground;

    if (layer == LAYER_1) {
        uses++;                         /* a picture begins */
    }
    for (u32 i = 0; i < picture.figure_count; i++) {
        any = any || picture.figures[i].layer == layer;
    }
    if (!any) {
        return (nshvc_draw_list){ 0 };
    }
    if (lists[layer].id == 0) {
        lists[layer] = nshvc_draw_list_create();
    }
    nshvc_draw_list_clear(lists[layer], (u32)(SCREEN_WIDTH + 2 * view.margin), (u32)(SCREEN_LINES + 2 * view.margin_rows));
    if (ground) {
        draw_ground(lists[layer]);
    }
    for (u32 i = 0; i < picture.figure_count; i++) {
        if (picture.figures[i].layer == layer) {
            draw_figure(lists[layer], &picture.figures[i]);
        }
    }
    return lists[layer];
}
