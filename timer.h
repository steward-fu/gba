// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef __TIMER_H__
#define __TIMER_H__

typedef enum {
    TIMER_INACTIVE,
    TIMER_PRESCALE,
    TIMER_CASCADE
} timer_status_type;

typedef enum {
    TIMER_NO_IRQ,
    TIMER_TRIGGER_IRQ
} timer_irq_type;

typedef enum {
    TIMER_DS_CHANNEL_NONE,
    TIMER_DS_CHANNEL_A,
    TIMER_DS_CHANNEL_B,
    TIMER_DS_CHANNEL_BOTH
} timer_ds_channel_type;

typedef struct {
    int32_t count;
    uint32_t reload;
    uint32_t prescale;
    uint32_t stop_cpu_ticks;
    uint32_t frequency_step;
    timer_ds_channel_type direct_sound_channels;
    timer_irq_type irq;
    timer_status_type status;
} timer_type;

int trigger_timer(int timer_number, uint32_t value);
int count_timer(int timer_number, uint32_t value);

#endif
