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

#ifndef __INPUT_H__
#define __INPUT_H__

typedef enum {
    BUTTON_A        = 0x01,
    BUTTON_B        = 0x02,
    BUTTON_SELECT   = 0x04,
    BUTTON_START    = 0x08,
    BUTTON_RIGHT    = 0x10,
    BUTTON_LEFT     = 0x20,
    BUTTON_UP       = 0x40,
    BUTTON_DOWN     = 0x80,
    BUTTON_R        = 0x100,
    BUTTON_L        = 0x200,
    BUTTON_NONE     = 0x00
} input_buttons_type;

#define MYKEY_UP     119
#define MYKEY_DOWN   115
#define MYKEY_LEFT   97
#define MYKEY_RIGHT  100
#define MYKEY_A      108
#define MYKEY_B      107
#define MYKEY_SELECT 44
#define MYKEY_START  46
#define MYKEY_DEL    8
#define MYKEY_EXIT   13
#define MYKEY_L      113
#define MYKEY_R      101
#define MYKEY_RESET  8
#define MYKEY_ROM    32
#define MYKEY_QSAVE  49
#define MYKEY_QLOAD  48
#define MYKEY_FILTER 96

uint32_t update_input(void);
void input_read_savestate(file_tag_type savestate_file);
void input_write_mem_savestate(file_tag_type savestate_file);

#endif

