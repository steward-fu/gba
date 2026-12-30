// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef __MAIN_H__
#define __MAIN_H__

#include "cpu.h"
#include "jit.h"
#include "timer.h"
#include "input.h"
#include "sound.h"
#include "memory.h"

#define RES_PATH "res"
#define SHOT_PATH "shot"
#define SAVE_PATH "save"
#define CFG_FILE "mygba.cfg"
#define error(fmt, ...) printf("[ERROR] %s, " fmt, __func__, ##__VA_ARGS__)

#define address8(base, offset) *((uint8_t *)((uint8_t *)base + (offset)))
#define address16(base, offset) *((uint16_t *)((uint8_t *)base + (offset)))
#define address32(base, offset) *((uint32_t *)((uint8_t *)base + (offset)))

#define u32_to_fp16_16(value) ((value) << 16)
#define fp8_24_fractional_part(value) ((value) & 0xffffff)
#define fp16_16_to_u32(value) ((value) >> 16)
#define fp16_16_to_float(value) (float)((value) / 65536.0)
#define fp16_16_fractional_part(value) ((value) & 0xffff)
#define float_to_fp16_16(value) (uint32_t)((value) * 65536.0)
#define float_to_fp8_24(value) (uint32_t)((value) * 16777216.0)
#define fixed_div(numerator, denominator, bits) (((numerator * (1 << bits)) + (denominator / 2)) / denominator)

typedef struct {
    int video_cnt;
    uint32_t exe_cycles;
    uint32_t cpu_ticks;

    mycpu_t cpu;
    myjit_t jit;
    mymem_t mem;
    mykey_t key;
    mysnd_t snd;
    mytimer_t timer[4];
} mygba_t;

extern char home[255];

int init_main(void);
int quit_main(void);
int reset_gba(void);
int change_ext(const char *src, char *buf, const char *ext);
int make_save_path(char *buf, size_t size, const char *ext);

uint32_t update_gba(void);

#endif
