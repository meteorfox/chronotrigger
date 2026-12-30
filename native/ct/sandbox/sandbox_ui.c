/*
 * sandbox_ui.c: self-contained interactive UI for the Battle Sandbox binary.
 *
 * Renders two modes into dedicated overlay slot (NSHVC_OVERLAYS - 4):
 *   1. Full Sandbox Menu modal (centered two-column setup & mid-battle menu):
 *      - Stage selector (11 curated lit arenas + custom map hex browser)
 *      - 3-slot Party selector + 7-character clickable roster + 4 quick comps
 *      - 25 curated Boss/Encounter presets + Custom Enemy browser (0x00..0xFA)
 *      - Battle aids (God/MP, Passive Foe, 30k Foe HP, Fast ATB)
 *      - Lighting & Particle shortcuts + F9 Lighting Editor toggle
 *      - Launch / Restart Fight [F6], Resume [F2], Full ATB, Heal All, Refill Foe
 *   2. Compact top-right HUD pill bar during active combat:
 *      - Clickable [F2] SANDBOX | [F6] RESTART | [F9] LIGHTS
 */
#include <stdio.h>
#include <string.h>

#include "lighting/lighting.h"
#include "nshvc/nshvc.h"
#include "sandbox.h"
#include "system/game.h"
#include "system/settings.h"

enum {
    SB_OVERLAY_ID = NSHVC_OVERLAYS - 4,
    SB_KEY_RETURN = 0x0D,
    SB_KEY_ESCAPE = 0x1B,
    SB_KEY_F2     = 0x71,
    SB_KEY_F6     = 0x75,

    MENU_W = 456,
    MENU_H = 342,
    HUD_W  = 222,
    HUD_H  = 22,

    COL_L_X = 12,
    COL_L_W = 210,
    COL_R_X = 234,
    COL_R_W = 210
};

enum {
    CTRL_NONE = 0,
    CTRL_STG_PREV, CTRL_STG_SEL, CTRL_STG_NEXT,
    CTRL_MAP_M16, CTRL_MAP_M1, CTRL_MAP_P1, CTRL_MAP_P16,
    CTRL_SLOT_0, CTRL_SLOT_1, CTRL_SLOT_2,
    CTRL_CHAR_0, CTRL_CHAR_1, CTRL_CHAR_2, CTRL_CHAR_3, CTRL_CHAR_4, CTRL_CHAR_5, CTRL_CHAR_6,
    CTRL_COMP_0, CTRL_COMP_1, CTRL_COMP_2, CTRL_COMP_3,
    CTRL_ENC_PREV, CTRL_ENC_SEL, CTRL_ENC_NEXT,
    CTRL_CUST_PREV, CTRL_CUST_SEL, CTRL_CUST_NEXT,
    CTRL_CNT_PREV, CTRL_CNT_NEXT, CTRL_CUST_M10, CTRL_CUST_P10,
    CTRL_GOD, CTRL_PASSIVE, CTRL_BIGHP, CTRL_FASTATB,
    CTRL_LIGHT_MODE, CTRL_PARTICLES, CTRL_LIGHT_ED,
    CTRL_START, CTRL_RESUME, CTRL_ATB, CTRL_HEAL, CTRL_REFILL,
    /* Compact battle HUD pills */
    CTRL_HUD_MENU, CTRL_HUD_RESTART, CTRL_HUD_LIGHT
};

typedef struct SbCanvas {
    u32 *px;
    int w, h;
} SbCanvas;

static bool s_open = true;
static bool s_dirty = true;
static bool s_hud_dirty = true;
static int  s_active_slot = 0;
static int  s_hover = CTRL_NONE;
static bool s_mouse_was_down = false;
static bool s_swallow_enter = false;
static bool s_swallow_escape = false;
static char s_flash_msg[64] = "";
static int  s_flash_frames = 0;

static nshvc_image s_menu_img;
static nshvc_image s_hud_img;
static u32 s_menu_px[MENU_W * MENU_H];
static u32 s_hud_px[HUD_W * HUD_H];

/* ---- Self-contained RGBA canvas + crisp 5x7 font ---- */

static u32 rgba(u8 r, u8 g, u8 b, u8 a)
{
    return ((u32)a << 24) | ((u32)r << 16) | ((u32)g << 8) | (u32)b;
}

static const u8 *glyph5x7(char c)
{
    static const u8 blank[7] = { 0, 0, 0, 0, 0, 0, 0 };
    static const struct { char ch; u8 rows[7]; } font[] = {
        { '0', { 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E } },
        { '1', { 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E } },
        { '2', { 0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F } },
        { '3', { 0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E } },
        { '4', { 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 } },
        { '5', { 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E } },
        { '6', { 0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E } },
        { '7', { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 } },
        { '8', { 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E } },
        { '9', { 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C } },
        { 'A', { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 } },
        { 'B', { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E } },
        { 'C', { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E } },
        { 'D', { 0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C } },
        { 'E', { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F } },
        { 'F', { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 } },
        { 'G', { 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F } },
        { 'H', { 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 } },
        { 'I', { 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E } },
        { 'J', { 0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C } },
        { 'K', { 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 } },
        { 'L', { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F } },
        { 'M', { 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 } },
        { 'N', { 0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11 } },
        { 'O', { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } },
        { 'P', { 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 } },
        { 'Q', { 0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D } },
        { 'R', { 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 } },
        { 'S', { 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E } },
        { 'T', { 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 } },
        { 'U', { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } },
        { 'V', { 0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04 } },
        { 'W', { 0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11 } },
        { 'X', { 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 } },
        { 'Y', { 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04 } },
        { 'Z', { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F } },
        { '.', { 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C } },
        { ':', { 0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00 } },
        { '-', { 0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00 } },
        { '+', { 0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00 } },
        { '/', { 0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10 } },
        { '<', { 0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02 } },
        { '>', { 0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08 } },
        { '[', { 0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E } },
        { ']', { 0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E } },
        { '(', { 0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02 } },
        { ')', { 0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08 } },
        { '&', { 0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D } },
        { '|', { 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 } },
        { ',', { 0x00, 0x00, 0x00, 0x00, 0x04, 0x04, 0x08 } },
        { '!', { 0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04 } },
        { '\'', { 0x04, 0x04, 0x08, 0x00, 0x00, 0x00, 0x00 } }
    };
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    for (size_t i = 0; i < sizeof font / sizeof font[0]; i++) {
        if (font[i].ch == c) return font[i].rows;
    }
    return blank;
}

