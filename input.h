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

typedef enum {
    BUTTON_ID_UP,
    BUTTON_ID_DOWN,
    BUTTON_ID_LEFT,
    BUTTON_ID_RIGHT,
    BUTTON_ID_A,
    BUTTON_ID_B,
    BUTTON_ID_L,
    BUTTON_ID_R,
    BUTTON_ID_START,
    BUTTON_ID_SELECT,
    BUTTON_ID_MENU,
    BUTTON_ID_FASTFORWARD,
    BUTTON_ID_LOADSTATE,
    BUTTON_ID_SAVESTATE,
    BUTTON_ID_RAPIDFIRE_A,
    BUTTON_ID_RAPIDFIRE_B,
    BUTTON_ID_RAPIDFIRE_L,
    BUTTON_ID_RAPIDFIRE_R,
    BUTTON_ID_VOLUP,
    BUTTON_ID_VOLDOWN,
    BUTTON_ID_FPS,
    BUTTON_ID_NONE
} input_buttons_id_type;

typedef enum {
    CURSOR_UP     = 0x01,
    CURSOR_DOWN   = 0x02,
    CURSOR_LEFT   = 0x04,
    CURSOR_RIGHT  = 0x08,
    CURSOR_SELECT = 0x10,
    CURSOR_BACK   = 0x20,
    CURSOR_EXIT   = 0x40,
    CURSOR_L      = 0x80,
    CURSOR_R      = 0x100,
    CURSOR_NONE   = 0
} gui_action_type;

#define MYKEY_UP        17
#define MYKEY_DOWN      31
#define MYKEY_LEFT      30
#define MYKEY_RIGHT     32
#define MYKEY_A         38
#define MYKEY_B         37
#define MYKEY_X         24
#define MYKEY_Y         23
#define MYKEY_SELECT    51
#define MYKEY_START     52
#define MYKEY_EXIT      28
#define MYKEY_L1        16
#define MYKEY_R1        18
#define MYKEY_QSAVE     3
#define MYKEY_QLOAD     11
#define MYKEY_MENU      57

int init_input(void);
int quit_input(void);
uint32_t update_input();
gui_action_type get_gui_input(void);

void input_read_savestate(file_tag_type savestate_file);
void input_write_mem_savestate(file_tag_type savestate_file);

#endif

