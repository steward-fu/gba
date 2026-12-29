// SPDX-License-Identifier: GPL-2.0-or-later

#include <time.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <stdarg.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/syscall.h>

#include "cpu.h"
#include "main.h"
#include "menu.h"
#include "timer.h"
#include "video.h"
#include "input.h"
#include "sound.h"
#include "cheat.h"
#include "memory.h"

extern mysnd_t mysnd;
extern uint32_t cpu_ticks;
extern uint32_t frame_ticks;
extern uint32_t execute_cycles;
//extern frameskip_type current_frameskip_type;
extern uint32_t frameskip_value;
extern uint32_t random_skip;
extern uint32_t global_cycles_per_instruction;
extern uint32_t skip_next_frame;
extern uint64_t base_timestamp;
extern char main_path[255];
extern uint32_t clock_speed;


timer_type timer[4] = { 0 };

static int adjust_sound_buffer(int timer_number, int channel, uint32_t buffer_adjust)
{
    if (timer[timer_number].direct_sound_channels & (1 << channel)) {
        mysnd.direct_sound.ch[channel].buffer_index = (mysnd.gbc_sound.buf_index + buffer_adjust) % SND_BUF_SIZE;
    }
}

int trigger_timer(int timer_number, uint32_t value)
{
    const uint32_t prescale_table[] = { 0, 6, 8, 10 };

    if (value & 0x80) {
        if (timer[timer_number].status == TIMER_INACTIVE) {
            uint32_t prescale = prescale_table[value & 0x03];
            uint32_t timer_reload = timer[timer_number].reload;

            if ((value >> 2) & 0x01) {
                timer[timer_number].status = TIMER_CASCADE;
            }
            else {
                timer[timer_number].status = TIMER_PRESCALE;
            }

            timer[timer_number].prescale = prescale;
            timer[timer_number].irq = (value >> 6) & 1;

            address16(io_registers, 0x100 + (timer_number * 4)) = -timer_reload;

            timer_reload <<= prescale;
            timer[timer_number].count = timer_reload;

            if (timer_reload < execute_cycles) {
                execute_cycles = timer_reload;
            }

            if (timer_number < 2) {
                uint32_t buffer_adjust = (uint32_t)(((float)(cpu_ticks - mysnd.cpu_ticks) * SND_FREQ) / GBA_XTAL) * 2; \

                timer[timer_number].frequency_step = float_to_fp8_24(GBA_XTAL / (timer_reload * SND_FREQ));
                adjust_sound_buffer(timer_number, 0, buffer_adjust);
                adjust_sound_buffer(timer_number, 1, buffer_adjust);
            }
        }
    }
    else {
        if (timer[timer_number].status != TIMER_INACTIVE) {
            timer[timer_number].status = TIMER_INACTIVE;
            timer[timer_number].stop_cpu_ticks = cpu_ticks;
        }
    }
    address16(io_registers, 0x102 + (timer_number * 4)) = value;

    return 0;
}

int count_timer(int timer_number, uint32_t value)
{
    timer[timer_number].reload = 0x10000 - value;
    if (timer_number < 2) {
        uint32_t timer_reload = timer[timer_number].reload << timer[timer_number].prescale;
        timer[timer_number].frequency_step = float_to_fp8_24(GBA_XTAL / (timer_reload * SND_FREQ));
    }

    return 0;
}