static void fill_rect(SbCanvas *c, int x, int y, int w, int h, u32 col)
{
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > c->w ? c->w : x + w;
    int y1 = y + h > c->h ? c->h : y + h;
    for (int py = y0; py < y1; py++) {
        u32 *row = &c->px[py * c->w];
        for (int px = x0; px < x1; px++) {
            row[px] = col;
        }
    }
}

static void stroke_rect(SbCanvas *c, int x, int y, int w, int h, u32 col)
{
    fill_rect(c, x, y, w, 1, col);
    fill_rect(c, x, y + h - 1, w, 1, col);
    fill_rect(c, x, y, 1, h, col);
    fill_rect(c, x + w - 1, y, 1, h, col);
}

static void draw_text(SbCanvas *c, int x, int y, const char *s, u32 col)
{
    int cx = x;
    while (*s != '\0') {
        const u8 *g = glyph5x7(*s++);
        for (int ry = 0; ry < 7; ry++) {
            int py = y + ry;
            if (py < 0 || py >= c->h) continue;
            u8 bits = g[ry];
            for (int rx = 0; rx < 5; rx++) {
                if ((bits & (1u << (4 - rx))) != 0) {
                    int px = cx + rx;
                    if (px >= 0 && px < c->w) {
                        c->px[py * c->w + px] = col;
                    }
                }
            }
        }
        cx += 6;
    }
}

static void draw_text_centered(SbCanvas *c, int x, int y, int w, const char *s, u32 col)
{
    int len = (int)strlen(s);
    int tw = len > 0 ? len * 6 - 1 : 0;
    draw_text(c, x + (w - tw) / 2, y, s, col);
}

static void draw_btn(SbCanvas *c, int x, int y, int w, int h, const char *lbl,
                     bool active, bool hot, u32 txt_col, u32 border_col, u32 fill_act)
{
    u32 bg = active ? fill_act : hot ? rgba(58, 78, 116, 255) : rgba(30, 40, 60, 248);
    fill_rect(c, x, y, w, h, bg);
    stroke_rect(c, x, y, w, h, border_col);
    draw_text_centered(c, x, y + (h - 7) / 2, w, lbl, txt_col);
}

static bool in_rect(float lx, float ly, int x, int y, int w, int h)
{
    return lx >= (float)x && lx < (float)(x + w) && ly >= (float)y && ly < (float)(y + h);
}

/* ---- Window rect scaling (clean at every resolution from 256x224 to 4K) ---- */

static void menu_rect_window(float *ox, float *oy, float *os)
{
    nshvc_display d = nshvc_display_info();
    float dw = d.width > 0 ? (float)d.width : 256.0f;
    float dh = d.height > 0 ? (float)d.height : 224.0f;
    float pad = dw <= 320.0f ? 6.0f : 16.0f;
    float sx = (dw - pad) / (float)MENU_W;
    float sy = (dh - pad) / (float)MENU_H;
    float s = sx < sy ? sx : sy;
    if (s > 2.0f) s = 2.0f;
    if (s < 0.25f) s = 0.25f;
    *os = s;
    *ox = (dw - (float)MENU_W * s) * 0.5f;
    *oy = (dh - (float)MENU_H * s) * 0.5f;
}

static void hud_rect_window(float *ox, float *oy, float *os)
{
    nshvc_display d = nshvc_display_info();
    float dw = d.width > 0 ? (float)d.width : 256.0f;
    float dh = d.height > 0 ? (float)d.height : 224.0f;
    float s = dh / 480.0f;
    if (dw <= 320.0f) {
        s = 0.55f;
    } else {
        if (s < 0.85f) s = 0.85f;
        if (s > 1.75f) s = 1.75f;
    }
    float w = (float)HUD_W * s;
    if (w > dw - 8.0f) {
        s = (dw - 8.0f) / (float)HUD_W;
        w = (float)HUD_W * s;
    }
    *os = s;
    *ox = dw - w - (dw <= 320.0f ? 4.0f : 8.0f);
    *oy = (dw <= 320.0f ? 4.0f : 8.0f);
}

/* ---- Public UI state ---- */

void sandbox_ui_open(bool open)
{
    if (s_open != open) {
        s_open = open;
        s_hover = CTRL_NONE;
        s_dirty = true;
        s_hud_dirty = true;
    }
}

bool sandbox_ui_is_open(void) { return s_open; }

bool sandbox_ui_pauses_battle(void)
{
    return s_open && sandbox_battle_in_combat();
}

void sandbox_ui_mark_dirty(void)
{
    s_dirty = true;
    s_hud_dirty = true;
}

void sandbox_ui_flash(const char *msg)
{
    snprintf(s_flash_msg, sizeof s_flash_msg, "%s", msg != NULL ? msg : "");
    s_flash_frames = 120;
    s_dirty = true;
}

/* ---- Modal layout coordinates ---- */

enum {
    /* Left column: Stage & Party */
    L_STG_Y    = 44,
    L_MAP_Y    = 66,
    L_SLOT_Y   = 104,
    L_CHAR0_Y  = 134,
    L_CHAR1_Y  = 156,
    L_COMP_Y   = 182,
    L_LOAD_Y   = 208,

    /* Right column: Enemies, Aids, Lighting */
    R_ENC_Y    = 44,
    R_SUB_Y    = 65,
    R_CUST_Y   = 84,
    R_CNT_Y    = 104,
    R_AID0_Y   = 138,
    R_AID1_Y   = 160,
    R_LGT_Y    = 196,
    R_TEL_Y    = 222,

    /* Bottom Action Bar */
    BOT_ACT_Y  = 274,
    BOT_LIVE_Y = 302,
    BOT_HINT_Y = 327
};

