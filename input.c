// SPDX-License-Identifier: GPL-2.0-or-later

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <wchar.h>
#include <libgen.h>
#include <string.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <pthread.h>
#include <sys/time.h>
#include <linux/input.h>

#include "cpu.h"
#include "memory.h"
#include "video.h"
#include "input.h"
#include "sound.h"
#include "main.h"
#include "menu.h"
#include "zip.h"
#include "cheat.h"

extern mygba_t mygba;
extern myvideo_t myvideo;

static int trigger_key(uint32_t key)
{
    uint32_t p1_cnt = io_registers[REG_P1CNT];

    if ((p1_cnt >> 14) & 1) {
        uint32_t key_intersection = (p1_cnt & key) & 0x3ff;

        if (p1_cnt >> 15) {
            if (key_intersection == (p1_cnt & 0x3ff)) {
                raise_interrupt(IRQ_KEYPAD);
            }
        }
        else {
            if (key_intersection) {
                raise_interrupt(IRQ_KEYPAD);
            }
        }
    }

    return 0;
}

static uint32_t map_key(uint32_t k)
{
    switch (k) {
    case MYKEY_UP:
        return BUTTON_UP;
    case MYKEY_DOWN:
        return BUTTON_DOWN;
    case MYKEY_LEFT:
        return BUTTON_LEFT;
    case MYKEY_RIGHT:
        return BUTTON_RIGHT;
    case MYKEY_A:
        return BUTTON_A;
    case MYKEY_B:
        return BUTTON_B;
    case MYKEY_X:
        return BUTTON_R;
    case MYKEY_Y:
        return BUTTON_L;
    case MYKEY_L:
        return BUTTON_L;
    case MYKEY_R:
        return BUTTON_R;
    case MYKEY_SELECT:
        return BUTTON_SELECT;
    case MYKEY_START:
        return BUTTON_START;
    default:
        return 0;
    }
}

uint32_t update_input(void)
{
    SDL_Event e = { 0 };
    char buf[255] = { 0 };

    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_KEYDOWN:
            if (e.key.keysym.sym == MYKEY_EXIT) {
                quit_main();
            }
            else if (e.key.keysym.sym == MYKEY_MENU) {
                if (load_file(buf) != -1) {
                    if (load_gamepak(buf) == -1) {
                        quit_main();
                    }
                    reset_gba();
                    reg[CHANGED_PC_STATUS] = 1;
                    return 1;
                }
            }
            else if (e.key.keysym.sym == MYKEY_RESET) {
                reset_gba();
                reg[CHANGED_PC_STATUS] = 1;
            }
            else if (e.key.keysym.sym == MYKEY_QSAVE) {
                char f[255] = { 0 };
                uint16_t *s = copy_screen();

                myvideo.show_save_info = 100;
                make_save_path(f, sizeof(f), ".svs");
                save_state(f, s);
                free(s);

                f[0] = 0;
                get_shot_file(f);
                save_png(f);
            }
            else if (e.key.keysym.sym == MYKEY_QLOAD) {
                char f[255] = { 0 };

                myvideo.show_load_info = 100;
                make_save_path(f, sizeof(f), ".svs");
                load_state(f);
                return 1;
            }
            else if (e.key.keysym.sym == MYKEY_FILTER) {
                static int filter = 1;

                filter ^= 1;
                SDL_ChangeShaderCode(filter ? "LCD3X" : NULL);
                return 1;
            }
            else {
                mygba.key.cur_keys |= map_key(e.key.keysym.sym);
                trigger_key(mygba.key.cur_keys);
            }
            break;
        case SDL_KEYUP:
            mygba.key.cur_keys &= ~map_key(e.key.keysym.sym);
            break;
        }
    }
    io_registers[REG_P1] = (~mygba.key.cur_keys) & 0x3ff;

    return 0;
}

void input_read_savestate(FILE *f)
{
    fread(&mygba.key.cur_keys, 1, sizeof(mygba.key.cur_keys), f);
}

void input_write_mem_savestate(FILE *f)
{
    memcpy(write_mem_ptr, &mygba.key.cur_keys, sizeof(mygba.key.cur_keys));
    write_mem_ptr += sizeof(mygba.key.cur_keys);
}
