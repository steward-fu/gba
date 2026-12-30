// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef __INPUT_H__
#define __INPUT_H__

#include <stdint.h>
#include <linux/input.h>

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

// evdev key codes (linux/input.h) of the xt897 keyboard, read from INPUT_DEV
#define INPUT_DEV       "/dev/input/event1"

#define MYKEY_UP        KEY_W
#define MYKEY_DOWN      KEY_S
#define MYKEY_LEFT      KEY_A
#define MYKEY_RIGHT     KEY_D
#define MYKEY_A         KEY_L
#define MYKEY_B         KEY_K
#define MYKEY_X         KEY_O
#define MYKEY_Y         KEY_I
#define MYKEY_SELECT    KEY_COMMA
#define MYKEY_START     KEY_DOT
#define MYKEY_DEL       KEY_BACKSPACE
#define MYKEY_EXIT      KEY_LEFTCTRL
#define MYKEY_L         KEY_Q
#define MYKEY_R         KEY_E
#define MYKEY_RESET     KEY_BACKSPACE
#define MYKEY_MENU      KEY_SPACE
#define MYKEY_QSAVE     KEY_1
#define MYKEY_QLOAD     KEY_0
#define MYKEY_FILTER    KEY_GRAVE
#define MYKEY_VOL_ADD   KEY_UP
#define MYKEY_VOL_DEC   KEY_DOWN

typedef struct {
    uint32_t cur_keys;
} mykey_t;

uint32_t update_input(void);
int read_key(int *code, int *pressed);
void quit_input(void);

#endif
