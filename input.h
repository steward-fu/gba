// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef __INPUT_H__
#define __INPUT_H__

typedef enum {
    BUTTON_A = 0x01,
    BUTTON_B = 0x02,
    BUTTON_SELECT = 0x04,
    BUTTON_START = 0x08,
    BUTTON_RIGHT = 0x10,
    BUTTON_LEFT = 0x20,
    BUTTON_UP = 0x40,
    BUTTON_DOWN = 0x80,
    BUTTON_R = 0x100,
    BUTTON_L = 0x200,
    BUTTON_NONE = 0x00
} input_buttons_type;

#define MYKEY_UP 119
#define MYKEY_DOWN 115
#define MYKEY_LEFT 97
#define MYKEY_RIGHT 100
#define MYKEY_A 108
#define MYKEY_B 107
#define MYKEY_X 111
#define MYKEY_Y 105
#define MYKEY_SELECT 44
#define MYKEY_START 46
#define MYKEY_DEL 8
#define MYKEY_EXIT 306
#define MYKEY_L 113
#define MYKEY_R 101
#define MYKEY_RESET 8
#define MYKEY_MENU 32
#define MYKEY_QSAVE 49
#define MYKEY_QLOAD 48
#define MYKEY_FILTER 96

typedef struct {
    uint32_t cur_keys;
} mykey_t;

uint32_t update_input(void);
void input_read_savestate(FILE *savestate_file);
void input_write_mem_savestate(FILE *savestate_file);

#endif
