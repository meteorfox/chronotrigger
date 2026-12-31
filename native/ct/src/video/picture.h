/*
 * picture.h: the picture. The part of the game that has the screen says what is
 * on it: which tile sets and maps the layers show, their scrolls, the sprites,
 * the colours, the windows, the colour mathematics, and what changes from line to line.
 * picture_send() gives the tiles and maps to the engine at the end of each update, picture_draw() the rest once a
 * picture.
 *
 * It all stays as it was set until it is changed or picture_reset().
 *
 * Columns: 0 to 255 are the game's own screen, in the middle of the picture. A wide window has columns on both sides of
 * it (view.h), black unless `picture.wide` says that this screen has something to show there, or `picture.side_ground`
 * gives them a ground. Layers, sprites and
 * windows all count from the same column 0, so whoever shows a wide picture sees to it that they hold what belongs
 * there.
 *
 * Above and below the screen a narrow window has rows (view.h), black unless `picture.tall` or `picture.side_ground`
 * says otherwise. They go on from the screen's first and last line: what changes from line to line is there as on that
 * line, unless picture_lines_tall gives them values of their own.
 *
 * Rows: scrolls and the sprites' places are given just as the game has them. Row 0 of the screen shows a layer's row
 * scroll_y + 1, which the engine sees to for every layer and for Mode 7's plane; a sprite's y is the row its top is in.
 * Nobody adds or takes away a row for it.
 *
 * Tile sets and maps are the game's own arrays. A routine writes to them and
 * says what it changed; the engine's copy follows at the end of the update. Each
 * part of the game has its own, named for what they hold (<area>/<area>_video.h):
 * there is no shared video memory and no address in it.
 */
#ifndef CT_PICTURE_H
#define CT_PICTURE_H

#include "nshvc/nshvc.h"
#include "system/types.h"
#include "video/view.h"

enum { SCREEN_WIDTH = 256, SCREEN_LINES = 224, SCREEN_COLUMNS = 32 };

/* ---- tiles ---- */

/* A tile: 8 rows of 8 dots, each dot the number of a colour in its palette, 0 see-through. */
typedef struct Tile { u8 dots[8][8]; } Tile;

/* A set's tiles go to the engine by rows of TILES_SENT, as its picture of them has them: each row is a copy there. */
enum { TILES_SENT = 16, TILE_ROWS = 4096 };

/* A set of tiles of 4, 16 or 256 colours. Declare with TILES; the arrays are made at the first use, in an update. */
typedef struct TileSet {
    u16 colours;
    u32 count;
    Tile *tiles;
    nshvc_tiles handle;
    u64 changed[TILE_ROWS / 64];   /* a bit for each row of tiles to send */
    u32 version;                   /* another number after every change, for what is made of the tiles */
} TileSet;
#define TILES(colours_, count_) { .colours = (colours_), .count = (count_) }

Tile *tile_at(TileSet *set, u32 tile);  /* a tile, to read or to change; then tiles_changed */
void tiles_changed(TileSet *set, u32 first, u32 count);
void tiles_write(TileSet *set, u32 first, const Tile *tiles, u32 count);    /* count tiles copied in */
void tiles_clear(TileSet *set, u32 first, u32 count);

/* ---- maps ---- */

/* One cell: tile, palette, priority, hflip, vflip. */
typedef nshvc_map_entry Cell;

typedef struct TileMap {
    u16 width, height;                  /* in tiles */
    Cell *cells;                        /* row by row */
    nshvc_map handle;
    u16 changed_from, changed_to;       /* rows to send; none when equal */
    u32 version;                        /* as a tile set's */
} TileMap;
#define MAP(width_, height_) { .width = (width_), .height = (height_) }

Cell *map_at(TileMap *map, u32 x, u32 y);       /* x and y go round at the map's size; then map_changed */
void map_changed(TileMap *map, u32 y, u32 rows);
void map_put(TileMap *map, u32 x, u32 y, Cell cell);
void map_fill(TileMap *map, u32 x, u32 y, u32 width, u32 height, Cell cell);

/* ---- sprites ---- */

