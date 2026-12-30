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

static int input_fd = -1;

/*
 * Read one key event from the keyboard (non-blocking).
 * Returns 1 with *code (KEY_xxx) and *pressed (1 = down, 0 = up), or 0 if
 * there is no event. Auto-repeat events are skipped.
 */
int read_key(int *code, int *pressed)
{
    struct input_event ev;

    if (input_fd < 0) {
        input_fd = open(INPUT_DEV, O_RDONLY | O_NONBLOCK);
        if (input_fd < 0) {
            static int warned = 0;

            if (!warned) {
                warned = 1;
                error("failed to open %s\n", INPUT_DEV);
            }
            return 0;
        }
    }

    while (read(input_fd, &ev, sizeof(ev)) == sizeof(ev)) {
        if ((ev.type == EV_KEY) && (ev.value <= 1)) {
            *code = ev.code;
            *pressed = ev.value;
            return 1;
        }
    }
    return 0;
}

void quit_input(void)
{
    if (input_fd >= 0) {
        close(input_fd);
        input_fd = -1;
    }
}

uint32_t update_input(void)
{
    int code = 0;
    int pressed = 0;
    char buf[255] = { 0 };

    while (read_key(&code, &pressed)) {
        if (pressed) {
            if (code == MYKEY_EXIT) {
                quit_main();
            }
            else if (code == MYKEY_MENU) {
                if (load_file(buf) != -1) {
                    if (load_gamepak(buf) == -1) {
                        quit_main();
                    }
                    reset_gba();
                    reg[CHANGED_PC_STATUS] = 1;
                    return 1;
                }
            }
            else if (code == MYKEY_RESET) {
                reset_gba();
                reg[CHANGED_PC_STATUS] = 1;
            }
            else if (code == MYKEY_QSAVE) {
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
            else if (code == MYKEY_QLOAD) {
                char f[255] = { 0 };

                myvideo.show_load_info = 100;
                make_save_path(f, sizeof(f), ".svs");
                load_state(f);
                return 1;
            }
            else if (code == MYKEY_FILTER) {
                static int filter = 1;

                filter ^= 1;
                gfx_set_shader(filter ? "LCD3X" : NULL);
                return 1;
            }
            else if (code == MYKEY_VOL_ADD) {
                sound_volume_up();
            }
            else if (code == MYKEY_VOL_DEC) {
                sound_volume_down();
            }
            else {
                mygba.key.cur_keys |= map_key(code);
                trigger_key(mygba.key.cur_keys);
            }
        }
        else {
            mygba.key.cur_keys &= ~map_key(code);
        }
    }
    io_registers[REG_P1] = (~mygba.key.cur_keys) & 0x3ff;

    return 0;
}

