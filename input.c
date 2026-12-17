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

static int is_running = 0;
static uint32_t pre_input_keys = 0;
static int mykey[KEY_MAX] = { 0 };
static pthread_t thread_id = { 0 };

//uint32_t key = 0;
//uint32_t global_enable_analog = 1;
//uint32_t analog_sensitivity_level = 4;
//button_repeat_state_type button_repeat_state = BUTTON_NOT_HELD;
//uint32_t button_repeat = 0;
//gui_action_type cursor_repeat = CURSOR_NONE;

static void* input_handler(void* pParam)
{
    int fd = -1;
    struct pollfd pfd = { 0 };
    struct input_event ev = { 0 };
    const char *path = "/dev/input/event1";

    debug("++\n");
    fd = open(path, O_RDONLY | O_NONBLOCK);
    if (fd < 0) {
        debug("failed to open %s\n", path);
        return NULL;
    }

    pfd.fd = fd;
    pfd.events = POLLIN;
    while (is_running) {
        if (poll(&pfd, 1, 100) <= 0) {
            continue;
        }

        while (read(fd, &ev, sizeof(struct input_event)) == sizeof(struct input_event)) {
            if ((ev.type == EV_KEY) && (ev.code < KEY_MAX) && (ev.value <= 1)) {
                mykey[ev.code] = !!ev.value;
                debug("code:%d, value:%d\n", ev.code, ev.value);
            }
        }
    }
    close(fd);
    debug("--\n");

    return NULL;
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

gui_action_type get_gui_input(void)
{
    static uint32_t pre_keys = 0;
    uint32_t cur_keys = 0;

    usleep(30000);

    if (mykey[MYKEY_UP])    cur_keys |= CURSOR_UP;
    if (mykey[MYKEY_DOWN])  cur_keys |= CURSOR_DOWN;
    if (mykey[MYKEY_LEFT])  cur_keys |= CURSOR_LEFT;
    if (mykey[MYKEY_RIGHT]) cur_keys |= CURSOR_RIGHT;
    if (mykey[MYKEY_A])     cur_keys |= CURSOR_SELECT;
    if (mykey[MYKEY_B])     cur_keys |= CURSOR_BACK;
    if (mykey[MYKEY_L1])    cur_keys |= CURSOR_L;
    if (mykey[MYKEY_R1])    cur_keys |= CURSOR_R;
    if (mykey[MYKEY_EXIT])  cur_keys |= CURSOR_EXIT;

    if (pre_keys ^ cur_keys) {
        pre_keys = cur_keys;
        debug("gui_cur_keys = 0x%x\n", cur_keys);
        return cur_keys;
    }

    return CURSOR_NONE;
}

uint32_t update_input(void)
{
    uint32_t cur_keys = 0;

    if (mykey[MYKEY_EXIT]) {
        quit();
    }
    else if (mykey[MYKEY_MENU]) {
        uint16_t *s = copy_screen();
        uint32_t r = menu(s);

        free(s);
        return r;
    }
    else if (mykey[MYKEY_QSAVE]) {
        char current_savestate_filename[512] = { 0 };
        uint16_t *current_screen = copy_screen();
        get_savestate_filename_noshot(savestate_slot, current_savestate_filename);
        save_state(current_savestate_filename, current_screen);
        free(current_screen);
    }
    else if (mykey[MYKEY_QLOAD]) {
        char current_savestate_filename[512] = { 0 };
        get_savestate_filename_noshot(savestate_slot, current_savestate_filename);
        load_state(current_savestate_filename);
        debug_on();

        return 1;
    }
    else {
        if (mykey[MYKEY_UP])     cur_keys |= BUTTON_UP;
        if (mykey[MYKEY_DOWN])   cur_keys |= BUTTON_DOWN;
        if (mykey[MYKEY_LEFT])   cur_keys |= BUTTON_LEFT;
        if (mykey[MYKEY_RIGHT])  cur_keys |= BUTTON_RIGHT;
        if (mykey[MYKEY_A])      cur_keys |= BUTTON_A;
        if (mykey[MYKEY_B])      cur_keys |= BUTTON_B;
        if (mykey[MYKEY_L1])     cur_keys |= BUTTON_L;
        if (mykey[MYKEY_R1])     cur_keys |= BUTTON_R;
        if (mykey[MYKEY_SELECT]) cur_keys |= BUTTON_SELECT;
        if (mykey[MYKEY_START])  cur_keys |= BUTTON_START;

        if (pre_input_keys ^ cur_keys) {
            trigger_key(cur_keys ^ pre_input_keys);
            pre_input_keys = cur_keys;
        }
    }

    io_registers[REG_P1] = (~pre_input_keys) & 0x3ff;

    return 0;
}

int init_input(void)
{
    debug("++\n");
    is_running = 1;
    pthread_create(&thread_id, NULL, input_handler, NULL);
    debug("--\n");
}

int quit_input(void)
{
    debug("++\n");
    is_running = 0;
    pthread_join(thread_id, NULL);
    debug("--\n");
}

void input_read_savestate(file_tag_type savestate_file)
{
    file_read_variable(savestate_file, pre_input_keys);
}

void input_write_mem_savestate(file_tag_type savestate_file)
{
    file_write_mem_variable(savestate_file, pre_input_keys);
}
/*
#define input_savestate_builder(type)                                                              \
    void input_##type##_savestate(file_tag_type savestate_file)                                    \
    {                                                                                              \
        file_##type##_variable(savestate_file, pre_input_keys);  \
    }

input_savestate_builder(read);
input_savestate_builder(write_mem);
*/