typedef struct Sprite {
    s16 x, y;                           /* top left on the screen; out of it is not shown */
    u16 tile;                           /* in picture.sprite_tiles; a large one: 16 tiles a row, in its block of 256 */
    u8 palette;                         /* 0 to 7, or up to SPRITE_PALETTES - 1 (picture.more_colours) */
    u8 priority;                        /* 0 to 3 */
    bool hflip, vflip;
    bool large;                         /* picture.sprite_large dots square, else sprite_small */
    bool shown;
    u8 wide, high;                      /* its size in tiles, any; 0: by `large` */
    u8 set;                             /* 0: picture.sprite_tiles; else picture.more_sprite_tiles[set - 1] */
    u8 x_part, y_part;                  /* 256ths of a dot more to the right and down */
} Sprite;

/* None of these is a number of the console's: nothing has to be left out or to take turns. */
enum { SPRITES = 1024, SPRITE_PALETTES = 256, SPRITE_SETS_MORE = 15 };

/* ---- what is turned, tilted or scaled ----
 *
 * It is drawn at the window's own resolution, from the whole art and from places in fractions.
 *
 * The ground: a plane of tiles seen from anywhere. For each row's upper edge it is said which of the plane's dots is at
 * the left edge of the screen's column 0 and how far on the next column is; between two edges the picture goes
 * on evenly, so there are no steps from row to row. A ground in depth, a picture that turns, a ripple: all are this.
 *
 *     GroundEdge *edge = picture_ground(&world_plane_tiles, &world_plane_map, first, end);
 *     for (int row = first; row <= end; row++) edge[row] = ...;      one more than there are rows: the last one's foot
 *
 * It is layer 1 on those rows, over sprites of priority 0 and under the others, as the plane of mode 7 is, and takes
 * part in windows, mathematics and `main` and `sub` as layer 1 does. Those rows are in mode 3: layer 2 can be there
 * too, layers 3 and 4 can not. Layer 1 has no tiles of its own then, on any row; another layer can be the ground's
 * instead (picture.ground.layer: 2 lies under all sprites).
 */
typedef struct GroundEdge {
    float x, y;                         /* the plane's dot at the left edge of column 0, on this edge */
    float across_x, across_y;           /* from one column to the next */
} GroundEdge;

/* What is past the plane's edges: it comes round, nothing, tile 0. */
typedef enum { GROUND_REPEATS, GROUND_ENDS, GROUND_TILE_0 } GroundOutside;

typedef struct Ground {
    bool on;
    TileSet *tiles;                     /* 4, 16 or 256 colours */
    TileMap *map;                       /* of any size, up to 1024 cells a side */
    u8 layer;                           /* LAYER_1 or LAYER_2 */
    u8 outside;                         /* GroundOutside */
    s16 first, end;                     /* the rows it is on; may go past those that are seen */
    bool keeps_mode;                    /* those rows stay in the picture's mode, with its layers 3 and 4: for a ground that
                                           has a screen, main or sub, to itself but for what lies under it in that mode */
} Ground;

/* A figure that is scaled or turned: a block of a set's tiles, 16 of them a row, laid between four corners. The
   figures are part of a layer, over its ground if that has one, the later over the earlier. A layer that has figures
   has no tiles of its own. Sprites lie over or under them as over the layer (see above). */
typedef struct Figure {
    const TileSet *tiles;
    u16 tile;                           /* the block's first */
    u8 wide, high;                      /* its size in tiles */
    u8 first_colour;                    /* of its palette in picture.colours: 128 + 16 * p for the sprites' palette p */
    u8 layer;                           /* LAYER_1 or LAYER_2 */
    struct { float x, y; } corner[4];   /* on the screen: the art's upper left, upper right, lower left and lower right */
} Figure;

/* ---- the whole ---- */

enum { LAYER_1, LAYER_2, LAYER_3, LAYER_4, LAYER_SPRITES, LAYER_BACKDROP, LAYERS = 4 };
/* sets of layers, as the screen's settings in the game's tables have them */
enum { SHOW_1 = 1, SHOW_2 = 2, SHOW_3 = 4, SHOW_4 = 8, SHOW_SPRITES = 16, SHOW_BACKDROP = 32 };

