/*
 * dev_ui_canvas.c: software RGBA canvas primitives, 5x7 bitmap font,
 * and floating FPS/render-time badge for the lighting editor overlay.
 */
#include <stdio.h>
#include <string.h>

#include "lighting/dev_ui_internal.h"
#include "nshvc/nshvc.h"

/* Compact 5x7 uppercase + digits + punctuation bitmap font. */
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
        { '_', { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F } },
        { '+', { 0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00 } },
        { '/', { 0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10 } },
        { '<', { 0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02 } },
        { '>', { 0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08 } },
        { '[', { 0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E } },
        { ']', { 0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E } },
        { '(', { 0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02 } },
        { ')', { 0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08 } },
        { '\'', { 0x04, 0x04, 0x08, 0x00, 0x00, 0x00, 0x00 } },
        { '!', { 0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04 } },
        { '|', { 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 } },
        { ',', { 0x00, 0x00, 0x00, 0x00, 0x04, 0x04, 0x08 } },
        { '=', { 0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00 } },
        { '&', { 0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D } }
    };

    if (c >= 'a' && c <= 'z') {
        c = (char)(c - 'a' + 'A');
    }
    for (size_t i = 0; i < sizeof font / sizeof font[0]; i++) {
        if (font[i].ch == c) {
            return font[i].rows;
        }
    }
    return blank;
}

void dev_canvas_fill(DevCanvas *c, int x, int y, int w, int h, u32 col)
{
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > c->w ? c->w : x + w;
    int y1 = y + h > c->h ? c->h : y + h;
    for (int py = y0; py < y1; py++) {
        u32 *row = &c->pixels[py * c->w];
        for (int px = x0; px < x1; px++) {
            row[px] = col;
        }
    }
}

void dev_canvas_stroke(DevCanvas *c, int x, int y, int w, int h, u32 col)
{
    dev_canvas_fill(c, x, y, w, 1, col);
    dev_canvas_fill(c, x, y + h - 1, w, 1, col);
    dev_canvas_fill(c, x, y, 1, h, col);
    dev_canvas_fill(c, x + w - 1, y, 1, h, col);
}

void dev_canvas_text(DevCanvas *c, int x, int y, const char *s, u32 col)
{
    for (; *s != '\0'; s++, x += 6) {
        const u8 *rows = glyph5x7(*s);
        for (int r = 0; r < 7; r++) {
            int py = y + r;
            if (py < 0 || py >= c->h) {
                continue;
            }
            u8 bits = rows[r];
            for (int col_i = 0; col_i < 5; col_i++) {
                if ((bits & (0x10 >> col_i)) != 0) {
                    int px = x + col_i;
                    if (px >= 0 && px < c->w) {
                        c->pixels[py * c->w + px] = col;
                    }
                }
            }
        }
    }
}

void dev_canvas_text_centered(DevCanvas *c, int x, int y, int w, const char *s, u32 col)
{
    int tw = (int)strlen(s) * 6 - 1;
    if (tw < 0) {
        tw = 0;
    }
    dev_canvas_text(c, x + (w - tw) / 2, y, s, col);
}

/* ---- Floating FPS & render-time badge ---- */

static nshvc_image fps_img;
static u32 fps_pixels[FPS_W * FPS_H];
static double fps_window_start = -1.0;
static int fps_window_frames = 0;
static bool fps_has_sample = false;
static float fps_value = 60.0f;
static float fps_render_ms = 0.0f;
static bool fps_dirty = true;

void dev_fps_tick(void)
{
    double now = nshvc_seconds();
    fps_window_frames++;
    if (fps_window_start < 0.0 || now < fps_window_start) {
        fps_window_start = now;
        return;
    }
    double dt = now - fps_window_start;
    if (dt >= 0.25) {
        float raw = dev_clampf((float)((double)fps_window_frames / dt), 0.0f, 999.0f);
        fps_value = fps_has_sample ? (fps_value * 0.35f + raw * 0.65f) : raw;
        fps_has_sample = true;
        nshvc_profile pf = nshvc_profile_frame();
        fps_render_ms = dev_clampf((float)pf.render_ms, 0.0f, 999.9f);
        fps_window_start = now;
        fps_window_frames = 0;
        fps_dirty = true;
    }
}

static void render_fps_badge(void)
{
    DevCanvas c = { fps_pixels, FPS_W, FPS_H };
    u32 bg     = dev_rgba(14, 18, 28, 228);
    u32 border = dev_rgba(76, 94, 128, 240);
    u32 txt    = dev_rgba(234, 240, 250, 255);
    u32 dim    = dev_rgba(156, 172, 198, 255);
    u32 col    = fps_value >= 55.0f ? dev_rgba(110, 224, 138, 255)
               : fps_value >= 30.0f ? dev_rgba(255, 196, 96, 255)
               :                      dev_rgba(240, 108, 96, 255);

    dev_canvas_fill(&c, 0, 0, FPS_W, FPS_H, bg);
    dev_canvas_stroke(&c, 0, 0, FPS_W, FPS_H, border);
    dev_canvas_fill(&c, 6, 7, 4, 4, col);

    char fbuf[16];
    snprintf(fbuf, sizeof fbuf, "%4.1f FPS", fps_value);
    dev_canvas_text(&c, 14, 6, fbuf, col);

    char rbuf[20];
    snprintf(rbuf, sizeof rbuf, "| %4.1fMS RND", fps_render_ms);
    dev_canvas_text(&c, 72, 6, rbuf, fps_render_ms > 12.0f ? txt : dim);
}

void dev_fps_draw(float panel_x, float panel_y, float panel_h_win, float scale)
{
    if (fps_img.id == 0) {
        fps_img = nshvc_image_create(FPS_W, FPS_H, NSHVC_IMAGE_RGBA);
        fps_dirty = true;
    }
    if (fps_dirty) {
        render_fps_badge();
        nshvc_image_write(fps_img, fps_pixels);
        fps_dirty = false;
    }
    nshvc_display d = nshvc_display_info();
    float fw = (float)FPS_W * scale;
    float fh = (float)FPS_H * scale;
    float fx = panel_x;
    float fy = panel_y + panel_h_win + 6.0f * scale;
    if (d.height > 0 && fy + fh > (float)d.height - 6.0f) {
        fy = (float)d.height - fh - 6.0f;
        if (fy < 4.0f) {
            fy = 4.0f;
        }
    }
    float corners[6] = { fx, fy, fx + fw, fy, fx, fy + fh };
    nshvc_overlay_set(DEV_FPS_OVERLAY_ID, fps_img, corners, 1.0f);
}

void dev_fps_hide(void)
{
    nshvc_overlay_set(DEV_FPS_OVERLAY_ID, (nshvc_image){ 0 }, NULL, 0.0f);
}
