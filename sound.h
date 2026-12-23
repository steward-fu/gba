// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef __SOUND_H__
#define __SOUND_H__

#define BUFFER_SIZE 65536
#define GBA_XTAL 16777216.0f
#define GBA_60HZ_RATE 16853760.0f /* 228*(272+960)*60 */

// run GBA at 60Hz (~0.5% faster) to better match host display
//#define GBC_BASE_RATE GBA_60HZ_RATE
#define GBC_BASE_RATE GBA_XTAL
//#define GBC_BASE_RATE (228 * (272 + 960) * 60)

typedef enum { DIRECT_SOUND_INACTIVE, DIRECT_SOUND_RIGHT, DIRECT_SOUND_LEFT, DIRECT_SOUND_LEFTRIGHT } direct_sound_status_type;

typedef enum { DIRECT_SOUND_VOLUME_50, DIRECT_SOUND_VOLUME_100 } direct_sound_volume_type;

typedef struct {
    int8_t fifo[32];
    uint32_t fifo_base;
    uint32_t fifo_top;
    uint32_t fifo_fractional;
    // The + 1 is to give some extra room for linear interpolation
    // when wrapping around.
    uint32_t buffer_index;
    direct_sound_status_type status;
    direct_sound_volume_type volume;
    uint32_t last_cpu_ticks;
} direct_sound_struct;

typedef enum { GBC_SOUND_INACTIVE, GBC_SOUND_RIGHT, GBC_SOUND_LEFT, GBC_SOUND_LEFTRIGHT } gbc_sound_status_type;

typedef struct {
    uint32_t rate;
    uint32_t frequency_step;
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
    gbc_sound_status_type status;
    uint32_t active_flag;
    uint32_t master_enable;
    int8_t *sample_data;
} gbc_sound_struct;

extern direct_sound_struct direct_sound_channel[2];
extern gbc_sound_struct gbc_sound_channel[4];
extern int8_t square_pattern_duty[4][8];
extern uint32_t gbc_sound_master_volume_left;
extern uint32_t gbc_sound_master_volume_right;
extern uint32_t gbc_sound_master_volume;
extern uint32_t gbc_sound_buffer_index;
extern uint32_t gbc_sound_last_cpu_ticks;

extern uint32_t sound_frequency;
extern uint32_t sound_on;

extern uint32_t global_enable_audio;
extern uint32_t enable_low_pass_filter;
extern uint32_t audio_buffer_size_number;

extern SDL_mutex *sound_mutex;

void sound_timer_queue8(uint32_t channel, uint8_t value);
void sound_timer_queue16(uint32_t channel, uint16_t value);
void sound_timer_queue32(uint32_t channel, uint32_t value);
void sound_timer(uint32_t frequency_step, uint32_t channel);
void sound_reset_fifo(uint32_t channel);
void update_gbc_sound(uint32_t cpu_ticks);
void init_sound(int need_reset);
void sound_write_mem_savestate(FILE *savestate_file);
void sound_read_savestate(FILE *savestate_file);

#define gbc_sound_tone_control_low(channel, address)                                                                                                                                                   \
    {                                                                                                                                                                                                  \
        uint32_t initial_volume = (value >> 12) & 0x0F;                                                                                                                                                \
        uint32_t envelope_ticks = ((value >> 8) & 0x07) * 4;                                                                                                                                           \
        gbc_sound_channel[channel].length_ticks = 64 - (value & 0x3F);                                                                                                                                 \
        gbc_sound_channel[channel].sample_data = square_pattern_duty[(value >> 6) & 0x03];                                                                                                             \
        gbc_sound_channel[channel].envelope_direction = (value >> 11) & 0x01;                                                                                                                          \
        gbc_sound_channel[channel].envelope_initial_volume = initial_volume;                                                                                                                           \
        gbc_sound_channel[channel].envelope_volume = initial_volume;                                                                                                                                   \
        gbc_sound_channel[channel].envelope_initial_ticks = envelope_ticks;                                                                                                                            \
        gbc_sound_channel[channel].envelope_ticks = envelope_ticks;                                                                                                                                    \
        gbc_sound_channel[channel].envelope_status = (envelope_ticks != 0);                                                                                                                            \
        gbc_sound_channel[channel].envelope_volume = initial_volume;                                                                                                                                   \
        gbc_sound_update = 1;                                                                                                                                                                          \
        address16(io_registers, address) = value;                                                                                                                                                      \
    }