typedef struct Layer {
    TileSet *tiles;                     /* NULL: the layer is empty */
    TileMap *map;
    u16 first_tile;                     /* added to every cell's tile: where in the set this layer's tiles start */
    bool big_tiles;                     /* 16 by 16 */
    s16 scroll_x, scroll_y;
    u8 scroll_x_part, scroll_y_part;    /* 256ths of a dot more */
    u8 mosaic;                          /* blocks of so many dots, 0 or 1 for none */
    bool by_column;                     /* mode 2, layers 1 and 2: each column of 8 dots has its own scroll down */
    s16 column_scroll_y[SCREEN_COLUMNS];    /* in place of scroll_y, from the screen's second column on */
    s16 (*side_scroll_y)(int column);   /* the same for the columns before those, -1 the screen's first, and for those
                                           after them; NULL: scroll_y */
} Layer;

/* The turned layer. It is layer 1 on every line in mode 7, be that the picture's mode or the line's own
   (NSHVC_LINE_MODE); on the others layer 1 is what layer[LAYER_1] says, nothing when that has no tiles. */
typedef struct Mode7 {
    TileSet *tiles;                     /* 256 tiles of 256 colours */
    TileMap *map;                       /* 128 by 128, or a larger square whose side is a power of two */
    s16 a, b, c, d;                     /* the matrix, 8.8 */
    s16 centre_x, centre_y, scroll_x, scroll_y;
    u8 scroll_x_part, scroll_y_part;    /* 256ths of a dot more */
    u8 outside;                         /* 0 repeats, 1 see-through, 2 tile 0 */
    bool flip_x, flip_y;
    bool two_priorities;                /* the plane is layer 2 as well: there, bit 7 of a dot is its priority and not part of
                                           its colour, so that parts of it lie over sprites or under them */
} Mode7;

typedef enum { REGION_NEVER, REGION_OUTSIDE, REGION_INSIDE, REGION_ALWAYS } ColourRegion;

enum { SIDE_GROUND_CELLS = 4, SIDE_GROUND_FIRST = 7, SIDE_GROUND_END = 215 };
enum { SIDE_PICTURE_COLUMNS = 64, SIDE_PICTURE_ROWS = 40, SIDE_PICTURE_ABOVE = 4 };

/* The columns and rows from the first to the last that are shown, all four of them included. */
typedef struct PictureCut { s16 left, right, top, foot; } PictureCut;

enum { WINDOW_HAS_COLUMNS, WINDOW_HAS_EDGES, WINDOW_HAS_ROWS };

