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

extern mygba_t mygba;

static int check_count(int v)
{
    if (v < mygba.exe_cycles) {
        mygba.exe_cycles = v;
    }
    return 0;
}

int check_timer(int n)
{
    if (mygba.timer[n].status == TIMER_PRESCALE) {
        check_count(mygba.timer[n].count);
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

    if (mygba.timer[n].status != TIMER_INACTIVE) {
        if (mygba.timer[n].status != TIMER_CASCADE) {
            mygba.timer[n].count -= mygba.exe_cycles;
            io_registers[REG_TM0D + (n * 2)] = -(mygba.timer[n].count >> mygba.timer[n].prescale);
        }

        if (mygba.timer[n].count <= 0) {
            if (mygba.timer[n].irq == TIMER_TRIGGER_IRQ) {
                r = irq_idx[n];
            }

            if ((n != 3) && (mygba.timer[n + 1].status == TIMER_CASCADE)) {
                mygba.timer[n + 1].count -= 1;
                io_registers[REG_TM0D + (n + 1) * 2] = -(mygba.timer[n + 1].count);
            }

            if (n < 2) {
                if (mygba.timer[n].ds_sel & 1) {
                    sound_timer(mygba.timer[n].frequency_step, 0);
                }

                if (mygba.timer[n].ds_sel & 2) {
                    sound_timer(mygba.timer[n].frequency_step, 1);
                }
            }

            mygba.timer[n].count += (mygba.timer[n].reload << mygba.timer[n].prescale);
        }
    }

    return r;
}

static int adjust_sound_buffer(int n, int channel, uint32_t buffer_adjust)
{
    if (mygba.timer[n].ds_sel & (1 << channel)) {
        mygba.snd.direct_sound.ch[channel].buffer_index = (mygba.snd.gbc_sound.buf_index + buffer_adjust) % SND_BUF_SIZE;
    }
}

int trigger_timer(int n, uint32_t v)
{
    const uint32_t prescale_table[] = { 0, 6, 8, 10 };

    if (v & 0x80) {
        if (mygba.timer[n].status == TIMER_INACTIVE) {
            uint32_t prescale = prescale_table[v & 0x03];
            uint32_t timer_reload = mygba.timer[n].reload;

            if ((v >> 2) & 0x01) {
                mygba.timer[n].status = TIMER_CASCADE;
            }
            else {
                mygba.timer[n].status = TIMER_PRESCALE;
            }

            mygba.timer[n].prescale = prescale;
            mygba.timer[n].irq = (v >> 6) & 1;

            address16(io_registers, 0x100 + (n * 4)) = -timer_reload;

            timer_reload <<= prescale;
            mygba.timer[n].count = timer_reload;

            if (timer_reload < mygba.exe_cycles) {
                mygba.exe_cycles = timer_reload;
            }

            if (n < 2) {
                uint32_t buffer_adjust = (uint32_t)(((float)(mygba.cpu_ticks - mygba.snd.cpu_ticks) * SND_FREQ) / GBA_XTAL) * 2; \

                mygba.timer[n].frequency_step = float_to_fp8_24(GBA_XTAL / (timer_reload * SND_FREQ));
                adjust_sound_buffer(n, 0, buffer_adjust);
                adjust_sound_buffer(n, 1, buffer_adjust);
            }
        }
    }
    else {
        if (mygba.timer[n].status != TIMER_INACTIVE) {
            mygba.timer[n].status = TIMER_INACTIVE;
            mygba.timer[n].stop_cpu_ticks = mygba.cpu_ticks;
        }
    }
    address16(io_registers, 0x102 + (n * 4)) = v;

    return 0;
}

int count_timer(int n, uint32_t v)
{
    mygba.timer[n].reload = 0x10000 - v;

    if (n < 2) {
        uint32_t timer_reload = mygba.timer[n].reload << mygba.timer[n].prescale;

        mygba.timer[n].frequency_step = float_to_fp8_24(GBA_XTAL / (timer_reload * SND_FREQ));
    }

    return 0;
}

int quit_timer(void)
{
}

int init_timer(void)
{
    for (int i = 0; i < 4; i++) {
        mygba.timer[i].status = TIMER_INACTIVE;
        mygba.timer[i].reload = 0x10000;
        mygba.timer[i].stop_cpu_ticks = 0;
    }

    mygba.timer[0].ds_sel = TIMER_DS_CHANNEL_BOTH;
    mygba.timer[1].ds_sel = TIMER_DS_CHANNEL_NONE;
}