static int hit_test_menu(float lx, float ly)
{
    /* Stage picker */
    if (in_rect(lx, ly, COL_L_X, L_STG_Y, 22, 18)) return CTRL_STG_PREV;
    if (in_rect(lx, ly, COL_L_X + 24, L_STG_Y, COL_L_W - 48, 18)) return CTRL_STG_SEL;
    if (in_rect(lx, ly, COL_L_X + COL_L_W - 22, L_STG_Y, 22, 18)) return CTRL_STG_NEXT;

    /* Custom map hex stepper */
    int mw = (COL_L_W - 9) / 4;
    if (in_rect(lx, ly, COL_L_X + 0 * (mw + 3), L_MAP_Y, mw, 16)) return CTRL_MAP_M16;
    if (in_rect(lx, ly, COL_L_X + 1 * (mw + 3), L_MAP_Y, mw, 16)) return CTRL_MAP_M1;
    if (in_rect(lx, ly, COL_L_X + 2 * (mw + 3), L_MAP_Y, mw, 16)) return CTRL_MAP_P1;
    if (in_rect(lx, ly, COL_L_X + 3 * (mw + 3), L_MAP_Y, mw, 16)) return CTRL_MAP_P16;

    /* 3 Party Slots */
    int sw = (COL_L_W - 8) / 3;
    for (int i = 0; i < 3; i++) {
        if (in_rect(lx, ly, COL_L_X + i * (sw + 4), L_SLOT_Y, sw, 22)) {
            return CTRL_SLOT_0 + i;
        }
    }

    /* 7 Character Roster (row 0: 4 chars, row 1: 3 chars) */
    int cw4 = (COL_L_W - 9) / 4;
    for (int i = 0; i < 4; i++) {
        if (in_rect(lx, ly, COL_L_X + i * (cw4 + 3), L_CHAR0_Y, cw4, 18)) {
            return CTRL_CHAR_0 + i;
        }
    }
    int cw3 = (COL_L_W - 6) / 3;
    for (int i = 0; i < 3; i++) {
        if (in_rect(lx, ly, COL_L_X + i * (cw3 + 3), L_CHAR1_Y, cw3, 18)) {
            return CTRL_CHAR_4 + i;
        }
    }

    /* 4 Quick Comps */
    for (int i = 0; i < 4; i++) {
        if (in_rect(lx, ly, COL_L_X + i * (cw4 + 3), L_COMP_Y, cw4, 16)) {
            return CTRL_COMP_0 + i;
        }
    }

    /* Curated Encounter / Boss picker */
    if (in_rect(lx, ly, COL_R_X, R_ENC_Y, 22, 18)) return CTRL_ENC_PREV;
    if (in_rect(lx, ly, COL_R_X + 24, R_ENC_Y, COL_R_W - 48, 18)) return CTRL_ENC_SEL;
    if (in_rect(lx, ly, COL_R_X + COL_R_W - 22, R_ENC_Y, 22, 18)) return CTRL_ENC_NEXT;

    /* Custom Enemy Browser */
    if (in_rect(lx, ly, COL_R_X, R_CUST_Y, 22, 16)) return CTRL_CUST_PREV;
    if (in_rect(lx, ly, COL_R_X + 24, R_CUST_Y, COL_R_W - 48, 16)) return CTRL_CUST_SEL;
    if (in_rect(lx, ly, COL_R_X + COL_R_W - 22, R_CUST_Y, 22, 16)) return CTRL_CUST_NEXT;

    /* Custom Count & -10/+10 */
    if (in_rect(lx, ly, COL_R_X, R_CNT_Y, 20, 16)) return CTRL_CNT_PREV;
    if (in_rect(lx, ly, COL_R_X + 82, R_CNT_Y, 20, 16)) return CTRL_CNT_NEXT;
    if (in_rect(lx, ly, COL_R_X + 108, R_CNT_Y, 49, 16)) return CTRL_CUST_M10;
    if (in_rect(lx, ly, COL_R_X + 161, R_CNT_Y, 49, 16)) return CTRL_CUST_P10;

    /* 2x2 Battle Aids */
    int aw = (COL_R_W - 4) / 2;
    if (in_rect(lx, ly, COL_R_X, R_AID0_Y, aw, 18)) return CTRL_GOD;
    if (in_rect(lx, ly, COL_R_X + aw + 4, R_AID0_Y, aw, 18)) return CTRL_PASSIVE;
    if (in_rect(lx, ly, COL_R_X, R_AID1_Y, aw, 18)) return CTRL_BIGHP;
    if (in_rect(lx, ly, COL_R_X + aw + 4, R_AID1_Y, aw, 18)) return CTRL_FASTATB;

    /* Lighting & FX shortcuts */
    int lw = (COL_R_W - 6) / 3;
    if (in_rect(lx, ly, COL_R_X + 0 * (lw + 3), R_LGT_Y, lw, 18)) return CTRL_LIGHT_MODE;
    if (in_rect(lx, ly, COL_R_X + 1 * (lw + 3), R_LGT_Y, lw, 18)) return CTRL_PARTICLES;
    if (in_rect(lx, ly, COL_R_X + 2 * (lw + 3), R_LGT_Y, lw, 18)) return CTRL_LIGHT_ED;

    /* Bottom primary & live action bar */
    bool in_btl = sandbox_battle_in_combat();
    int full_w = MENU_W - 24;
    if (in_btl) {
        int bw = (full_w - 6) / 2;
        if (in_rect(lx, ly, 12, BOT_ACT_Y, bw, 22)) return CTRL_RESUME;
        if (in_rect(lx, ly, 12 + bw + 6, BOT_ACT_Y, bw, 22)) return CTRL_START;

        int lw3 = (full_w - 8) / 3;
        if (in_rect(lx, ly, 12 + 0 * (lw3 + 4), BOT_LIVE_Y, lw3, 18)) return CTRL_ATB;
        if (in_rect(lx, ly, 12 + 1 * (lw3 + 4), BOT_LIVE_Y, lw3, 18)) return CTRL_HEAL;
        if (in_rect(lx, ly, 12 + 2 * (lw3 + 4), BOT_LIVE_Y, lw3, 18)) return CTRL_REFILL;
    } else {
        if (in_rect(lx, ly, 12, BOT_ACT_Y, full_w, 26)) return CTRL_START;
    }
    return CTRL_NONE;
}

static int hit_test_hud(float lx, float ly)
{
    if (ly < 0.0f || ly >= (float)HUD_H) return CTRL_NONE;
    if (lx >= 2.0f && lx < 78.0f) return CTRL_HUD_MENU;
    if (lx >= 82.0f && lx < 154.0f) return CTRL_HUD_RESTART;
    if (lx >= 158.0f && lx < 220.0f) return CTRL_HUD_LIGHT;
    return CTRL_NONE;
}

