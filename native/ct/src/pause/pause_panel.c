/*
 * pause_panel.c: the pause screen's windows over the picture (pause_panel.h). They are laid out as the settings of
 * the game's menu are, on the game's own screen of 256 by 224 dots, and drawn there anew each time (pause_art.h).
 * When that has changed, or the window has, it is made as large as the picture is shown, a dot as large as the
 * picture's, and laid over it. The picture itself stays as it is.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "data/own_files.h"
#include "lighting/lighting.h"
#include "movie/movie.h"
#include "pause/pause_art.h"
#include "pause/pause_panel.h"
#include "pause/pause_saved.h"
#include "scene/scene.h"
#include "system/language.h"
#include "system/quick_save.h"
#include "system/settings.h"

/* ---- the texts ---- */

typedef struct Words { const char *english, *japanese; } Words;

static const char *in_words(const Words *of)
{
    return VER(of->english, of->japanese);
}

/* What stands in a list, and what the line at the foot says about it. */
typedef struct ItemWords { Words label, says; } ItemWords;

/* What an action does as the game is delivered. The settings of the game can give its work to another button. */
static const ItemWords item_words[ITEMS] = {
    [ACTION_UP] = { { "Up", "うえ" }, { "Move up", "うえへ" } },
    [ACTION_DOWN] = { { "Down", "した" }, { "Move down", "したへ" } },
    [ACTION_LEFT] = { { "Left", "ひだり" }, { "Move left", "ひだりへ" } },
    [ACTION_RIGHT] = { { "Right", "みぎ" }, { "Move right", "みぎへ" } },
    [ACTION_CONFIRM] = { { "Confirm", "けってい" }, { "Choose, talk, open", "きめる、はなす" } },
    [ACTION_CANCEL] = { { "Cancel", "キャンセル" }, { "Go back, hold to dash", "もどる、ダッシュ" } },
    [ACTION_MENU] = { { "Menu", "メニュー" }, { "Open the menu", "メニューをひらく" } },
    [ACTION_EXCHANGE] = { { "Party", "いれかえ" }, { "Who goes along, warp", "なかま、ワープ" } },
    [ACTION_PREVIOUS] = { { "Back", "まえ" }, { "Page back, flee", "まえのページ、にげる" } },
    [ACTION_NEXT] = { { "Next", "つぎ" }, { "Next page, flee", "つぎのページ、にげる" } },
    [ACTION_MAP] = { { "Map", "マップ" }, { "Map of the world", "ワールドマップ" } },
    [ACTION_PAUSE] = { { "Pause", "ポーズ" }, { "This screen", "このがめん" } },
    [ITEM_DEFAULTS] = { { "Defaults", "もとにもどす" }, { "All controls as they were", "そうさをはじめのものにします" } },
    [ITEM_RESUME] = { { "Resume", "つづける" }, { "Back to the game", "ゲームにもどります" } },
    [ITEM_SAVE] = { { "Quick Save", "クイックセーブ" }, { "Save right here", "このばでセーブします" } },
    [ITEM_LOAD] = { { "Quick Load", "クイックロード" }, { "Go on from the quick save", "クイックセーブからつづけます" } },
    [ITEM_WINDOW] = { { "Screen", "がめん" }, { "Screen", "がめん" } },
    [ITEM_LANGUAGE] = { { "Language", "ことば" }, { "Language", "ことば" } },
    [ITEM_FILTER] = { { "Filter", "フィルター" }, { "Filter", "フィルター" } },
    [ITEM_LIGHTING] = { { "Lighting", "ライト" }, { "2D Lighting", "2Dライト" } },
    [ITEM_PARTICLES] = { { "Particles", "パーティクル" }, { "2D Particles", "2Dパーティクル" } },
    [ITEM_DEV_OPTIONS] = { { "Dev Tools", "デバッグ" }, { "Dev Sliders (F9)", "ライトちょうせい (F9)" } },
    [ITEM_CINEMATIC] = { { "Cinematics", "ムービー" }, { "Cinematics", "ムービー" } },
    [ITEM_FILES] = { { "Add Files", "ついか" }, { "Movies, or Restored", "ムービーなどをくわえます" } },
    [ITEM_TITLE] = { { "To Title", "タイトルへ" }, { "Unsaved progress is lost", "セーブしていないぶんはきえます" } },
    [ITEM_QUIT] = { { "Quit Game", "ゲームをやめる" }, { "Unsaved progress is lost", "セーブしていないぶんはきえます" } }
};
static const Words words[PAUSE_WORDS] = {
    [SAYS_NO_QUICK_SAVE] = { "No quick save yet", "クイックセーブがありません" },
    [SAYS_OTHER_VERSION] = { "Saved by another version", "べつのバージョンのセーブです" },
    [SAYS_NOT_WRITTEN] = { "Could not be saved", "セーブできませんでした" },
    [SAYS_NOT_LOADED] = { "Could not be loaded", "ロードできませんでした" },
    [SAYS_NEXT_START] = { "Asked at the next start", "つぎにはじめるときにききます" }
};
static const Words text_press = { "Press a key or button", "キーかボタンをおしてください" };
static const Words text_press_button = { "Press a button", "ボタンをおしてください" };
static const Words text_really = { "Really?", "ほんとうに?" };
static const Words text_once_more = { "Choose it again to quit", "もういちどえらぶとやめます" };

