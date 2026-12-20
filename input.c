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
#include "font.h"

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

u32 savestate_slot = 0;

void get_savestate_snapshot(char *savestate_filename)
{
    u16 snapshot_buffer[240 * 160];
    char savestate_timestamp_string[80];

    file_open(savestate_file, savestate_filename, read);

    if (file_check_valid(savestate_file))
    {
        const char weekday_strings[7][11] = {"Sunday",   "Monday", "Tuesday", "Wednesday",
                                             "Thursday", "Friday", "Saturday"};
        time_t savestate_time_flat;
        struct tm *current_time;
        file_read_array(savestate_file, snapshot_buffer);
        file_read_variable(savestate_file, savestate_time_flat);

        file_close(savestate_file);

        current_time = localtime(&savestate_time_flat);
        sprintf(savestate_timestamp_string, "%s  %02d/%02d/%04d  %02d:%02d:%02d                ",
                weekday_strings[current_time->tm_wday], current_time->tm_mon + 1,
                current_time->tm_mday, current_time->tm_year + 1900, current_time->tm_hour,
                current_time->tm_min, current_time->tm_sec);

        savestate_timestamp_string[40] = 0;
        print_string(savestate_timestamp_string, COLOR_HELP_TEXT, COLOR_BG, 10, 40);
    }
    else
    {
        memset(snapshot_buffer, 0, 240 * 160 * 2);
        print_string_ext("No savestate in this slot.", 0xFFFF, 0x0000, 15, 75, snapshot_buffer, 240,
                         0, 0, FONT_HEIGHT);
        print_string("---------- --/--/---- --:--:--          ", COLOR_HELP_TEXT, COLOR_BG, 10, 40);
    }

    blit_to_screen(snapshot_buffer, 240, 160, 230, 40);
}

void get_savestate_filename_noshot(u32 slot, char *name_buffer)
{
    char savestate_ext[16];

    sprintf(savestate_ext, "%d.svs", slot);
    make_rpath(name_buffer, 512, savestate_ext);
}

void get_savestate_filename(u32 slot, char *name_buffer)
{
    get_savestate_filename_noshot(slot, name_buffer);
    get_savestate_snapshot(name_buffer);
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
                quit();
            }
            else if (e.key.keysym.sym == MYKEY_ROM) {
                if (load_file(buf) != -1) {
                    if (load_gamepak(buf) == -1) {
                        quit();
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
                get_savestate_filename_noshot(savestate_slot, current_savestate_filename);
                save_state(current_savestate_filename, current_screen);
                free(current_screen);
            }
            else if (e.key.keysym.sym == MYKEY_QLOAD) {
                char current_savestate_filename[512] = { 0 };

                show_qload_info = 100;
                get_savestate_filename_noshot(savestate_slot, current_savestate_filename);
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

void input_read_savestate(file_tag_type savestate_file)
{
    file_read_variable(savestate_file, cur_keys);
}

void input_write_mem_savestate(file_tag_type savestate_file)
{
    file_write_mem_variable(savestate_file, cur_keys);
}

