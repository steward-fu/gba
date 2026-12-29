// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef __TIMER_H__
#define __TIMER_H__

typedef enum {
    TIMER_INACTIVE,
    TIMER_PRESCALE,
    TIMER_CASCADE
} timer_status;

typedef enum {
    TIMER_NO_IRQ,
    TIMER_TRIGGER_IRQ
} timer_irq;

typedef enum {
    TIMER_DS_CHANNEL_NONE,
    TIMER_DS_CHANNEL_A,
    TIMER_DS_CHANNEL_B,
    TIMER_DS_CHANNEL_BOTH
} timer_ds_sel;

typedef struct {
    int32_t count;
    uint32_t reload;
    uint32_t prescale;
    uint32_t stop_cpu_ticks;
    uint32_t frequency_step;
    timer_ds_sel ds_sel;
    timer_irq irq;
    timer_status status;
} mytimer_t;

uint32_t update_timer(int n);

int quit_timer(void);
int init_timer(void);
int check_timer(int n);
int count_timer(int n, uint32_t v);
int trigger_timer(int n, uint32_t v);

#endif