/* A language is called what it calls itself. */
static const char *const language_names[LANGUAGES] = {
    [LANGUAGE_ENGLISH] = "English", [LANGUAGE_JAPANESE] = "にほんご", [LANGUAGE_RESTORED] = "Restored"
};

/* What a setting stands at, for the line at the foot; what is none has nothing there. */
static const char *setting_stands(PauseItem item)
{
    switch (item) {
    case ITEM_WINDOW:
        return settings_full_screen() ? VER("Fullscreen", "ぜんがめん") : VER("Windowed", "ウィンドウ");
    case ITEM_LANGUAGE:
        return language_names[language_wanted()];
    case ITEM_FILTER:
        return settings_cathode_ray() ? VER("Cathode Ray", "ブラウンかん") : VER("Off", "オフ");
    case ITEM_LIGHTING:
        return settings_lighting() == LIGHTING_SMOOTH ? VER("2D Smooth", "2Dなめらか") :
               settings_lighting() == LIGHTING_PIXEL  ? VER("2D Pixel",  "2Dドット") :
                                                        VER("Off",       "オフ");
    case ITEM_PARTICLES:
        return settings_particles() ? VER("On", "オン") : VER("Off", "オフ");
    case ITEM_DEV_OPTIONS:
        return lighting_editor_is_open() ? VER("On", "オン") : VER("Off", "オフ");
    case ITEM_CINEMATIC:
        return movie_quality() == MOVIE_OFF ? VER("Off", "オフ") :
               movie_quality() == MOVIE_HIGH ? VER("High", "こうがしつ") :
               movie_quality() == MOVIE_MEDIUM ? VER("Medium", "ふつう") : VER("Original", "オリジナル");
    default:
        return "";
    }
}

/* ---- where everything is ---- */

/* The windows of the settings screen, each with a letter more to its side, and the upper two with two rows more. */
static const ArtBox list_box = { 8, 8, 13, 22 }, rows_box = { 112, 8, 17, 22 }, foot_box = { 8, 184, 30, 4 };

/* In dots. The hand hangs over the window's edge, as in the game's own menus. */
enum {
    LIST_X = 24, FIRST_Y = 18, LIST_DOWN = 15, LIST_WIDE = 10 * LETTER_DOTS,
    GROUP_APART = 14,                   /* more between the game's items, the settings and the two that leave */
    LIST_LINES = 9,                     /* so many have this room; with one more all are a little closer */
    ROWS_X = 120, ROW_DOWN = 12, KEY_X = 184, KEY_LETTERS = 7, ROW_WIDE = KEY_X + KEY_LETTERS * LETTER_DOTS - ROWS_X,
    DEFAULTS_APART = 4,                 /* more between the last row and the defaults */
    FOOT_X = 24, FOOT_Y = 196
};

