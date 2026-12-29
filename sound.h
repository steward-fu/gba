// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef __SOUND_H__
#define __SOUND_H__

#include <SDL.h>
#include <SDL_mutex.h>

#define SND_FREQ 48000
#define SND_BUF_SIZE 65536
#define GBA_XTAL 16777216.0f

enum {
    GBC_NOISE_WRAP_FULL = 32767,
    GBC_NOISE_WRAP_HALF = 126
};

typedef enum {
    GBC_RENDER_SAMPLES,
    GBC_RENDER_NOISE_FULL,
    GBC_RENDER_NOISE_HALF
} gbc_render_type;

typedef enum {
    DIRECT_SOUND_INACTIVE,
    DIRECT_SOUND_RIGHT,
    DIRECT_SOUND_LEFT,
    DIRECT_SOUND_LEFTRIGHT
} direct_sound_status;

typedef enum {
    DIRECT_SOUND_VOLUME_50,
    DIRECT_SOUND_VOLUME_100
} direct_sound_volume;

typedef struct {
    int8_t fifo[32];
    uint32_t fifo_base;
    uint32_t fifo_top;
    uint32_t fifo_fractional;
    uint32_t buffer_index;
    direct_sound_status status;
    direct_sound_volume volume;
    uint32_t last_cpu_ticks;
} direct_sound_struct;

typedef enum {
    GBC_SOUND_INACTIVE,
    GBC_SOUND_RIGHT,
    GBC_SOUND_LEFT,
    GBC_SOUND_LEFTRIGHT
} gbc_sound_status;

typedef struct {
    uint32_t rate;
    uint32_t freq_step;
    uint32_t sample_index;
    uint32_t tick_counter;
    uint32_t total_volume;
    uint32_t envelope_initial_volume;
    uint32_t envelope_volume;
    uint32_t envelope_direction;
    uint32_t envelope_status;
    uint32_t envelope_step;
    uint32_t envelope_ticks;
    uint32_t envelope_initial_ticks;
    uint32_t sweep_status;
    uint32_t sweep_direction;
    uint32_t sweep_ticks;
    uint32_t sweep_initial_ticks;
    uint32_t sweep_shift;
    uint32_t length_status;
    uint32_t length_ticks;
    uint32_t noise_type;
    uint32_t wave_type;
    uint32_t wave_bank;
    uint32_t wave_volume;
    gbc_sound_status status;
    uint32_t active_flag;
    uint32_t master_enable;
    int8_t *sample_data;
} gbc_sound_struct;

typedef struct {
    int enable;
    int running;
    int8_t wave[64];

    uint32_t cpu_ticks;

    struct {
        uint32_t off;
        direct_sound_struct ch[2];
    } direct_sound;

    struct {
        uint32_t off;
        uint32_t ticks;
        uint32_t vol_left;
        uint32_t vol_right;
        uint32_t vol_master;
        uint32_t buf_index;
        gbc_sound_struct ch[4];
    } gbc_sound;
} mysnd_t;

int init_sound(void);
int reset_sound(void);
int quit_sound(void);
int enable_sound(uint32_t value);
int trigger_gbc_sound(uint32_t value);
int trigger_direct_sound(uint32_t value);

void sound_timer(uint32_t freq_step, uint32_t channel);
int sound_timer_queue8(uint32_t channel, uint8_t value);
int sound_timer_queue16(uint32_t channel, uint16_t value);
int sound_timer_queue32(uint32_t channel, uint32_t value);

void sound_reset_fifo(uint32_t channel);
void update_gbc_sound(uint32_t cpu_ticks);
void sound_write_mem_savestate(FILE *savestate_file);
void sound_read_savestate(FILE *savestate_file);

int gbc_sound_tone_control_sweep(uint32_t value);
int gbc_sound_tone_control_low(uint32_t channel, uint32_t address, uint32_t value);
int gbc_sound_tone_control_high(uint32_t channel, uint32_t address, uint32_t value);
int gbc_sound_tone_control_sweep(uint32_t value);
int gbc_sound_wave_control(uint32_t value);
int gbc_sound_tone_control_low_wave(uint32_t value);
int gbc_sound_tone_control_high_wave(uint32_t value);
int gbc_sound_noise_control(uint32_t value);

#endif