typedef struct Picture {
    u8 brightness;                      /* 0 to 15 */
    bool off;                           /* the screen is black */

    bool cut_on;                        /* all outside `cut` is black, whatever layers, lines and windows say: a place that
                                           is smaller than the picture */
    PictureCut cut;

    bool wide;                          /* the columns beside the game's own screen are shown too */
    bool tall;                          /* and the rows above and below it */
    bool at_foot;                       /* all those rows are above it: for a picture that is cut off at its foot */
    bool at_head;                       /* or below it: something hangs in from above, and there is no more of it */
    s16 head_rows;                      /* at_head: but for so many, as far as there are any */
    /* The middle of the lines from lowered_first up to lowered_end is seen so many lines further down, as the windows of
       a battle at the foot of a tall picture. Where it was, and beside it, is what those lines have at their sides. The
       sprites are not moved. 0: everything is in its place. */
    s16 lowered_first, lowered_end, lowered_by;

    /* A screen that is not wide can have a pattern at its sides in place of black: cells of layer 2's tiles, over and
       over, on the lines from SIDE_GROUND_FIRST up to SIDE_GROUND_END, with those lines' mathematics, or what
       picture_lines_beside has for the sides. */
    bool side_ground_on;
    Cell side_ground[SIDE_GROUND_CELLS][SIDE_GROUND_CELLS];     /* rows of columns; the first at column 0 */
    s16 side_ground_line;               /* and at this line of the screen */
    /* Or in place of the pattern a picture that is there once, in cells of layer 2's tiles too: SIDE_PICTURE_ROWS rows
       of SIDE_PICTURE_COLUMNS, an array of whoever shows it. Its first row is SIDE_PICTURE_ABOVE rows above layer 2's
       own first one, and its columns are the layer's: those left of the screen are the last ones. NULL: none. */
    const Cell *side_picture;

    u8 mode;                            /* 0 to 7 */
    bool layer_3_front;                 /* mode 1: layer 3's cells of priority 1 lie over everything */
    Layer layer[LAYERS];
    Mode7 mode7;
    Ground ground;
    const Figure *figures;              /* an array of whoever shows them */
    u32 figure_count;
    u8 main, sub;                       /* SHOW_ bits */

    u16 colours[256];                   /* 15-bit, red lowest; 0 the backdrop, 128 up the sprites' */

    u16 more_colours[(SPRITE_PALETTES - 8) * 16];   /* the sprites' palettes from 8 on */

    TileSet *sprite_tiles;              /* tiles of 16 colours, as many as there have to be */
    TileSet *more_sprite_tiles[SPRITE_SETS_MORE];
    u8 sprite_small, sprite_large;      /* dots */
    Sprite sprites[SPRITES];            /* the first in front */
    const Sprite *side_sprites;         /* more of them for the sides of a wide picture, behind those: an array of
                                           whoever shows them */
    u32 side_sprite_count;

    nshvc_window window[2];             /* first and last column inside; left past right: empty. In a wide picture a
                                           window over all of it goes from PICTURE_LEFT to PICTURE_RIGHT */
    u8 window_use[6];                   /* by LAYER_: NSHVC_WIN bits; [LAYER_BACKDROP] is the colour window's */
    u8 window_main, window_sub;         /* SHOW_ bits: layers the windows cut out of each screen */

    bool math_subtract, math_half;
    bool math_with_sub;                 /* with the other screen's dot; else with the fixed colour */
    u8 math_layers;                     /* SHOW_ bits */
    ColourRegion math_black, math_off;  /* where the main screen is black, and where no mathematics is done */
    u16 fixed_colour;                   /* 15-bit */
    u8 window_has_edges[2];             /* WINDOW_HAS_...: picture_window_edges, picture_window_rows */
} Picture;

extern Picture picture;

/* Columns past any picture's edges. */
enum { PICTURE_LEFT = -0x4000, PICTURE_RIGHT = 0x4000 };

/* The first and the last column that are seen, and the first and the last row. */
static inline int picture_first_column(void) { return picture.wide ? -view.margin : 0; }
static inline int picture_last_column(void) { return SCREEN_WIDTH - 1 + (picture.wide ? view.margin : 0); }
static inline int picture_rows_above(void)
{
    int all = 2 * view.margin_rows;

    if (picture.at_head) {
        return picture.head_rows < all ? picture.head_rows : all;
    }
    return picture.at_foot ? all : view.margin_rows;
}
static inline int picture_rows_below(void) { return 2 * view.margin_rows - picture_rows_above(); }
static inline int picture_first_line(void) { return picture.tall ? -picture_rows_above() : 0; }
static inline int picture_last_line(void) { return SCREEN_LINES - 1 + (picture.tall ? picture_rows_below() : 0); }

/* The ground from row `first` up to `end`: its edges, numbered as the rows, from LINES_FIRST to LINES_LAST + 1. Whoever
   calls it gives those from first to end. */
GroundEdge *picture_ground(TileSet *tiles, TileMap *map, int first, int end);
void picture_ground_off(void);

/* A figure whose middle is at x and y, so many times its size, turned clockwise by so many radians. It is made only:
   the array that picture.figures points to is the caller's. */
Figure picture_figure(const TileSet *tiles, unsigned tile, unsigned wide, unsigned high, unsigned palette, float x, float y,
                      float size, float turn);
void figure_flip(Figure *figure, bool across, bool down);