#define gbc_sound_tone_control_high(channel, address)                                                                                                                                                  \
    {                                                                                                                                                                                                  \
        uint32_t rate = value & 0x7FF;                                                                                                                                                                 \
        gbc_sound_channel[channel].rate = rate;                                                                                                                                                        \
        gbc_sound_channel[channel].frequency_step = float_to_fp16_16(((131072.0 / (2048 - rate)) * 8.0) / sound_frequency);                                                                            \
        gbc_sound_channel[channel].length_status = (value >> 14) & 0x01;                                                                                                                               \
        if (value & 0x8000) {                                                                                                                                                                          \
            gbc_sound_channel[channel].active_flag = 1;                                                                                                                                                \
            gbc_sound_channel[channel].sample_index -= float_to_fp16_16(1.0 / 12.0);                                                                                                                   \
            gbc_sound_channel[channel].envelope_ticks = gbc_sound_channel[channel].envelope_initial_ticks;                                                                                             \
            gbc_sound_channel[channel].envelope_volume = gbc_sound_channel[channel].envelope_initial_volume;                                                                                           \
        }                                                                                                                                                                                              \
                                                                                                                                                                                                       \
        gbc_sound_update = 1;                                                                                                                                                                          \
        address16(io_registers, address) = value;                                                                                                                                                      \
    }

#define gbc_sound_tone_control_sweep()                                                                                                                                                                 \
    {                                                                                                                                                                                                  \
        uint32_t sweep_ticks = ((value >> 4) & 0x07) * 2;                                                                                                                                              \
        gbc_sound_channel[0].sweep_shift = value & 0x07;                                                                                                                                               \
        gbc_sound_channel[0].sweep_direction = (value >> 3) & 0x01;                                                                                                                                    \
        gbc_sound_channel[0].sweep_status = (value != 8);                                                                                                                                              \
        gbc_sound_channel[0].sweep_ticks = sweep_ticks;                                                                                                                                                \
        gbc_sound_channel[0].sweep_initial_ticks = sweep_ticks;                                                                                                                                        \
        gbc_sound_update = 1;                                                                                                                                                                          \
        address16(io_registers, 0x60) = value;                                                                                                                                                         \
    }

#define gbc_sound_wave_control()                                                                                                                                                                       \
    {                                                                                                                                                                                                  \
        gbc_sound_channel[2].wave_type = (value >> 5) & 0x01;                                                                                                                                          \
        gbc_sound_channel[2].wave_bank = (value >> 6) & 0x01;                                                                                                                                          \
        if (value & 0x80) {                                                                                                                                                                            \
            gbc_sound_channel[2].master_enable = 1;                                                                                                                                                    \
        }                                                                                                                                                                                              \
        else {                                                                                                                                                                                         \
            gbc_sound_channel[2].master_enable = 0;                                                                                                                                                    \
        }                                                                                                                                                                                              \
                                                                                                                                                                                                       \
        gbc_sound_update = 1;                                                                                                                                                                          \
        address16(io_registers, 0x70) = value;                                                                                                                                                         \
    }

static uint32_t gbc_sound_wave_volume[4] = { 0, 16384, 8192, 4096 };

#define gbc_sound_tone_control_low_wave()                                                                                                                                                              \
    {                                                                                                                                                                                                  \
        gbc_sound_channel[2].length_ticks = 256 - (value & 0xFF);                                                                                                                                      \
        if ((value >> 15) & 0x01) {                                                                                                                                                                    \
            gbc_sound_channel[2].wave_volume = 12288;                                                                                                                                                  \
        }                                                                                                                                                                                              \
        else {                                                                                                                                                                                         \
            gbc_sound_channel[2].wave_volume = gbc_sound_wave_volume[(value >> 13) & 0x03];                                                                                                            \
        }                                                                                                                                                                                              \
        gbc_sound_update = 1;                                                                                                                                                                          \
        address16(io_registers, 0x72) = value;                                                                                                                                                         \
    }

#define gbc_sound_tone_control_high_wave()                                                                                                                                                             \
    {                                                                                                                                                                                                  \
        uint32_t rate = value & 0x7FF;                                                                                                                                                                 \
        gbc_sound_channel[2].rate = rate;                                                                                                                                                              \
        gbc_sound_channel[2].frequency_step = float_to_fp16_16((2097152.0 / (2048 - rate)) / sound_frequency);                                                                                         \
        gbc_sound_channel[2].length_status = (value >> 14) & 0x01;                                                                                                                                     \
        if (value & 0x8000) {                                                                                                                                                                          \
            gbc_sound_channel[2].sample_index = 0;                                                                                                                                                     \
            gbc_sound_channel[2].active_flag = 1;                                                                                                                                                      \
        }                                                                                                                                                                                              \
        gbc_sound_update = 1;                                                                                                                                                                          \
        address16(io_registers, 0x74) = value;                                                                                                                                                         \
    }