static void handle_click(int ctrl)
{
    int stg_n = sandbox_stage_count();
    int enc_n = sandbox_encounter_count();
    switch (ctrl) {
    case CTRL_STG_PREV:
        sb_cfg.custom_stage_mode = false;
        sb_cfg.stage_idx = (sb_cfg.stage_idx + stg_n - 1) % stg_n;
        sandbox_battle_request_stage_preview();
        break;
    case CTRL_STG_NEXT:
        sb_cfg.custom_stage_mode = false;
        sb_cfg.stage_idx = (sb_cfg.stage_idx + 1) % stg_n;
        sandbox_battle_request_stage_preview();
        break;
    case CTRL_STG_SEL:
        sb_cfg.custom_stage_mode = false;
        sandbox_battle_request_stage_preview();
        break;
    case CTRL_MAP_M16:
        sb_cfg.custom_stage_mode = true;
        sb_cfg.custom_stage_place = (u16)((sb_cfg.custom_stage_place + 0x1E0 - 16) % 0x1E0);
        sandbox_battle_request_stage_preview();
        break;
    case CTRL_MAP_M1:
        sb_cfg.custom_stage_mode = true;
        sb_cfg.custom_stage_place = (u16)((sb_cfg.custom_stage_place + 0x1E0 - 1) % 0x1E0);
        sandbox_battle_request_stage_preview();
        break;
    case CTRL_MAP_P1:
        sb_cfg.custom_stage_mode = true;
        sb_cfg.custom_stage_place = (u16)((sb_cfg.custom_stage_place + 1) % 0x1E0);
        sandbox_battle_request_stage_preview();
        break;
    case CTRL_MAP_P16:
        sb_cfg.custom_stage_mode = true;
        sb_cfg.custom_stage_place = (u16)((sb_cfg.custom_stage_place + 16) % 0x1E0);
        sandbox_battle_request_stage_preview();
        break;
    case CTRL_SLOT_0:
    case CTRL_SLOT_1:
    case CTRL_SLOT_2:
        s_active_slot = ctrl - CTRL_SLOT_0;
        s_dirty = true;
        break;
    case CTRL_CHAR_0: case CTRL_CHAR_1: case CTRL_CHAR_2: case CTRL_CHAR_3:
    case CTRL_CHAR_4: case CTRL_CHAR_5: case CTRL_CHAR_6:
        sandbox_battle_set_party_slot(s_active_slot, (u8)(ctrl - CTRL_CHAR_0));
        s_active_slot = (s_active_slot + 1) % SANDBOX_PARTY_SIZE;
        s_dirty = true;
        break;
    case CTRL_COMP_0:
        sb_cfg.party[0] = CRONO; sb_cfg.party[1] = LUCCA; sb_cfg.party[2] = MARLE;
        s_dirty = true;
        break;
    case CTRL_COMP_1:
        sb_cfg.party[0] = CRONO; sb_cfg.party[1] = FROG; sb_cfg.party[2] = AYLA;
        s_dirty = true;
        break;
    case CTRL_COMP_2:
        sb_cfg.party[0] = ROBO; sb_cfg.party[1] = AYLA; sb_cfg.party[2] = MARLE;
        s_dirty = true;
        break;
    case CTRL_COMP_3:
        sb_cfg.party[0] = MAGUS; sb_cfg.party[1] = CRONO; sb_cfg.party[2] = LUCCA;
        s_dirty = true;
        break;
    case CTRL_ENC_PREV:
        sb_cfg.custom_enemy_mode = false;
        sb_cfg.encounter_idx = (sb_cfg.encounter_idx + enc_n - 1) % enc_n;
        s_dirty = true;
        break;
    case CTRL_ENC_NEXT:
        sb_cfg.custom_enemy_mode = false;
        sb_cfg.encounter_idx = (sb_cfg.encounter_idx + 1) % enc_n;
        s_dirty = true;
        break;
    case CTRL_ENC_SEL:
        sb_cfg.custom_enemy_mode = false;
        s_dirty = true;
        break;
    case CTRL_CUST_PREV:
        sb_cfg.custom_enemy_mode = true;
        sb_cfg.custom_enemy_id = (u8)((sb_cfg.custom_enemy_id + 251 - 1) % 251);
        s_dirty = true;
        break;
    case CTRL_CUST_NEXT:
        sb_cfg.custom_enemy_mode = true;
        sb_cfg.custom_enemy_id = (u8)((sb_cfg.custom_enemy_id + 1) % 251);
        s_dirty = true;
        break;
    case CTRL_CUST_SEL:
        sb_cfg.custom_enemy_mode = true;
        s_dirty = true;
        break;
    case CTRL_CUST_M10:
        sb_cfg.custom_enemy_mode = true;
        sb_cfg.custom_enemy_id = (u8)((sb_cfg.custom_enemy_id + 251 - 10) % 251);
        s_dirty = true;
        break;
    case CTRL_CUST_P10:
        sb_cfg.custom_enemy_mode = true;
        sb_cfg.custom_enemy_id = (u8)((sb_cfg.custom_enemy_id + 10) % 251);
        s_dirty = true;
        break;
    case CTRL_CNT_PREV:
        sb_cfg.custom_enemy_mode = true;
        sb_cfg.custom_enemy_count = (sb_cfg.custom_enemy_count > 1) ? (u8)(sb_cfg.custom_enemy_count - 1) : 4;
        s_dirty = true;
        break;
    case CTRL_CNT_NEXT:
        sb_cfg.custom_enemy_mode = true;
        sb_cfg.custom_enemy_count = (sb_cfg.custom_enemy_count < 4) ? (u8)(sb_cfg.custom_enemy_count + 1) : 1;
        s_dirty = true;
        break;
    case CTRL_GOD:
        sb_cfg.god_mode = !sb_cfg.god_mode;
        s_dirty = true;
        break;
    case CTRL_PASSIVE:
        sb_cfg.passive_foe = !sb_cfg.passive_foe;
        s_dirty = true;
        break;
    case CTRL_BIGHP:
        sb_cfg.big_foe_hp = !sb_cfg.big_foe_hp;
        if (sb_cfg.big_foe_hp && sandbox_battle_in_combat()) {
            sandbox_battle_refill_foes();
        }
        s_dirty = true;
        break;
    case CTRL_FASTATB:
        sb_cfg.fast_atb = !sb_cfg.fast_atb;
        s_dirty = true;
        break;
    case CTRL_LIGHT_MODE: {
        LightingMode cur = settings_lighting();
        LightingMode next = (cur == LIGHTING_OFF) ? LIGHTING_SMOOTH
                          : (cur == LIGHTING_SMOOTH) ? LIGHTING_PIXEL
                          : LIGHTING_OFF;
        settings_set_lighting(next);
        s_dirty = true;
        break;
    }
    case CTRL_PARTICLES:
        if (settings_lighting() != LIGHTING_OFF) {
            settings_switch_particles();
        }
        s_dirty = true;
        break;
    case CTRL_LIGHT_ED:
    case CTRL_HUD_LIGHT:
        if (lighting_editor_available()) {
            lighting_editor_toggle();
            if (ctrl == CTRL_LIGHT_ED && lighting_editor_is_open() && sandbox_battle_in_combat()) {
                sandbox_ui_open(false);
            }
        } else {
            sandbox_ui_flash("BUILD WITH CT_LIGHTING_EDITOR=ON");
        }
        break;
    case CTRL_START:
    case CTRL_HUD_RESTART:
        sandbox_battle_request_start();
        break;
    case CTRL_RESUME:
        if (sandbox_battle_in_combat()) {
            sandbox_ui_open(false);
        }
        break;
    case CTRL_HUD_MENU:
        sandbox_ui_open(true);
        break;
    case CTRL_ATB:
        sandbox_battle_full_atb();
        sandbox_ui_flash("PARTY ATB FILLED");
        break;
    case CTRL_HEAL:
        sandbox_battle_heal_party();
        sandbox_ui_flash("PARTY HEALED & MP FULL");
        break;
    case CTRL_REFILL:
        sandbox_battle_refill_foes();
        sandbox_ui_flash("ENEMY HP REFILLED");
        break;
    default:
        break;
    }
}