void picture_ground_start(void);        /* once, as the game starts */
void picture_reset(void);               /* everything as at power on: off, no layers, no lines */
void picture_send(void);                /* at the end of an update: what has changed of the shown tiles and maps */
void picture_came_back(void);           /* after a quick save took the place of the state: all is sent anew */
void picture_draw(void);                /* once a picture, by the loop; changes nothing of it */
void picture_black_off(void);           /* in its place, when something else is drawn: nothing of it lies over that */

/* ---- what changes from line to line ----
 *
 * The values of one field for each of the screen's lines; while a field has
 * lines they stand in place of the field above. The game's own per-line tables
 * are written straight into them, a value a line.
 *
 *     s32 *scroll = picture_lines(NSHVC_LINE_SCROLL_Y + LAYER_2);
 *     for (unsigned line = 0; line < SCREEN_LINES; line++) scroll[line] = ...;
 *
 * Fields that are sets in the picture (main, sub, the windows' use, the mathematics) are one field a layer in the
 * engine: picture_line_set gives such a set for one line.
 */
s32 *picture_lines(nshvc_line_field field);     /* SCREEN_LINES values; begins with the picture's present one */
void picture_lines_off(nshvc_line_field field);

/* The same with values for the rows above and below the screen, from LINES_FIRST to LINES_LAST: whoever calls it gives
   them, at the least from picture_first_line to picture_last_line. Until then they are those of the first and the last
   line. */
enum { MARGIN_ROWS_MOST = 2048, LINES_FIRST = -MARGIN_ROWS_MOST, LINES_LAST = SCREEN_LINES - 1 + MARGIN_ROWS_MOST };
s32 *picture_lines_tall(nshvc_line_field field);
void picture_lines_off_all(void);

/* In a picture with `wide`, or with a pattern at its sides, a line can be one thing in the middle and another at its
   sides, as where a window of text lies over a map. The middle goes from MIDDLE_LEFT to MIDDLE_RIGHT, which is what the
   original showed, so there are sides in a picture of any shape; or, until picture_lines_off_all, from the first to the
   last column that picture_middle names. The field's values there are these. Without them a line is the same from edge to
   edge. */
enum { MIDDLE_LEFT = 8, MIDDLE_RIGHT = SCREEN_WIDTH - 9 };
void picture_middle(int left, int right);
s32 *picture_lines_beside(nshvc_line_field field);  /* from LINES_FIRST to LINES_LAST; begins with picture_lines's */

/* Parts that glide while the rest stands: on the lines from first_line up to end_line and the dots from first_dot up to
   end_dot of the screen the layers named (SHOW_1, SHOW_2) have this scroll, across or down, in place of their own. The later
   lie over the earlier. They stay until picture_shifts_off. */
void picture_shift_lines(int first_line, int end_line, u8 layers, int first_dot, int end_dot, bool across, s16 scroll);
void picture_shifts_off(void);

/* A window with slanting or round edges, drawn in the window's own dots and not in steps of the screen's columns: how far
   it reaches on each row's upper edge, in columns and their fractions (0 the left side of column 0, 256 the right side of
   the last one). Between two edges it goes on evenly. Numbered as the rows, from LINES_FIRST to LINES_LAST + 1, and whoever
   calls it gives them all; left not under right: nothing there. They stand in place of picture.window[window] and of its
   lines until picture_window_edges_off. */
typedef struct WindowEdge { float left, right; } WindowEdge;
WindowEdge *picture_window_edges(unsigned window);
/* The same with a row's upper and lower edge apart, for shapes that begin or end flat, as a band or a square: LINES_FIRST to
   LINES_LAST. */
typedef struct WindowRow { WindowEdge upper, lower; } WindowRow;
WindowRow *picture_window_rows(unsigned window);
void picture_window_edges_off(unsigned window);     /* of either kind */

typedef enum { LINE_SET_MAIN, LINE_SET_SUB, LINE_SET_WINDOW_MAIN, LINE_SET_WINDOW_SUB } LineSet;
void picture_line_set(LineSet set, unsigned line, u8 layers);
void picture_line_set_tall(LineSet set, int line, u8 layers);   /* the same for a row of a tall picture, any of them */
void picture_line_set_beside(LineSet set, int line, u8 layers);
void picture_line_sets_off(LineSet set);

#endif