/* Without the controls: one list in the middle, each item as high as a finger needs. */
enum {
    SHORT_DOWN = 20, SHORT_COLUMNS = 21, SHORT_BOX_X = 44, SHORT_X = 72,
    SHORT_WIDE = 17 * LETTER_DOTS, SHORT_MIDDLE = 96
};

bool panel_offers(PausePage page, PauseItem item)
{
    if (item == ITEM_YES || item == ITEM_NO) {
        return page == PAGE_SAVE || page == PAGE_LOAD;
    }
    if (page != PAGE_FIRST || item == ITEM_NONE) {
        return false;
    }
    if (item <= ITEM_DEFAULTS) {
        return controls_can_change();
    }
    if (item == ITEM_FILTER) {
        return settings_has_filter();
    }
    if (item == ITEM_LIGHTING) {
        return settings_has_lighting();
    }
    if (item == ITEM_PARTICLES) {
        return settings_has_lighting() && settings_lighting() != LIGHTING_OFF;
    }
    if (item == ITEM_DEV_OPTIONS) {
        return lighting_editor_available();
    }
    if (item == ITEM_CINEMATIC) {
        return movie_quality() != MOVIE_CPU;
    }
    if (item == ITEM_FILES) {
        return own_files_can_be_added();
    }
    if (item == ITEM_WINDOW || item == ITEM_QUIT) {
        return settings_has_window();
    }
    /* at the title there is no game to save or to leave */
    return (item != ITEM_SAVE && item != ITEM_TITLE) || !scene_title_shows;
}

/* How many of the first page's list come before an item. */
static int line_of(unsigned item)
{
    int line = 0;

    for (unsigned before = ITEM_RESUME; before < item; before++) {
        line += panel_offers(PAGE_FIRST, (PauseItem)before);
    }
    return line;
}

static ArtBox short_box(void)
{
    int rows = (line_of(ITEM_QUIT + 1) * SHORT_DOWN + LETTER_DOTS - 1) / LETTER_DOTS + 2;

    return (ArtBox){ SHORT_BOX_X, (s16)(SHORT_MIDDLE - rows * LETTER_DOTS / 2), SHORT_COLUMNS, (u8)rows };
}

/* An item's first letter, and what is touched for it. */
typedef struct Place { int x, y, wide, above, high; } Place;

static Place item_place(PauseItem item)
{
    int groups = (item >= ITEM_WINDOW) + (item >= ITEM_TITLE);

    if (item == ITEM_YES || item == ITEM_NO) {
        return (Place){
            SAVED_ANSWERS_X, item == ITEM_YES ? SAVED_YES_Y : SAVED_NO_Y, 4 * LETTER_DOTS, LETTER_DOTS / 2,
            SAVED_NO_Y - SAVED_YES_Y
        };
    }
    if (!controls_can_change()) {
        int first = short_box().y + 2 * LETTER_DOTS;

        return (Place){ SHORT_X, first + line_of(item) * SHORT_DOWN, SHORT_WIDE, LETTER_DOTS, SHORT_DOWN };
    }
    if (item <= ITEM_DEFAULTS) {
        int apart = item == ITEM_DEFAULTS ? DEFAULTS_APART : 0;

        return (Place){ ROWS_X, FIRST_Y + (int)item * ROW_DOWN + apart, ROW_WIDE, 2, ROW_DOWN };
    }
    int extra = line_of(ITEM_QUIT + 1) - LIST_LINES;
    if (extra < 0) {
        extra = 0;
    } else if (extra > 4) {
        extra = 4;
    }
    int step = LIST_DOWN - extra;
    int gap = extra >= 4 ? 7 : extra == 3 ? 9 : GROUP_APART - 2 * extra;
    return (Place){
        LIST_X, FIRST_Y + line_of(item) * step + groups * gap, LIST_WIDE, 2, step
    };
}

/* ---- going from one to the next ---- */

typedef struct Range { unsigned first, end; } Range;
static const Range rows_range = { 0, ITEM_DEFAULTS + 1 }, list_range = { ITEM_RESUME, ITEM_QUIT + 1 };
static const Range answers_range = { ITEM_YES, ITEM_NO + 1 };

