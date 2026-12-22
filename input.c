/*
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

#include <stdio.h>
#include <stdlib.h>
#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include <pthread.h>
#include <linux/input.h>

#include "common.h"

extern int show_qsave_info;
extern int show_qload_info;

static uint32_t cur_keys = 0;

int SDL_ChangeShaderCode(const char *n);

#define COLOR_BG color16(0, 0, 0)

#define color16(red, green, blue) (red << 11) | (green << 5) | blue


#define COLOR_ROM_INFO color16(22, 36, 26)
#define COLOR_ACTIVE_ITEM color16(31, 63, 31)
#define COLOR_INACTIVE_ITEM color16(13, 40, 18)
#define COLOR_FRAMESKIP_BAR color16(15, 31, 31)
#define COLOR_HELP_TEXT color16(16, 40, 24)

uint32_t savestate_slot = 0;

void get_savestate_filename(uint32_t slot, char *name_buffer)
{
    char savestate_ext[16];

    sprintf(savestate_ext, "%d.svs", slot);
    make_rpath(name_buffer, 512, savestate_ext);
}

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

uint32_t map_key(uint32_t k)
{
    switch (k) {
    case MYKEY_UP:     return BUTTON_UP;
    case MYKEY_DOWN:   return BUTTON_DOWN;
    case MYKEY_LEFT:   return BUTTON_LEFT;
    case MYKEY_RIGHT:  return BUTTON_RIGHT;
    case MYKEY_A:      return BUTTON_A;
    case MYKEY_B:      return BUTTON_B;
    case MYKEY_L:      return BUTTON_L;
    case MYKEY_R:      return BUTTON_R;
    case MYKEY_SELECT: return BUTTON_SELECT;
    case MYKEY_START:  return BUTTON_START;
    default:           return 0;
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
            else if (e.key.keysym.sym == MYKEY_ROM) {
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
                char current_savestate_filename[512] = { 0 };
                uint16_t *current_screen = copy_screen();

                show_qsave_info = 100;
                get_savestate_filename(savestate_slot, current_savestate_filename);
                save_state(current_savestate_filename, current_screen);
                free(current_screen);
            }
            else if (e.key.keysym.sym == MYKEY_QLOAD) {
                char current_savestate_filename[512] = { 0 };

                show_qload_info = 100;
                get_savestate_filename(savestate_slot, current_savestate_filename);
                load_state(current_savestate_filename);
                return 1;
            }
            else if (e.key.keysym.sym == MYKEY_FILTER) {
                static int filter = 1;

                filter ^= 1;
                SDL_ChangeShaderCode(filter ? "LCD3X" : NULL);
                return 1;
            }
            else {
                cur_keys |= map_key(e.key.keysym.sym);
                trigger_key(cur_keys);
            }
            break;
        case SDL_KEYUP:
            cur_keys &= ~map_key(e.key.keysym.sym);
            break;
        default:
            break;
        }
    }
    io_registers[REG_P1] = (~cur_keys) & 0x3ff;

    return 0;
}

void input_read_savestate(FILE *savestate_file)
{
    file_read_variable(savestate_file, cur_keys);
}

void input_write_mem_savestate(FILE *savestate_file)
{
    file_write_mem_variable(savestate_file, cur_keys);
}