bool sandbox_ui_update(const nshvc_input *input)
{
    if (s_flash_frames > 0) {
        s_flash_frames--;
        if (s_flash_frames == 0) {
            s_flash_msg[0] = '\0';
            s_dirty = true;
        }
    }

    if (NSHVC_KEY_PRESSED(input, SB_KEY_F6)) {
        sandbox_battle_request_start();
        s_mouse_was_down = (input->pointer.buttons & 1) != 0;
        return true;
    }
    if (NSHVC_KEY_PRESSED(input, SB_KEY_F2)) {
        if (s_open && sandbox_battle_in_combat()) {
            sandbox_ui_open(false);
        } else if (!s_open) {
            sandbox_ui_open(true);
        }
        s_mouse_was_down = (input->pointer.buttons & 1) != 0;
        return true;
    }

    bool down = (input->pointer.buttons & 1) != 0;
    bool pressed = down && !s_mouse_was_down;
    s_mouse_was_down = down;

    if (s_open) {
        if (NSHVC_KEY_PRESSED(input, SB_KEY_RETURN)) {
            s_swallow_enter = true;
            sandbox_battle_request_start();
            return true;
        }
        if (NSHVC_KEY_PRESSED(input, SB_KEY_ESCAPE) && sandbox_battle_in_combat()) {
            s_swallow_escape = true;
            sandbox_ui_open(false);
            return true;
        }
        float ox, oy, sc;
        menu_rect_window(&ox, &oy, &sc);
        float lx = (input->pointer.x - ox) / sc;
        float ly = (input->pointer.y - oy) / sc;
        bool inside = input->pointer.inside && lx >= 0.0f && lx < (float)MENU_W && ly >= 0.0f && ly < (float)MENU_H;
        int nh = inside ? hit_test_menu(lx, ly) : CTRL_NONE;
        if (nh != s_hover) {
            s_hover = nh;
            s_dirty = true;
        }
        if (pressed && inside && nh != CTRL_NONE) {
            handle_click(nh);
        }
        return inside;
    }

    if (s_swallow_enter) {
        if (NSHVC_KEY_HELD(input, SB_KEY_RETURN)) {
            return true;
        }
        s_swallow_enter = false;
    }
    if (s_swallow_escape) {
        if (NSHVC_KEY_HELD(input, SB_KEY_ESCAPE)) {
            return true;
        }
        s_swallow_escape = false;
    }

    /* Compact battle HUD pill hit-testing */
    float ox, oy, sc;
    hud_rect_window(&ox, &oy, &sc);
    float lx = (input->pointer.x - ox) / sc;
    float ly = (input->pointer.y - oy) / sc;
    bool inside = input->pointer.inside && lx >= 0.0f && lx < (float)HUD_W && ly >= 0.0f && ly < (float)HUD_H;
    int nh = inside ? hit_test_hud(lx, ly) : CTRL_NONE;
    if (nh != s_hover) {
        s_hover = nh;
        s_hud_dirty = true;
    }
    if (pressed && inside && nh != CTRL_NONE) {
        handle_click(nh);
        return true;
    }
    return inside;
}

/* ---- Rendering ---- */

static void render_picker(SbCanvas *c, int x, int y, int w, int h, const char *lbl,
                          bool selected, int prev_id, int sel_id, int next_id, u32 txt_col)
{
    u32 bdr = selected ? rgba(94, 196, 245, 255) : rgba(76, 94, 128, 240);
    u32 mid = selected ? rgba(28, 44, 68, 252) : rgba(22, 28, 42, 245);
    u32 btn = rgba(32, 42, 62, 248);
    u32 hot = rgba(58, 78, 116, 255);
    u32 wht = rgba(234, 240, 250, 255);

    fill_rect(c, x, y, 22, h, s_hover == prev_id ? hot : btn);
    stroke_rect(c, x, y, 22, h, bdr);
    draw_text_centered(c, x, y + (h - 7) / 2, 22, "<", wht);

    int mx = x + 24, mw = w - 48;
    fill_rect(c, mx, y, mw, h, s_hover == sel_id ? hot : mid);
    stroke_rect(c, mx, y, mw, h, bdr);
    draw_text_centered(c, mx, y + (h - 7) / 2, mw, lbl, txt_col);

    fill_rect(c, x + w - 22, y, 22, h, s_hover == next_id ? hot : btn);
    stroke_rect(c, x + w - 22, y, 22, h, bdr);
    draw_text_centered(c, x + w - 22, y + (h - 7) / 2, 22, ">", wht);
}