static Range range_of(PauseItem item)
{
    return item <= ITEM_DEFAULTS ? rows_range : item <= ITEM_QUIT ? list_range : answers_range;
}

static PauseItem next_in_list(PausePage page, PauseItem from, bool up)
{
    Range range = range_of(from);
    unsigned count = range.end - range.first, item = from;

    do {
        item = range.first + (item - range.first + (up ? count - 1 : 1)) % count;
    } while (item != from && !panel_offers(page, (PauseItem)item));
    return (PauseItem)item;
}

static PauseItem nearest_beside(PausePage page, PauseItem from)
{
    Range range = from <= ITEM_DEFAULTS ? list_range : rows_range;
    PauseItem nearest = from;
    int line = item_place(from).y, least = SCREEN_LINES;

    for (unsigned item = range.first; item < range.end && page == PAGE_FIRST; item++) {
        int away = panel_offers(page, (PauseItem)item) ? abs(item_place((PauseItem)item).y - line) : SCREEN_LINES;

        if (away < least) {
            least = away;
            nearest = (PauseItem)item;
        }
    }
    return nearest;
}

PauseItem panel_next(PausePage page, PauseItem from, u8 way)
{
    if (!panel_offers(page, from)) {
        return from;
    }
    return way & (PAUSE_UP | PAUSE_DOWN) ? next_in_list(page, from, way & PAUSE_UP) : nearest_beside(page, from);
}

/* Where the game's screen is in the window, and how large its dots are there, as in the picture (view.h): the 256 by
   224 of them fill a screen of 4 to 3. */
typedef struct Screen { float left, top, dot_wide, dot_high; } Screen;

static Screen find_screen(void)
{
    const float middle = 4.0f / 3.0f, dot_shape = middle * SCREEN_LINES / SCREEN_WIDTH;
    nshvc_display window = nshvc_display_info();
    float wide = (float)window.width, high = (float)window.height;
    Screen screen;

    if (wide >= high * middle) {
        screen.dot_high = high / SCREEN_LINES;
        screen.dot_wide = screen.dot_high * dot_shape;
    } else {
        screen.dot_wide = wide / SCREEN_WIDTH;
        screen.dot_high = screen.dot_wide / dot_shape;
    }
    screen.left = roundf((wide - screen.dot_wide * SCREEN_WIDTH) / 2);
    screen.top = roundf((high - screen.dot_high * SCREEN_LINES) / 2);
    return screen;
}

PauseItem panel_item_at(PausePage page, float x, float y)
{
    Screen screen = find_screen();
    int across, down;

    if (screen.dot_wide <= 0 || screen.dot_high <= 0) {
        return ITEM_NONE;
    }
    across = (int)floorf((x - screen.left) / screen.dot_wide);
    down = (int)floorf((y - screen.top) / screen.dot_high);
    for (unsigned item = 0; item < ITEMS; item++) {
        Place place;

        if (!panel_offers(page, (PauseItem)item)) {
            continue;
        }
        place = item_place((PauseItem)item);
        if (across >= place.x - ART_HAND && across < place.x + place.wide && down >= place.y - place.above
            && down < place.y - place.above + place.high) {
            return (PauseItem)item;
        }
    }
    return ITEM_NONE;
}

/* ---- drawing ---- */

enum { KEY_TEXT = 32 };

static bool is_plain(const char *text)
{
    while (*text > 0 && *text < 0x7F) {
        text++;
    }
    return *text == '\0';
}

/* The whole name of the key or the button. One that the game has no letters for goes by its number. */
static void key_name(Action action, char text[KEY_TEXT])
{
    controls_name(action, text, KEY_TEXT);
    if (is_plain(text) && art_has_letters(text)) {
        return;
    }
    if (controls_controller() == NO_CONTROLLER) {
        snprintf(text, KEY_TEXT, "Key %u", (unsigned)bindings.keys[action]);
    } else {
        unsigned number = 1;

        while (bindings.controls[action] >> number != 0) {
            number++;
        }
        snprintf(text, KEY_TEXT, "No. %u", number);
    }
}

