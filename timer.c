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
extern uint32_t frameskip_value;
extern uint32_t random_skip;
extern uint32_t global_cycles_per_instruction;
extern uint32_t skip_next_frame;
extern uint64_t base_timestamp;
extern char main_path[255];
extern uint32_t clock_speed;

extern mygba_t mygba;
mytimer_t mytimer[4] = { 0 };

static int check_count(int v)
{
    if (v < mygba.exe_cycles) {
        mygba.exe_cycles = v;
    }
    return 0;
}

int check_timer(int n)
{
    if (mytimer[n].status == TIMER_PRESCALE) {
        check_count(mytimer[n].count);
    }
    return 0;
}

uint32_t update_timer(int n)
{
    uint32_t r = 0;
    const uint32_t irq_idx[] = {
        IRQ_TIMER0,
        IRQ_TIMER1,
        IRQ_TIMER2,
        IRQ_TIMER3,
    };

    if (mytimer[n].status != TIMER_INACTIVE) {
        if (mytimer[n].status != TIMER_CASCADE) {
            mytimer[n].count -= mygba.exe_cycles;
            io_registers[REG_TM0D + (n * 2)] = -(mytimer[n].count >> mytimer[n].prescale);
        }

        if (mytimer[n].count <= 0) {
            if (mytimer[n].irq == TIMER_TRIGGER_IRQ) {
                r = irq_idx[n];
            }

            if ((n != 3) && (mytimer[n + 1].status == TIMER_CASCADE)) {
                mytimer[n + 1].count -= 1;
                io_registers[REG_TM0D + (n + 1) * 2] = -(mytimer[n + 1].count);
            }

            if (n < 2) {
                if (mytimer[n].ds_sel & 1) {
                    sound_timer(mytimer[n].frequency_step, 0);
                }

                if (mytimer[n].ds_sel & 2) {
                    sound_timer(mytimer[n].frequency_step, 1);
                }
            }

            mytimer[n].count += (mytimer[n].reload << mytimer[n].prescale);
        }
    }

    return r;
}

static int adjust_sound_buffer(int n, int channel, uint32_t buffer_adjust)
{
    if (mytimer[n].ds_sel & (1 << channel)) {
        mysnd.direct_sound.ch[channel].buffer_index = (mysnd.gbc_sound.buf_index + buffer_adjust) % SND_BUF_SIZE;
    }
}

int trigger_timer(int n, uint32_t v)
{
    const uint32_t prescale_table[] = { 0, 6, 8, 10 };

    if (v & 0x80) {
        if (mytimer[n].status == TIMER_INACTIVE) {
            uint32_t prescale = prescale_table[v & 0x03];
            uint32_t timer_reload = mytimer[n].reload;

            if ((v >> 2) & 0x01) {
                mytimer[n].status = TIMER_CASCADE;
            }
            else {
                mytimer[n].status = TIMER_PRESCALE;
            }

            mytimer[n].prescale = prescale;
            mytimer[n].irq = (v >> 6) & 1;

            address16(io_registers, 0x100 + (n * 4)) = -timer_reload;

            timer_reload <<= prescale;
            mytimer[n].count = timer_reload;

            if (timer_reload < mygba.exe_cycles) {
                mygba.exe_cycles = timer_reload;
            }

            if (n < 2) {
                uint32_t buffer_adjust = (uint32_t)(((float)(cpu_ticks - mysnd.cpu_ticks) * SND_FREQ) / GBA_XTAL) * 2; \

                mytimer[n].frequency_step = float_to_fp8_24(GBA_XTAL / (timer_reload * SND_FREQ));
                adjust_sound_buffer(n, 0, buffer_adjust);
                adjust_sound_buffer(n, 1, buffer_adjust);
            }
        }
    }
    else {
        if (mytimer[n].status != TIMER_INACTIVE) {
            mytimer[n].status = TIMER_INACTIVE;
            mytimer[n].stop_cpu_ticks = cpu_ticks;
        }
    }
    address16(io_registers, 0x102 + (n * 4)) = v;

    return 0;
}

int count_timer(int n, uint32_t v)
{
    mytimer[n].reload = 0x10000 - v;

    if (n < 2) {
        uint32_t timer_reload = mytimer[n].reload << mytimer[n].prescale;

        mytimer[n].frequency_step = float_to_fp8_24(GBA_XTAL / (timer_reload * SND_FREQ));
    }

    return 0;
}

int quit_timer(void)
{
}

int init_timer(void)
{
    for (int i = 0; i < 4; i++) {
        mytimer[i].status = TIMER_INACTIVE;
        mytimer[i].reload = 0x10000;
        mytimer[i].stop_cpu_ticks = 0;
    }

    mytimer[0].ds_sel = TIMER_DS_CHANNEL_BOTH;
    mytimer[1].ds_sel = TIMER_DS_CHANNEL_NONE;
}