static void render_menu(SbCanvas *c)
{
    u32 bg       = rgba(12, 16, 26, 236);
    u32 hdr      = rgba(22, 30, 48, 250);
    u32 bdr      = rgba(78, 98, 134, 245);
    u32 txt      = rgba(236, 242, 252, 255);
    u32 dim      = rgba(154, 170, 198, 255);
    u32 gold     = rgba(255, 198, 96, 255);
    u32 cyan     = rgba(94, 196, 245, 255);
    u32 green    = rgba(112, 226, 140, 255);
    u32 act_bg   = rgba(46, 72, 112, 255);
    u32 start_bg = rgba(34, 96, 62, 255);
    u32 start_ht = rgba(48, 132, 84, 255);
    u32 card_bg  = rgba(18, 24, 38, 242);

    bool in_btl = sandbox_battle_in_combat();

    fill_rect(c, 0, 0, MENU_W, MENU_H, bg);
    fill_rect(c, 0, 0, MENU_W, 24, hdr);
    stroke_rect(c, 0, 0, MENU_W, MENU_H, bdr);
    fill_rect(c, 0, 24, MENU_W, 1, bdr);

    draw_text(c, 12, 8, "CHRONO TRIGGER BATTLE SANDBOX", txt);
    const char *badge = in_btl ? "IN BATTLE" : "SETUP";
    draw_text(c, MENU_W - (int)strlen(badge) * 6 - 12, 8, badge, in_btl ? green : gold);

    /* ---- LEFT COLUMN: STAGE & PARTY ---- */
    draw_text(c, COL_L_X, 32, "STAGE / ARENA", cyan);

    char sbuf[40];
    if (sb_cfg.custom_stage_mode) {
        snprintf(sbuf, sizeof sbuf, "MAP 0X%03X", (unsigned)sb_cfg.custom_stage_place);
    } else {
        const SandboxStage *stg = sandbox_stage_at(sb_cfg.stage_idx);
        snprintf(sbuf, sizeof sbuf, "%s (%03X)", stg->label, (unsigned)stg->place);
    }
    render_picker(c, COL_L_X, L_STG_Y, COL_L_W, 18, sbuf, !sb_cfg.custom_stage_mode,
                  CTRL_STG_PREV, CTRL_STG_SEL, CTRL_STG_NEXT, gold);

    int mw = (COL_L_W - 9) / 4;
    draw_btn(c, COL_L_X + 0 * (mw + 3), L_MAP_Y, mw, 16, "MAP -16", sb_cfg.custom_stage_mode, s_hover == CTRL_MAP_M16,
             sb_cfg.custom_stage_mode ? cyan : dim, bdr, act_bg);
    draw_btn(c, COL_L_X + 1 * (mw + 3), L_MAP_Y, mw, 16, "MAP -1", sb_cfg.custom_stage_mode, s_hover == CTRL_MAP_M1,
             sb_cfg.custom_stage_mode ? cyan : dim, bdr, act_bg);
    draw_btn(c, COL_L_X + 2 * (mw + 3), L_MAP_Y, mw, 16, "MAP +1", sb_cfg.custom_stage_mode, s_hover == CTRL_MAP_P1,
             sb_cfg.custom_stage_mode ? cyan : dim, bdr, act_bg);
    draw_btn(c, COL_L_X + 3 * (mw + 3), L_MAP_Y, mw, 16, "MAP +16", sb_cfg.custom_stage_mode, s_hover == CTRL_MAP_P16,
             sb_cfg.custom_stage_mode ? cyan : dim, bdr, act_bg);

    draw_text(c, COL_L_X, 92, "PARTY (CLICK SLOT THEN HERO)", cyan);

    int sw = (COL_L_W - 8) / 3;
    for (int i = 0; i < 3; i++) {
        char pbuf[16];
        snprintf(pbuf, sizeof pbuf, "%d:%s", i + 1, sandbox_char_name(sb_cfg.party[i]));
        bool sel = (i == s_active_slot);
        draw_btn(c, COL_L_X + i * (sw + 4), L_SLOT_Y, sw, 22, pbuf, sel, s_hover == CTRL_SLOT_0 + i,
                 sel ? gold : txt, sel ? gold : bdr, act_bg);
    }

    int cw4 = (COL_L_W - 9) / 4;
    for (int i = 0; i < 4; i++) {
        bool in_p = (sb_cfg.party[0] == i || sb_cfg.party[1] == i || sb_cfg.party[2] == i);
        draw_btn(c, COL_L_X + i * (cw4 + 3), L_CHAR0_Y, cw4, 18, sandbox_char_name((u8)i),
                 in_p, s_hover == CTRL_CHAR_0 + i, in_p ? green : txt, in_p ? green : bdr, act_bg);
    }
    int cw3 = (COL_L_W - 6) / 3;
    for (int i = 0; i < 3; i++) {
        u8 ch = (u8)(4 + i);
        bool in_p = (sb_cfg.party[0] == ch || sb_cfg.party[1] == ch || sb_cfg.party[2] == ch);
        draw_btn(c, COL_L_X + i * (cw3 + 3), L_CHAR1_Y, cw3, 18, sandbox_char_name(ch),
                 in_p, s_hover == CTRL_CHAR_4 + i, in_p ? green : txt, in_p ? green : bdr, act_bg);
    }

    static const char *const comps[4] = { "C/L/M", "C/F/A", "R/A/M", "MG/C/L" };
    for (int i = 0; i < 4; i++) {
        draw_btn(c, COL_L_X + i * (cw4 + 3), L_COMP_Y, cw4, 16, comps[i],
                 false, s_hover == CTRL_COMP_0 + i, cyan, bdr, act_bg);
    }

    fill_rect(c, COL_L_X, L_LOAD_Y, COL_L_W, 56, card_bg);
    stroke_rect(c, COL_L_X, L_LOAD_Y, COL_L_W, 56, bdr);
    draw_text(c, COL_L_X + 6, L_LOAD_Y + 6,  "SANDBOX LOADOUT", gold);
    draw_text(c, COL_L_X + 6, L_LOAD_Y + 19, "LV 50  999 HP  99 MP", txt);
    draw_text(c, COL_L_X + 6, L_LOAD_Y + 31, "ALL 1/2/3 TECHS + ROCKS", green);
    draw_text(c, COL_L_X + 6, L_LOAD_Y + 43, "99X BATTLE ITEMS + GOLD STUD", dim);

    /* ---- RIGHT COLUMN: ENEMIES, AIDS, LIGHTING ---- */
    draw_text(c, COL_R_X, 32, "ENEMY / BOSS ENCOUNTER", cyan);

    const SandboxEncounter *enc = sandbox_encounter_at(sb_cfg.encounter_idx);
    render_picker(c, COL_R_X, R_ENC_Y, COL_R_W, 18, enc->label, !sb_cfg.custom_enemy_mode,
                  CTRL_ENC_PREV, CTRL_ENC_SEL, CTRL_ENC_NEXT, !sb_cfg.custom_enemy_mode ? gold : dim);

    /* Roster preview subtitle for curated encounter */
    char roster[40];
    roster[0] = '\0';
    for (unsigned i = 0; i < enc->count && i < SANDBOX_MAX_ENEMIES; i++) {
        char nm[16];
        sandbox_decode_enemy_name(enc->kinds[i], nm, sizeof nm);
        if (i > 0) strncat(roster, ", ", sizeof roster - strlen(roster) - 1);
        strncat(roster, nm, sizeof roster - strlen(roster) - 1);
    }
    roster[34] = '\0';
    draw_text(c, COL_R_X + 2, R_SUB_Y, roster, dim);

    char cnm[24], cbuf[36];
    sandbox_decode_enemy_name(sb_cfg.custom_enemy_id, cnm, sizeof cnm);
    snprintf(cbuf, sizeof cbuf, "%02X:%s", (unsigned)sb_cfg.custom_enemy_id, cnm);
    cbuf[24] = '\0';
    render_picker(c, COL_R_X, R_CUST_Y, COL_R_W, 16, cbuf, sb_cfg.custom_enemy_mode,
                  CTRL_CUST_PREV, CTRL_CUST_SEL, CTRL_CUST_NEXT, sb_cfg.custom_enemy_mode ? cyan : dim);

    draw_btn(c, COL_R_X, R_CNT_Y, 20, 16, "<", false, s_hover == CTRL_CNT_PREV, txt, bdr, act_bg);
    char qbuf[16];
    snprintf(qbuf, sizeof qbuf, "QTY:%u", (unsigned)sb_cfg.custom_enemy_count);
    fill_rect(c, COL_R_X + 22, R_CNT_Y, 58, 16, card_bg);
    stroke_rect(c, COL_R_X + 22, R_CNT_Y, 58, 16, sb_cfg.custom_enemy_mode ? cyan : bdr);
    draw_text_centered(c, COL_R_X + 22, R_CNT_Y + 5, 58, qbuf, sb_cfg.custom_enemy_mode ? cyan : dim);
    draw_btn(c, COL_R_X + 82, R_CNT_Y, 20, 16, ">", false, s_hover == CTRL_CNT_NEXT, txt, bdr, act_bg);
    draw_btn(c, COL_R_X + 108, R_CNT_Y, 49, 16, "ID -10", false, s_hover == CTRL_CUST_M10, dim, bdr, act_bg);
    draw_btn(c, COL_R_X + 161, R_CNT_Y, 49, 16, "ID +10", false, s_hover == CTRL_CUST_P10, dim, bdr, act_bg);

    draw_text(c, COL_R_X, 126, "BATTLE AIDS", cyan);
    int aw = (COL_R_W - 4) / 2;
    draw_btn(c, COL_R_X, R_AID0_Y, aw, 18, sb_cfg.god_mode ? "GOD/MP: ON" : "GOD/MP: OFF",
             sb_cfg.god_mode, s_hover == CTRL_GOD, sb_cfg.god_mode ? green : dim, sb_cfg.god_mode ? green : bdr, act_bg);
    draw_btn(c, COL_R_X + aw + 4, R_AID0_Y, aw, 18, sb_cfg.passive_foe ? "PASSIVE:ON" : "PASSIVE:OFF",
             sb_cfg.passive_foe, s_hover == CTRL_PASSIVE, sb_cfg.passive_foe ? cyan : dim, sb_cfg.passive_foe ? cyan : bdr, act_bg);
    draw_btn(c, COL_R_X, R_AID1_Y, aw, 18, sb_cfg.big_foe_hp ? "30K FOE:ON" : "30K FOE:OFF",
             sb_cfg.big_foe_hp, s_hover == CTRL_BIGHP, sb_cfg.big_foe_hp ? gold : dim, sb_cfg.big_foe_hp ? gold : bdr, act_bg);
    draw_btn(c, COL_R_X + aw + 4, R_AID1_Y, aw, 18, sb_cfg.fast_atb ? "FAST ATB:ON" : "FAST ATB:OF",
             sb_cfg.fast_atb, s_hover == CTRL_FASTATB, sb_cfg.fast_atb ? green : dim, sb_cfg.fast_atb ? green : bdr, act_bg);

    draw_text(c, COL_R_X, 184, "LIGHTING & PARTICLES", cyan);
    int lw = (COL_R_W - 6) / 3;
    LightingMode lm = settings_lighting();
    const char *lm_lbl = lm == LIGHTING_SMOOTH ? "L:SMOOTH" : lm == LIGHTING_PIXEL ? "L:PIXEL" : "L:OFF";
    bool part_on = settings_particles();
    draw_btn(c, COL_R_X + 0 * (lw + 3), R_LGT_Y, lw, 18, lm_lbl,
             lm != LIGHTING_OFF, s_hover == CTRL_LIGHT_MODE, lm != LIGHTING_OFF ? gold : dim, bdr, act_bg);
    draw_btn(c, COL_R_X + 1 * (lw + 3), R_LGT_Y, lw, 18, part_on ? "PART:ON" : "PART:OFF",
             part_on, s_hover == CTRL_PARTICLES, part_on ? green : dim, bdr, act_bg);
    draw_btn(c, COL_R_X + 2 * (lw + 3), R_LGT_Y, lw, 18, "F9 LIGHTS",
             lighting_editor_is_open(), s_hover == CTRL_LIGHT_ED, cyan, bdr, act_bg);

    /* Live Telemetry Box */
    fill_rect(c, COL_R_X, R_TEL_Y, COL_R_W, 42, card_bg);
    stroke_rect(c, COL_R_X, R_TEL_Y, COL_R_W, 42, bdr);
    if (in_btl) {
        SandboxEnemyStat st[3];
        int n = sandbox_battle_enemy_stats(st, 3);
        if (n == 0) {
            draw_text(c, COL_R_X + 6, R_TEL_Y + 16, "ALL ENEMIES DEFEATED", gold);
        } else {
            for (int i = 0; i < n; i++) {
                char ln[36];
                snprintf(ln, sizeof ln, "%-12.12s %5u/%5u", st[i].name, (unsigned)st[i].hp, (unsigned)st[i].hp_most);
                draw_text(c, COL_R_X + 6, R_TEL_Y + 5 + i * 11, ln, txt);
            }
        }
    } else {
        draw_text(c, COL_R_X + 6, R_TEL_Y + 8,  "PRESS START OR F6 TO FIGHT", green);
        draw_text(c, COL_R_X + 6, R_TEL_Y + 23, "F2 REOPENS MENU MID-BATTLE", dim);
    }

    /* ---- BOTTOM ACTION BAR ---- */
    int full_w = MENU_W - 24;
    if (in_btl) {
        int bw = (full_w - 6) / 2;
        draw_btn(c, 12, BOT_ACT_Y, bw, 22, "RESUME BATTLE [F2]", false, s_hover == CTRL_RESUME, cyan, cyan, act_bg);
        fill_rect(c, 12 + bw + 6, BOT_ACT_Y, bw, 22, s_hover == CTRL_START ? start_ht : start_bg);
        stroke_rect(c, 12 + bw + 6, BOT_ACT_Y, bw, 22, green);
        draw_text_centered(c, 12 + bw + 6, BOT_ACT_Y + 7, bw, "APPLY & RESTART [F6]", txt);

        int lw3 = (full_w - 8) / 3;
        draw_btn(c, 12 + 0 * (lw3 + 4), BOT_LIVE_Y, lw3, 18, "FULL ATB", false, s_hover == CTRL_ATB, green, bdr, act_bg);
        draw_btn(c, 12 + 1 * (lw3 + 4), BOT_LIVE_Y, lw3, 18, "HEAL ALL", false, s_hover == CTRL_HEAL, cyan, bdr, act_bg);
        draw_btn(c, 12 + 2 * (lw3 + 4), BOT_LIVE_Y, lw3, 18, "REFILL FOE", false, s_hover == CTRL_REFILL, gold, bdr, act_bg);
    } else {
        fill_rect(c, 12, BOT_ACT_Y, full_w, 26, s_hover == CTRL_START ? start_ht : start_bg);
        stroke_rect(c, 12, BOT_ACT_Y, full_w, 26, green);
        draw_text_centered(c, 12, BOT_ACT_Y + 9, full_w, "START FIGHT [ENTER / F6]", txt);
    }

    const char *hint = s_flash_frames > 0
        ? s_flash_msg
        : "[F2] SANDBOX MENU   [F6] RESTART   [F7] PART   [F8] LIGHT   [F9] EDITOR";
    draw_text_centered(c, 12, BOT_HINT_Y, full_w, hint, s_flash_frames > 0 ? green : dim);
}