/* A name for the row. In one that is too long the words that every button has are left out, "A" for "A Button" and "Up"
   for "D-pad Up", and "Left" and "Right" before another word are a letter. What is still too long ends with a dot. The
   line at the foot has the whole name. */
static void shorten(char text[KEY_TEXT])
{
    static const struct { const char *begins, *as; } shorter[] = {
        { "Button ", "No. " }, { "D-pad ", "" }, { "D-Pad ", "" }, { "DPad ", "" }, { "Direction Pad ", "" },
        { "Directional Pad ", "" }, { "Left ", "L " }, { "Right ", "R " }
    };
    static const char last_word[] = " Button";
    char whole[KEY_TEXT];
    size_t letters = strlen(text), last = sizeof last_word - 1;

    if (letters > KEY_LETTERS && strcmp(text + letters - last, last_word) == 0) {
        letters -= last;
        text[letters] = '\0';
    }
    for (unsigned n = 0; n < COUNT(shorter) && strlen(text) > KEY_LETTERS; n++) {
        size_t begins = strlen(shorter[n].begins);

        if (strncmp(text, shorter[n].begins, begins) == 0) {
            memcpy(whole, text, sizeof whole);
            snprintf(text, KEY_TEXT, "%s%s", shorter[n].as, whole + begins);
        }
    }
    if (strlen(text) > KEY_LETTERS) {
        text[KEY_LETTERS - 1] = '.';
        text[KEY_LETTERS] = '\0';
    }
}

static void draw_row(ArtScreen *screen, Action action, const PauseShows *shows)
{
    Place place = item_place((PauseItem)action);
    char key[KEY_TEXT];

    key_name(action, key);
    shorten(key);
    if (shows->asks_for_key && shows->chosen == (PauseItem)action) {
        snprintf(key, sizeof key, "...");
    }
    art_text(screen, place.x, place.y, in_words(&item_words[action].label), COLOUR_WHITE);
    art_text(screen, KEY_X, place.y, key, COLOUR_WHITE);
}

static void draw_item(ArtScreen *screen, PauseItem item, const PauseShows *shows)
{
    Place place = item_place(item);
    bool dim = item == ITEM_LOAD && !quick_save_can_load();

    art_text(screen, place.x, place.y, in_words(shows->asks_again == item ? &text_really : &item_words[item].label),
             dim ? COLOUR_DIM : COLOUR_WHITE);
}

/* What the item is that the hand is on, and what it stands at, as the settings say it: the name in white, the rest in
   yellow. In Japanese they have both in white. */
static void draw_foot(ArtScreen *screen, const PauseShows *shows)
{
    enum { APART = 8 };
    const char *says = in_words(&item_words[shows->chosen].says), *stands = "";
    char key[KEY_TEXT];
    int x;

    if (shows->asks_for_key) {
        says = in_words(settings_has_window() ? &text_press : &text_press_button);
    } else if (shows->says != SAYS_NOTHING) {
        says = in_words(&words[shows->says]);
    } else if (shows->asks_again != ITEM_NONE) {
        says = in_words(&text_once_more);
    } else if ((unsigned)shows->chosen < ACTIONS) {
        key_name((Action)shows->chosen, key);
        stands = key;
    } else {
        stands = setting_stands(shows->chosen);
    }
    art_window(screen, &foot_box, game.settings.window_design);
    x = art_text_large(screen, FOOT_X, FOOT_Y, says, COLOUR_LARGE);
    art_text_large(screen, x + APART, FOOT_Y, stands, VER(COLOUR_YELLOW, COLOUR_LARGE));
}

static void draw_first_page(ArtScreen *screen, const PauseShows *shows)
{
    if (controls_can_change()) {
        art_window(screen, &list_box, game.settings.window_design);
        art_window(screen, &rows_box, game.settings.window_design);
        for (unsigned action = 0; action < ACTIONS; action++) {
            draw_row(screen, (Action)action, shows);
        }
        draw_item(screen, ITEM_DEFAULTS, shows);
    } else {
        ArtBox box = short_box();

        art_window(screen, &box, game.settings.window_design);
    }
    for (unsigned item = ITEM_RESUME; item <= ITEM_QUIT; item++) {
        if (panel_offers(PAGE_FIRST, (PauseItem)item)) {
            draw_item(screen, (PauseItem)item, shows);
        }
    }
    draw_foot(screen, shows);
}

