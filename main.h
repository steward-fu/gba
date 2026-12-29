// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef __MAIN_H__
#define __MAIN_H__

#include "sound.h"

#define RES_PATH "res"
#define SHOT_PATH "shot"
#define QSAVE_PATH "save"
#define GBA_CFG_FILE "mygba.cfg"
#define error(...) printf(__VA_ARGS__);

#define stdio_file_open_read "rb"
#define stdio_file_open_write "wb"

#define address8(base, offset) *((uint8_t *)((uint8_t *)base + (offset)))
#define address16(base, offset) *((uint16_t *)((uint8_t *)base + (offset)))
#define address32(base, offset) *((uint32_t *)((uint8_t *)base + (offset)))

#define u32_to_fp16_16(value) ((value) << 16)
#define fp8_24_fractional_part(value) ((value) & 0xffffff)
#define fp16_16_to_float(value) (float)((value) / 65536.0)
#define fp16_16_to_u32(value) ((value) >> 16)
#define fp16_16_fractional_part(value) ((value) & 0xffff)
#define float_to_fp16_16(value) (uint32_t)((value) * 65536.0)
#define float_to_fp8_24(value) (uint32_t)((value) * 16777216.0)
#define fixed_div(numerator, denominator, bits) (((numerator * (1 << bits)) + (denominator / 2)) / denominator)

#define file_open(filename_tag, filename, mode) FILE *filename_tag = fopen(filename, stdio_file_open_##mode)
#define file_check_valid(filename_tag) (filename_tag)
#define file_close(filename_tag) fclose(filename_tag)
#define file_read(filename_tag, buffer, size) fread(buffer, 1, size, filename_tag)
#define file_write(filename_tag, buffer, size) fwrite(buffer, 1, size, filename_tag)
#define file_seek(filename_tag, offset, type) fseek(filename_tag, offset, type)
#define file_read_variable(filename_tag, variable) file_read(filename_tag, &variable, sizeof(variable))
#define file_write_variable(filename_tag, variable) file_write(filename_tag, &variable, sizeof(variable))
#define file_read_array(filename_tag, array) file_read(filename_tag, array, sizeof(array))
#define file_write_array(filename_tag, array) file_write(filename_tag, array, sizeof(array))

#define file_write_mem(filename_tag, buffer, size)                                                                                                                                                     \
    {                                                                                                                                                                                                  \
        memcpy(write_mem_ptr, buffer, size);                                                                                                                                                           \
        write_mem_ptr += size;                                                                                                                                                                         \
    }

#define file_write_mem_array(filename_tag, array) file_write_mem(filename_tag, array, sizeof(array))
#define file_write_mem_variable(filename_tag, variable) file_write_mem(filename_tag, &variable, sizeof(variable))

int init_main(void);
int quit_main(void);
void reset_gba(void);
uint32_t update_gba(void);
void delay_us(uint32_t us_count);
void get_ticks_us(uint64_t *tick_return);
void game_name_ext(char *src, char *buffer, char *extension);
void main_write_mem_savestate(FILE *savestate_file);
void main_read_savestate(FILE *savestate_file);
uint32_t file_length(char *dummy, FILE *fp);
void change_ext(const char *src, char *buffer, const char *extension);
void make_rpath(char *buff, size_t size, const char *ext);
void flush_cache(void *start, uint32_t size);
int SDL_ChangeShaderCode(const char *n);

#endif