static void render_hud(SbCanvas *c)
{
    u32 bg  = rgba(12, 16, 26, 210);
    u32 bdr = rgba(78, 98, 134, 235);
    u32 txt = rgba(234, 240, 250, 255);
    u32 hot = rgba(58, 78, 116, 245);
    u32 grn = rgba(112, 226, 140, 255);
    u32 cyn = rgba(94, 196, 245, 255);

    fill_rect(c, 0, 0, HUD_W, HUD_H, rgba(0, 0, 0, 0));

    fill_rect(c, 2, 2, 76, 18, s_hover == CTRL_HUD_MENU ? hot : bg);
    stroke_rect(c, 2, 2, 76, 18, cyn);
    draw_text_centered(c, 2, 7, 76, "[F2] MENU", txt);

    fill_rect(c, 82, 2, 72, 18, s_hover == CTRL_HUD_RESTART ? hot : bg);
    stroke_rect(c, 82, 2, 72, 18, grn);
    draw_text_centered(c, 82, 7, 72, "[F6] RETRY", grn);

    fill_rect(c, 158, 2, 62, 18, s_hover == CTRL_HUD_LIGHT ? hot : bg);
    stroke_rect(c, 158, 2, 62, 18, bdr);
    draw_text_centered(c, 158, 7, 62, "[F9] LGT", cyn);
}