static void draw_screen(ArtScreen *screen, const PauseShows *shows)
{
    art_clear(screen);
    if (shows->page == PAGE_FIRST) {
        draw_first_page(screen, shows);
    } else {
        saved_draw(screen, quick_save_game(), shows->page);
    }
    if (panel_offers(shows->page, shows->chosen)) {
        Place place = item_place(shows->chosen);

        art_hand(screen, place.x, place.y);
    }
}

/* ---- over the picture ---- */

enum { OVERLAY = 1 };                   /* the one before is the picture's (video/picture_lines.h) */
static nshvc_image image;               /* a pixel to each of the window's; what is not used is see-through */
static u32 image_wide, image_high;
static u32 *pixels;
static ArtScreen shown;                 /* what the image holds, */
static Screen shown_at;                 /* and how large */

/* An image at least so large. A larger one is made in steps, so that a window drawn larger does not need many. */
static bool image_fits(u32 wide, u32 high)
{
    enum { STEP = 512 };

    if (wide > image_wide || high > image_high) {
        u32 new_wide = (wide > image_wide ? wide : image_wide) + STEP - 1;
        u32 new_high = (high > image_high ? high : image_high) + STEP - 1;
        nshvc_image larger;

        new_wide -= new_wide % STEP;
        new_high -= new_high % STEP;
        larger = nshvc_image_create(new_wide, new_high, NSHVC_IMAGE_RGBA);
        if (larger.id == 0) {
            return false;
        }
        free(pixels);
        pixels = calloc((size_t)new_wide * new_high, sizeof *pixels);
        image = larger;
        image_wide = pixels != NULL ? new_wide : 0;
        image_high = pixels != NULL ? new_high : 0;
        shown_at = (Screen){ 0 };       /* it holds nothing yet */
    }
    return pixels != NULL;
}

/* Every pixel is the dot it lies in, with nothing mixed in between. */
static void enlarge(const ArtScreen *screen, const Screen *at, u32 wide, u32 high)
{
    memset(pixels, 0, (size_t)image_wide * image_high * sizeof *pixels);
    for (u32 y = 0; y < high; y++) {
        u32 *line = &pixels[(size_t)y * image_wide];
        unsigned row = (unsigned)(((float)y + 0.5f) / at->dot_high);

        for (u32 x = 0; x < wide; x++) {
            unsigned column = (unsigned)(((float)x + 0.5f) / at->dot_wide);

            if (row < SCREEN_LINES && column < SCREEN_WIDTH) {
                line[x] = screen->dots[row][column];
            }
        }
    }
    nshvc_image_write(image, pixels);
}

void panel_show(const PauseShows *shows)
{
    static ArtScreen drawn;
    Screen at = find_screen();
    Language before;
    u32 wide = (u32)ceilf(at.dot_wide * SCREEN_WIDTH), high = (u32)ceilf(at.dot_high * SCREEN_LINES);

    if (wide == 0 || high == 0 || !image_fits(wide, high)) {
        return;
    }
    /* The language chosen here is seen here at once; the game behind may take a moment. */
    before = language_show(language_wanted());
    draw_screen(&drawn, shows);
    (void)language_show(before);
    if (memcmp(&drawn, &shown, sizeof drawn) != 0 || memcmp(&at, &shown_at, sizeof at) != 0) {
        enlarge(&drawn, &at, wide, high);
        shown = drawn;
        shown_at = at;
    }
    nshvc_overlay_set(OVERLAY, image,
                      (const float[]){ at.left, at.top, at.left + (float)image_wide, at.top, at.left,
                                       at.top + (float)image_high }, 1);
}

void panel_hide(void)
{
    nshvc_overlay_set(OVERLAY, (nshvc_image){ 0 }, NULL, 0);
}
