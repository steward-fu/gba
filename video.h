/* gameplaySP
 *
 * Copyright (C) 2006 Exophase <exophase@gmail.com>
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA
 */

#ifndef VIDEO_H
#define VIDEO_H

void update_scanline();
void update_screen();
void init_video();
void video_resolution_large();
void video_resolution_small();
void print_string(const char *str, uint16_t fg_color, uint16_t bg_color, uint32_t x, uint32_t y);
void print_string_pad(const char *str, uint16_t fg_color, uint16_t bg_color, uint32_t x, uint32_t y, uint32_t pad);
void print_string_ext(const char *str, uint16_t fg_color, uint16_t bg_color, uint32_t x, uint32_t y, void *_dest_ptr,
                      uint32_t pitch, uint32_t pad, uint32_t h_offset, uint32_t height);
void clear_screen(uint16_t color);
void blit_to_screen(uint16_t *src, uint32_t w, uint32_t h, uint32_t x, uint32_t y);
uint16_t *copy_screen();
void flip_screen();
void video_write_mem_savestate(file_tag_type savestate_file);
void video_read_savestate(file_tag_type savestate_file);

void debug_screen_clear();
void debug_screen_start();
void debug_screen_end();
void debug_screen_printf(const char *format, ...);
void debug_screen_printl(const char *format, ...);
void debug_screen_newline(uint32_t count);
void debug_screen_update();

extern uint32_t frame_speed;

extern uint32_t resolution_width, resolution_height;

extern int32_t affine_reference_x[2];
extern int32_t affine_reference_y[2];

typedef void (*tile_render_function)(uint32_t layer_number, uint32_t start, uint32_t end, void *dest_ptr);
typedef void (*bitmap_render_function)(uint32_t start, uint32_t end, void *dest_ptr);

typedef struct
{
    tile_render_function normal_render_base;
    tile_render_function normal_render_transparent;
    tile_render_function alpha_render_base;
    tile_render_function alpha_render_transparent;
    tile_render_function color16_render_base;
    tile_render_function color16_render_transparent;
    tile_render_function color32_render_base;
    tile_render_function color32_render_transparent;
} tile_layer_render_struct;

typedef struct
{
    bitmap_render_function normal_render;
} bitmap_layer_render_struct;

typedef enum
{
    unscaled,
    scaled_aspect,
#ifdef POLLUX_BUILD
    unscaled_rot,
    scaled_aspect_rot,
#elif defined(GP2X_BUILD)
    fullscreen,
    scaled_aspect_sw,
#else
    fullscreen,
#endif
} video_scale_type;

typedef enum
{
    filter_nearest,
    filter_bilinear
} video_filter_type;

typedef enum
{
    filter2_none,
    filter2_scale2x,
    filter2_scale3x,
    filter2_eagle2x,
} video_filter_type2;

extern video_scale_type screen_scale;
extern video_scale_type current_scale;
extern video_filter_type screen_filter;
extern video_filter_type2 screen_filter2;

void set_gba_resolution(video_scale_type scale);

#endif