#define gbc_sound_noise_control()                                                                                                                                                                      \
    {                                                                                                                                                                                                  \
        uint32_t dividing_ratio = value & 0x07;                                                                                                                                                        \
        uint32_t frequency_shift = (value >> 4) & 0x0F;                                                                                                                                                \
        if (dividing_ratio == 0) {                                                                                                                                                                     \
            gbc_sound_channel[3].frequency_step = float_to_fp16_16(1048576.0 / (1 << (frequency_shift + 1)) / sound_frequency);                                                                        \
        }                                                                                                                                                                                              \
        else {                                                                                                                                                                                         \
            gbc_sound_channel[3].frequency_step = float_to_fp16_16(524288.0 / (dividing_ratio * (1 << (frequency_shift + 1))) / sound_frequency);                                                      \
        }                                                                                                                                                                                              \
        gbc_sound_channel[3].noise_type = (value >> 3) & 0x01;                                                                                                                                         \
        gbc_sound_channel[3].length_status = (value >> 14) & 0x01;                                                                                                                                     \
        if (value & 0x8000) {                                                                                                                                                                          \
            gbc_sound_channel[3].sample_index = 0;                                                                                                                                                     \
            gbc_sound_channel[3].active_flag = 1;                                                                                                                                                      \
            gbc_sound_channel[3].envelope_ticks = gbc_sound_channel[3].envelope_initial_ticks;                                                                                                         \
            gbc_sound_channel[3].envelope_volume = gbc_sound_channel[3].envelope_initial_volume;                                                                                                       \
        }                                                                                                                                                                                              \
        gbc_sound_update = 1;                                                                                                                                                                          \
        address16(io_registers, 0x7C) = value;                                                                                                                                                         \
    }

#define gbc_trigger_sound_channel(channel)                                                                                                                                                             \
    gbc_sound_master_volume_right = value & 0x07;                                                                                                                                                      \
    gbc_sound_master_volume_left = (value >> 4) & 0x07;                                                                                                                                                \
    gbc_sound_channel[channel].status = ((value >> (channel + 8)) & 0x01) | ((value >> (channel + 11)) & 0x03)

#define gbc_trigger_sound()                                                                                                                                                                            \
    {                                                                                                                                                                                                  \
        gbc_trigger_sound_channel(0);                                                                                                                                                                  \
        gbc_trigger_sound_channel(1);                                                                                                                                                                  \
        gbc_trigger_sound_channel(2);                                                                                                                                                                  \
        gbc_trigger_sound_channel(3);                                                                                                                                                                  \
        address16(io_registers, 0x80) = value;                                                                                                                                                         \
    }

#define trigger_sound()                                                                                                                                                                                \
    {                                                                                                                                                                                                  \
        timer[0].direct_sound_channels = (((value >> 10) & 0x01) == 0) | ((((value >> 14) & 0x01) == 0) << 1);                                                                                         \
        timer[1].direct_sound_channels = (((value >> 10) & 0x01) == 1) | ((((value >> 14) & 0x01) == 1) << 1);                                                                                         \
        direct_sound_channel[0].volume = (value >> 2) & 0x01;                                                                                                                                          \
        direct_sound_channel[0].status = (value >> 8) & 0x03;                                                                                                                                          \
        direct_sound_channel[1].volume = (value >> 3) & 0x01;                                                                                                                                          \
        direct_sound_channel[1].status = (value >> 12) & 0x03;                                                                                                                                         \
        gbc_sound_master_volume = value & 0x03;                                                                                                                                                        \
                                                                                                                                                                                                       \
        if ((value >> 11) & 0x01)                                                                                                                                                                      \
            sound_reset_fifo(0);                                                                                                                                                                       \
        if ((value >> 15) & 0x01)                                                                                                                                                                      \
            sound_reset_fifo(1);                                                                                                                                                                       \
        address16(io_registers, 0x82) = value;                                                                                                                                                         \
    }

#define sound_on()                                                                                                                                                                                     \
    if (value & 0x80) {                                                                                                                                                                                \
        if (sound_on != 1) {                                                                                                                                                                           \
            sound_on = 1;                                                                                                                                                                              \
        }                                                                                                                                                                                              \
    }                                                                                                                                                                                                  \
    else {                                                                                                                                                                                             \
        uint32_t i;                                                                                                                                                                                    \
        for (i = 0; i < 4; i++) {                                                                                                                                                                      \
            gbc_sound_channel[i].active_flag = 0;                                                                                                                                                      \
        }                                                                                                                                                                                              \
        sound_on = 0;                                                                                                                                                                                  \
    }                                                                                                                                                                                                  \
    address16(io_registers, 0x84) = (address16(io_registers, 0x84) & 0x000F) | (value & 0xFFF0);

#define sound_update_frequency_step(timer_number) timer[timer_number].frequency_step = float_to_fp8_24(GBC_BASE_RATE / (timer_reload * sound_frequency))

void reset_sound();
void quit_sound();

#endif
