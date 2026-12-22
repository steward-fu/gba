// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef __VIDEO_H__
#define __VIDEO_H__

#define FONT_FILE_SIZE 20
#define FONT_INFO_SIZE 10

int init_video(void);
int quit_video(void);
void update_scanline(void);
void update_screen(void);
void clear_screen(uint16_t color);
void blit_to_screen(uint16_t *src, uint32_t w, uint32_t h, uint32_t x, uint32_t y);
uint16_t *copy_screen(void);
void flip_screen(void);
void video_write_mem_savestate(FILE *savestate_file);
void video_read_savestate(FILE *savestate_file);

extern uint32_t frame_speed;

extern int32_t affine_reference_x[2];
extern int32_t affine_reference_y[2];

typedef void (*tile_render_function)(uint32_t layer_number, uint32_t start, uint32_t end, void *dest_ptr);
typedef void (*bitmap_render_function)(uint32_t start, uint32_t end, void *dest_ptr);

typedef struct {
    tile_render_function normal_render_base;
    tile_render_function normal_render_transparent;
    tile_render_function alpha_render_base;
    tile_render_function alpha_render_transparent;
    tile_render_function color16_render_base;
    tile_render_function color16_render_transparent;
    tile_render_function color32_render_base;
    tile_render_function color32_render_transparent;
} tile_layer_render_struct;

typedef struct {
    bitmap_render_function normal_render;
} bitmap_layer_render_struct;

#endif
