// SPDX-License-Identifier: GPL-2.0-or-later
//
// Minimal graphics layer for mygba on xt897 (Sailfish OS), replacing SDL:
//   - Wayland + EGL/GLES2 output (rotated to the 540x960 portrait panel,
//     scaled, optional LCD shaders), triple buffered, vsync
//   - 16bpp (RGB565) and 32bpp (bytes R,G,B,A) software surfaces
//   - PNG loading (libpng) and TrueType text (FreeType)
//
// Environment (same names as the old SDL sfos driver):
//   SFOS_BLUR=1      linear filtering instead of nearest
//   SFOS_STRETCH=1   non-integer scaling to fill the panel
//   SFOS_VSYNC=0     do not wait for the frame to be drawn in gfx_flip()
//   SFOS_PRIORITY    nice value (-20..0), "fifo", or "0"/"off"

#ifndef __GFX_H__
#define __GFX_H__

#include <stdint.h>

typedef struct {
    int16_t x;
    int16_t y;
    uint16_t w;
    uint16_t h;
} gfx_rect_t;

typedef struct {
    int w;
    int h;
    int bpp;            // 16 = RGB565, 32 = bytes R,G,B,A
    int pitch;          // bytes per line
    void *pixels;
    int has_alpha;      // 32bpp: use the per-pixel alpha when blitting
    uint8_t alpha;      // surface alpha (255 = opaque)
    int own_pixels;
} gfx_surface_t;

typedef struct gfx_font gfx_font_t;

int gfx_init(void);
void gfx_quit(void);

// Screen: returns the 16bpp screen surface; its pixels change on every flip
gfx_surface_t *gfx_set_mode(int w, int h);
void gfx_flip(gfx_surface_t *screen);
int gfx_set_shader(const char *name);   // NULL, "LCD1X" or "LCD3X"

gfx_surface_t *gfx_create_surface(int w, int h, int bpp);
void gfx_free_surface(gfx_surface_t *s);
uint32_t gfx_map_rgb(const gfx_surface_t *s, uint8_t r, uint8_t g, uint8_t b);
void gfx_fill_rect(gfx_surface_t *dst, const gfx_rect_t *rt, uint32_t color);
void gfx_blit(const gfx_surface_t *src, const gfx_rect_t *srt, gfx_surface_t *dst, const gfx_rect_t *drt);
void gfx_stretch(const gfx_surface_t *src, gfx_surface_t *dst);
gfx_surface_t *gfx_load_png(const char *path);

gfx_font_t *gfx_open_font(const char *path, int size);
void gfx_close_font(gfx_font_t *font);
int gfx_text_size(gfx_font_t *font, const char *utf8, int *w, int *h);
gfx_surface_t *gfx_render_text(gfx_font_t *font, const char *utf8, uint8_t r, uint8_t g, uint8_t b);

#endif