void sandbox_ui_draw(void)
{
    if (s_open) {
        if (s_menu_img.id == 0) {
            s_menu_img = nshvc_image_create(MENU_W, MENU_H, NSHVC_IMAGE_RGBA);
            s_dirty = true;
        }
        if (s_dirty) {
            SbCanvas cv = { s_menu_px, MENU_W, MENU_H };
            render_menu(&cv);
            nshvc_image_write(s_menu_img, s_menu_px);
            s_dirty = false;
        }
        float ox, oy, sc;
        menu_rect_window(&ox, &oy, &sc);
        float w = (float)MENU_W * sc, h = (float)MENU_H * sc;
        float corners[6] = { ox, oy, ox + w, oy, ox, oy + h };
        nshvc_overlay_set(SB_OVERLAY_ID, s_menu_img, corners, 1.0f);
    } else {
        if (s_hud_img.id == 0) {
            s_hud_img = nshvc_image_create(HUD_W, HUD_H, NSHVC_IMAGE_RGBA);
            s_hud_dirty = true;
        }
        if (s_hud_dirty) {
            SbCanvas cv = { s_hud_px, HUD_W, HUD_H };
            render_hud(&cv);
            nshvc_image_write(s_hud_img, s_hud_px);
            s_hud_dirty = false;
        }
        float ox, oy, sc;
        hud_rect_window(&ox, &oy, &sc);
        float w = (float)HUD_W * sc, h = (float)HUD_H * sc;
        float corners[6] = { ox, oy, ox + w, oy, ox, oy + h };
        nshvc_overlay_set(SB_OVERLAY_ID, s_hud_img, corners, 0.92f);
    }
}
