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

#include <pthread.h>
#include <pulse/pulseaudio.h>
#include <pulse/stream.h>

#include "common.h"

static int is_running = 0;
static pthread_t thread = { 0 };

struct mypulse_t {
    pa_threaded_mainloop *mainloop;
    pa_context *context;
    pa_mainloop_api *api;
    pa_stream *stream;
    pa_sample_spec spec;
    pa_buffer_attr attr;
} mypulse = { 0 };

u32 global_enable_audio = 1;

direct_sound_struct direct_sound_channel[2];
gbc_sound_struct gbc_sound_channel[4];

u32 sound_frequency = SND_FREQ;

pthread_mutex_t snd_mutex = { 0 };
static pthread_cond_t snd_cond = { 0 };

u32 audio_buffer_size_number = 4;

u32 sound_on;
static u32 audio_buffer_size;
static s16 sound_buffer[BUFFER_SIZE];
static u32 sound_buffer_base;

static u32 sound_last_cpu_ticks;
static fixed16_16 gbc_sound_tick_step;

// Queue 1, 2, or 4 samples to the top of the DS FIFO, wrap around circularly

#define sound_timer_queue(size, value)                                                             \
    *((s##size *)(ds->fifo + ds->fifo_top)) = value;                                               \
    ds->fifo_top = (ds->fifo_top + 1) % 32;

void sound_timer_queue8(u32 channel, u8 value)
{
    direct_sound_struct *ds = direct_sound_channel + channel;
    sound_timer_queue(8, value);
}

void sound_timer_queue16(u32 channel, u16 value)
{
    direct_sound_struct *ds = direct_sound_channel + channel;
    sound_timer_queue(8, value & 0xFF);
    sound_timer_queue(8, value >> 8);
}

void sound_timer_queue32(u32 channel, u32 value)
{
    direct_sound_struct *ds = direct_sound_channel + channel;

    sound_timer_queue(8, value & 0xFF);
    sound_timer_queue(8, (value >> 8) & 0xFF);
    sound_timer_queue(8, (value >> 16) & 0xFF);
    sound_timer_queue(8, value >> 24);
}

// Unqueue 1 sample from the base of the DS FIFO and place it on the audio
// buffer for as many samples as necessary. If the DS FIFO is 16 bytes or
// smaller and if DMA is enabled for the sound channel initiate a DMA transfer
// to the DS FIFO.

#define render_sample_null()

#define render_sample_left()                                                                       \
    sound_buffer[buffer_index] +=                                                                  \
        current_sample + fp16_16_to_u32((next_sample - current_sample) * (fifo_fractional >> 8))

#define render_sample_right()                                                                      \
    sound_buffer[buffer_index + 1] +=                                                              \
        current_sample + fp16_16_to_u32((next_sample - current_sample) * (fifo_fractional >> 8))

#define render_sample_both()                                                                       \
    dest_sample =                                                                                  \
        current_sample + fp16_16_to_u32((next_sample - current_sample) * (fifo_fractional >> 8));  \
    sound_buffer[buffer_index] += dest_sample;                                                     \
    sound_buffer[buffer_index + 1] += dest_sample

#define render_samples(type)                                                                       \
    while (fifo_fractional <= 0xFFFFFF)                                                            \
    {                                                                                              \
        render_sample_##type();                                                                    \
        fifo_fractional += frequency_step;                                                         \
        buffer_index = (buffer_index + 2) % BUFFER_SIZE;                                           \
    }

void sound_timer(fixed8_24 frequency_step, u32 channel)
{
    direct_sound_struct *ds = direct_sound_channel + channel;

    fixed8_24 fifo_fractional = ds->fifo_fractional;
    u32 buffer_index = ds->buffer_index;
    s16 current_sample, next_sample, dest_sample;

    current_sample = ds->fifo[ds->fifo_base] << 4;
    ds->fifo_base = (ds->fifo_base + 1) % 32;
    next_sample = ds->fifo[ds->fifo_base] << 4;

    if (sound_on == 1)
    {
        if (ds->volume == DIRECT_SOUND_VOLUME_50)
        {
            current_sample >>= 1;
            next_sample >>= 1;
        }

        switch (ds->status)
        {
        case DIRECT_SOUND_INACTIVE:
            render_samples(null);
            break;

        case DIRECT_SOUND_RIGHT:
            render_samples(right);
            break;

        case DIRECT_SOUND_LEFT:
            render_samples(left);
            break;

        case DIRECT_SOUND_LEFTRIGHT:
            render_samples(both);
            break;
        }
    }
    else
    {
        render_samples(null);
    }

    ds->buffer_index = buffer_index;
    ds->fifo_fractional = fp8_24_fractional_part(fifo_fractional);

    if (((ds->fifo_top - ds->fifo_base) % 32) <= 16)
    {
        if (dma[1].direct_sound_channel == channel)
            dma_transfer(dma + 1);

        if (dma[2].direct_sound_channel == channel)
            dma_transfer(dma + 2);
    }
}

void sound_reset_fifo(u32 channel)
{
    direct_sound_struct *ds = direct_sound_channel + channel;

    memset(ds->fifo, 0, 32);
}

// Initial pattern data = 4bits (signed)
// Channel volume = 12bits
// Envelope volume = 14bits
// Master volume = 2bits

// Recalculate left and right volume as volume changes.
// To calculate the current sample, use (sample * volume) >> 16

// Square waves range from -8 (low) to 7 (high)

s8 square_pattern_duty[4][8] = {
    {0xF8, 0xF8, 0xF8, 0xF8, 0x07, 0xF8, 0xF8, 0xF8},
    {0xF8, 0xF8, 0xF8, 0xF8, 0x07, 0x07, 0xF8, 0xF8},
    {0xF8, 0xF8, 0x07, 0x07, 0x07, 0x07, 0xF8, 0xF8},
    {0x07, 0x07, 0x07, 0x07, 0xF8, 0xF8, 0x07, 0x07},
};

s8 wave_samples[64];

u32 noise_table15[1024];
u32 noise_table7[4];

u32 gbc_sound_master_volume_table[4] = {1, 2, 4, 0};

u32 gbc_sound_channel_volume_table[8] = {
    fixed_div(0, 7, 12), fixed_div(1, 7, 12), fixed_div(2, 7, 12), fixed_div(3, 7, 12),
    fixed_div(4, 7, 12), fixed_div(5, 7, 12), fixed_div(6, 7, 12), fixed_div(7, 7, 12)};

u32 gbc_sound_envelope_volume_table[16] = {
    fixed_div(0, 15, 14),  fixed_div(1, 15, 14),  fixed_div(2, 15, 14),  fixed_div(3, 15, 14),
    fixed_div(4, 15, 14),  fixed_div(5, 15, 14),  fixed_div(6, 15, 14),  fixed_div(7, 15, 14),
    fixed_div(8, 15, 14),  fixed_div(9, 15, 14),  fixed_div(10, 15, 14), fixed_div(11, 15, 14),
    fixed_div(12, 15, 14), fixed_div(13, 15, 14), fixed_div(14, 15, 14), fixed_div(15, 15, 14)};

u32 gbc_sound_buffer_index = 0;
u32 gbc_sound_last_cpu_ticks = 0;
u32 gbc_sound_partial_ticks = 0;

u32 gbc_sound_master_volume_left;
u32 gbc_sound_master_volume_right;
u32 gbc_sound_master_volume;

#define update_volume_channel_envelope(channel)                                                    \
    volume_##channel = gbc_sound_envelope_volume_table[envelope_volume] *                          \
                       gbc_sound_channel_volume_table[gbc_sound_master_volume_##channel] *         \
                       gbc_sound_master_volume_table[gbc_sound_master_volume]

#define update_volume_channel_noenvelope(channel)                                                  \
    volume_##channel = gs->wave_volume *                                                           \
                       gbc_sound_channel_volume_table[gbc_sound_master_volume_##channel] *         \
                       gbc_sound_master_volume_table[gbc_sound_master_volume]

#define update_volume(type)                                                                        \
    update_volume_channel_##type(left);                                                            \
    update_volume_channel_##type(right)

#define update_tone_sweep()                                                                        \
    if (gs->sweep_status)                                                                          \
    {                                                                                              \
        u32 sweep_ticks = gs->sweep_ticks - 1;                                                     \
                                                                                                   \
        if (sweep_ticks == 0)                                                                      \
        {                                                                                          \
            u32 rate = gs->rate;                                                                   \
                                                                                                   \
            if (gs->sweep_direction)                                                               \
                rate = rate - (rate >> gs->sweep_shift);                                           \
            else                                                                                   \
                rate = rate + (rate >> gs->sweep_shift);                                           \
                                                                                                   \
            /* overflow silences the channel (2048 would divide by zero) */                        \
            if (rate > 2047)                                                                       \
            {                                                                                      \
                gs->sweep_ticks = gs->sweep_initial_ticks;                                         \
                gs->active_flag = 0;                                                               \
                break;                                                                             \
            }                                                                                      \
                                                                                                   \
            frequency_step =                                                                       \
                float_to_fp16_16(((131072.0f / (2048 - rate)) * 8.0f) / sound_frequency);          \
                                                                                                   \
            gs->frequency_step = frequency_step;                                                   \
            gs->rate = rate;                                                                       \
                                                                                                   \
            sweep_ticks = gs->sweep_initial_ticks;                                                 \
        }                                                                                          \
        gs->sweep_ticks = sweep_ticks;                                                             \
    }

#define update_tone_nosweep()

#define update_tone_envelope()                                                                     \
    if (gs->envelope_status)                                                                       \
    {                                                                                              \
        u32 envelope_ticks = gs->envelope_ticks - 1;                                               \
        envelope_volume = gs->envelope_volume;                                                     \
                                                                                                   \
        if (envelope_ticks == 0)                                                                   \
        {                                                                                          \
            if (gs->envelope_direction)                                                            \
            {                                                                                      \
                if (envelope_volume != 15)                                                         \
                    envelope_volume = gs->envelope_volume + 1;                                     \
            }                                                                                      \
            else                                                                                   \
            {                                                                                      \
                if (envelope_volume != 0)                                                          \
                    envelope_volume = gs->envelope_volume - 1;                                     \
            }                                                                                      \
                                                                                                   \
            update_volume(envelope);                                                               \
                                                                                                   \
            gs->envelope_volume = envelope_volume;                                                 \
            gs->envelope_ticks = gs->envelope_initial_ticks;                                       \
        }                                                                                          \
        else                                                                                       \
        {                                                                                          \
            gs->envelope_ticks = envelope_ticks;                                                   \
        }                                                                                          \
    }

#define update_tone_noenvelope()

#define update_tone_counters(envelope_op, sweep_op)                                                \
    tick_counter += gbc_sound_tick_step;                                                           \
    if (tick_counter > 0xFFFF)                                                                     \
    {                                                                                              \
        if (gs->length_status)                                                                     \
        {                                                                                          \
            u32 length_ticks = gs->length_ticks - 1;                                               \
            gs->length_ticks = length_ticks;                                                       \
                                                                                                   \
            if (length_ticks == 0)                                                                 \
            {                                                                                      \
                gs->active_flag = 0;                                                               \
                break;                                                                             \
            }                                                                                      \
        }                                                                                          \
                                                                                                   \
        update_tone_##envelope_op();                                                               \
        update_tone_##sweep_op();                                                                  \
                                                                                                   \
        tick_counter &= 0xFFFF;                                                                    \
    }

#define gbc_sound_render_sample_right()                                                            \
    sound_buffer[buffer_index + 1] += (current_sample * volume_right) >> 22

#define gbc_sound_render_sample_left()                                                             \
    sound_buffer[buffer_index] += (current_sample * volume_left) >> 22

#define gbc_sound_render_sample_both()                                                             \
    gbc_sound_render_sample_right();                                                               \
    gbc_sound_render_sample_left()

#define gbc_sound_render_samples(type, sample_length, envelope_op, sweep_op)                       \
    for (i = 0; i < buffer_ticks; i++)                                                             \
    {                                                                                              \
        current_sample = sample_data[fp16_16_to_u32(sample_index) % sample_length];                \
        gbc_sound_render_sample_##type();                                                          \
                                                                                                   \
        sample_index += frequency_step;                                                            \
        buffer_index = (buffer_index + 2) % BUFFER_SIZE;                                           \
                                                                                                   \
        update_tone_counters(envelope_op, sweep_op);                                               \
    }

#define gbc_noise_wrap_full 32767

#define gbc_noise_wrap_half 126

#define get_noise_sample_full()                                                                    \
    current_sample = ((s32)(noise_table15[fp16_16_to_u32(sample_index) >> 5]                       \
                            << (fp16_16_to_u32(sample_index) & 0x1F)) >>                           \
                      31) &                                                                        \
                     0x0F

#define get_noise_sample_half()                                                                    \
    current_sample = ((s32)(noise_table7[fp16_16_to_u32(sample_index) >> 5]                        \
                            << (fp16_16_to_u32(sample_index) & 0x1F)) >>                           \
                      31) &                                                                        \
                     0x0F

#define gbc_sound_render_noise(type, noise_type, envelope_op, sweep_op)                            \
    for (i = 0; i < buffer_ticks; i++)                                                             \
    {                                                                                              \
        get_noise_sample_##noise_type();                                                           \
        gbc_sound_render_sample_##type();                                                          \
                                                                                                   \
        sample_index += frequency_step;                                                            \
                                                                                                   \
        if (sample_index >= u32_to_fp16_16(gbc_noise_wrap_##noise_type))                           \
            sample_index -= u32_to_fp16_16(gbc_noise_wrap_##noise_type);                           \
                                                                                                   \
        buffer_index = (buffer_index + 2) % BUFFER_SIZE;                                           \
        update_tone_counters(envelope_op, sweep_op);                                               \
    }

#define gbc_sound_render_channel(type, sample_length, envelope_op, sweep_op)                       \
    buffer_index = gbc_sound_buffer_index;                                                         \
    sample_index = gs->sample_index;                                                               \
    frequency_step = gs->frequency_step;                                                           \
    tick_counter = gs->tick_counter;                                                               \
                                                                                                   \
    update_volume(envelope_op);                                                                    \
                                                                                                   \
    switch (gs->status)                                                                            \
    {                                                                                              \
    case GBC_SOUND_INACTIVE:                                                                       \
        break;                                                                                     \
                                                                                                   \
    case GBC_SOUND_LEFT:                                                                           \
        gbc_sound_render_##type(left, sample_length, envelope_op, sweep_op);                       \
        break;                                                                                     \
                                                                                                   \
    case GBC_SOUND_RIGHT:                                                                          \
        gbc_sound_render_##type(right, sample_length, envelope_op, sweep_op);                      \
        break;                                                                                     \
                                                                                                   \
    case GBC_SOUND_LEFTRIGHT:                                                                      \
        gbc_sound_render_##type(both, sample_length, envelope_op, sweep_op);                       \
        break;                                                                                     \
    }                                                                                              \
                                                                                                   \
    gs->sample_index = sample_index;                                                               \
    gs->tick_counter = tick_counter;

#define gbc_sound_load_wave_ram(bank)                                                              \
    wave_bank = wave_samples + (bank * 32);                                                        \
    for (i = 0, i2 = 0; i < 16; i++, i2 += 2)                                                      \
    {                                                                                              \
        current_sample = wave_ram[i];                                                              \
        wave_bank[i2] = (((current_sample >> 4) & 0x0F) - 8);                                      \
        wave_bank[i2 + 1] = ((current_sample & 0x0F) - 8);                                         \
    }

void update_gbc_sound(u32 cpu_ticks)
{
    fixed16_16 buffer_ticks = float_to_fp16_16((float)(cpu_ticks - gbc_sound_last_cpu_ticks) *
                                               sound_frequency / GBC_BASE_RATE);
    u32 i, i2;
    gbc_sound_struct *gs = gbc_sound_channel;
    fixed16_16 sample_index, frequency_step;
    fixed16_16 tick_counter;
    u32 buffer_index;
    s32 volume_left, volume_right;
    u32 envelope_volume;
    s32 current_sample;
    u32 sound_status = address16(io_registers, 0x84) & 0xFFF0;
    s8 *sample_data;
    s8 *wave_bank;
    u8 *wave_ram = ((u8 *)io_registers) + 0x90;

    gbc_sound_partial_ticks += fp16_16_fractional_part(buffer_ticks);
    buffer_ticks = fp16_16_to_u32(buffer_ticks);

    if (gbc_sound_partial_ticks > 0xFFFF)
    {
        buffer_ticks += 1;
        gbc_sound_partial_ticks &= 0xFFFF;
    }

    pthread_mutex_lock(&snd_mutex);
    if (synchronize_flag && is_running)
    {
        if (((gbc_sound_buffer_index - sound_buffer_base) % BUFFER_SIZE) >= (audio_buffer_size * 3 / 4))
        {
            while (((gbc_sound_buffer_index - sound_buffer_base) % BUFFER_SIZE) >
                   (audio_buffer_size / 2))
            {
                pthread_cond_wait(&snd_cond, &snd_mutex);
            }

            if (current_frameskip_type == auto_frameskip)
            {
                /*
                        u64 current_ticks;
                        u64 next_ticks;
                        get_ticks_us(&current_ticks);

                        next_ticks = ((current_ticks + 16666) / 16667) * 16667;
                        delay_us(next_ticks - current_ticks);

                        get_ticks_us(&frame_count_initial_timestamp);
                */
                /* prevent frameskip, or it will cause more audio,
                 * then more waiting here, then frame skip again, ... */
                num_skipped_frames = 100;
            }
        }
    }
    if (sound_on == 1)
    {
        gs = gbc_sound_channel + 0;
        if (gs->active_flag)
        {
            sound_status |= 0x01;
            sample_data = gs->sample_data;
            envelope_volume = gs->envelope_volume;
            gbc_sound_render_channel(samples, 8, envelope, sweep);
        }

        gs = gbc_sound_channel + 1;
        if (gs->active_flag)
        {
            sound_status |= 0x02;
            sample_data = gs->sample_data;
            envelope_volume = gs->envelope_volume;
            gbc_sound_render_channel(samples, 8, envelope, nosweep);
        }

        gs = gbc_sound_channel + 2;
        if (gbc_sound_wave_update)
        {
            if (gs->wave_bank == 1)
            {
                gbc_sound_load_wave_ram(1);
            }
            else
            {
                gbc_sound_load_wave_ram(0);
            }

            gbc_sound_wave_update = 0;
        }

        if ((gs->active_flag) && (gs->master_enable))
        {
            sound_status |= 0x04;
            sample_data = wave_samples;
            if (gs->wave_type == 0)
            {
                if (gs->wave_bank == 1)
                    sample_data += 32;

                gbc_sound_render_channel(samples, 32, noenvelope, nosweep);
            }
            else
            {
                gbc_sound_render_channel(samples, 64, noenvelope, nosweep);
            }
        }

        gs = gbc_sound_channel + 3;
        if (gs->active_flag)
        {
            sound_status |= 0x08;
            envelope_volume = gs->envelope_volume;

            if (gs->noise_type == 1)
            {
                gbc_sound_render_channel(noise, half, envelope, nosweep);
            }
            else
            {
                gbc_sound_render_channel(noise, full, envelope, nosweep);
            }
        }
    }

    address16(io_registers, 0x84) = sound_status;

    gbc_sound_last_cpu_ticks = cpu_ticks;
    gbc_sound_buffer_index = (gbc_sound_buffer_index + (buffer_ticks * 2)) % BUFFER_SIZE;

    pthread_mutex_unlock(&snd_mutex);
    pthread_cond_signal(&snd_cond);
}

#define sound_copy_normal() current_sample = source[i]

#define sound_copy(source_offset, length, render_type)                                             \
    _length = (length) / 2;                                                                        \
    source = (s16 *)(sound_buffer + source_offset);                                                \
    for (i = 0; i < _length; i++)                                                                  \
    {                                                                                              \
        sound_copy_##render_type();                                                                \
        if (current_sample > 2047)                                                                 \
            current_sample = 2047;                                                                 \
        if (current_sample < -2048)                                                                \
            current_sample = -2048;                                                                \
                                                                                                   \
        stream_base[i] = current_sample << 4;                                                      \
        source[i] = 0;                                                                             \
    }

#define sound_copy_null(source_offset, length)                                                     \
    _length = (length) / 2;                                                                        \
    source = (s16 *)(sound_buffer + source_offset);                                                \
    for (i = 0; i < _length; i++)                                                                  \
    {                                                                                              \
        stream_base[i] = 0;                                                                        \
        source[i] = 0;                                                                             \
    }

static void* audio_handler(void *id)
{
    int length = SND_SAMPLES / 2;
    void *stream = malloc(SND_SAMPLES);
    u32 sample_length = length / 2;
    u32 _length;
    u32 i;
    s16 *stream_base = (s16 *)stream;
    s16 *source;
    s32 current_sample;

    while (is_running) {
        pa_threaded_mainloop_lock(mypulse.mainloop);
        while (is_running && pa_stream_writable_size(mypulse.stream) < (size_t)length) {
            pa_threaded_mainloop_wait(mypulse.mainloop);
        }
        pa_threaded_mainloop_unlock(mypulse.mainloop);

        if (!is_running) {
            break;
        }

        pthread_mutex_lock(&snd_mutex);
        while (((gbc_sound_buffer_index - sound_buffer_base) % BUFFER_SIZE) < sample_length && is_running) {
            pthread_cond_wait(&snd_cond, &snd_mutex);
        }

        if (global_enable_audio) {
            if ((sound_buffer_base + sample_length) >= BUFFER_SIZE) {
                u32 partial_length = (BUFFER_SIZE - sound_buffer_base) * 2;
                sound_copy(sound_buffer_base, partial_length, normal);
                source = (s16 *)sound_buffer;
                stream_base = (s16 *)stream + (partial_length / 2);
                sound_copy(0, length - partial_length, normal);
                stream_base = (s16 *)stream;
                sound_buffer_base = (length - partial_length) / 2;
            }
            else {
                sound_copy(sound_buffer_base, length, normal);
                sound_buffer_base += sample_length;
            }

            pa_threaded_mainloop_lock(mypulse.mainloop);
            pa_stream_write(mypulse.stream, stream, length, NULL, 0, PA_SEEK_RELATIVE);
            pa_threaded_mainloop_unlock(mypulse.mainloop);

        }
        else {
            if ((sound_buffer_base + sample_length) >= BUFFER_SIZE) {
                u32 partial_length = (BUFFER_SIZE - sound_buffer_base) * 2;
                sound_copy_null(sound_buffer_base, partial_length);
                source = (s16 *)sound_buffer;
                sound_copy_null(0, length - partial_length);
                sound_buffer_base = (length - partial_length) / 2;
            }
            else {
                sound_copy_null(sound_buffer_base, length);
                sound_buffer_base += sample_length;
            }

            memset(stream, 0, length);
            pa_threaded_mainloop_lock(mypulse.mainloop);
            pa_stream_write(mypulse.stream, stream, length, NULL, 0, PA_SEEK_RELATIVE);
            pa_threaded_mainloop_unlock(mypulse.mainloop);
        }

        pthread_cond_signal(&snd_cond);
        pthread_mutex_unlock(&snd_mutex);
    }

    free(stream);
    pthread_exit(NULL);
}

// Special thanks to blarrg for the LSFR frequency used in Meridian, as posted
// on the forum at http://meridian.overclocked.org:
// http://meridian.overclocked.org/cgi-bin/wwwthreads/showpost.pl?Board=merid
// angeneraldiscussion&Number=2069&page=0&view=expanded&mode=threaded&sb=4
// Hope you don't mind me borrowing it ^_-

void init_noise_table(u32 *table, u32 period, u32 bit_length)
{
    u32 shift_register = 0xFF;
    u32 mask = ~(1 << bit_length);
    s32 table_pos, bit_pos;
    u32 current_entry;
    u32 table_period = (period + 31) / 32;

    // Bits are stored in reverse order so they can be more easily moved to
    // bit 31, for sign extended shift down.

    for (table_pos = 0; table_pos < table_period; table_pos++)
    {
        current_entry = 0;
        for (bit_pos = 31; bit_pos >= 0; bit_pos--)
        {
            current_entry |= (shift_register & 0x01) << bit_pos;

            shift_register = ((1 & (shift_register ^ (shift_register >> 1))) << bit_length) |
                             ((shift_register >> 1) & mask);
        }

        table[table_pos] = current_entry;
    }
}

void reset_sound(void)
{
    direct_sound_struct *ds = direct_sound_channel;
    gbc_sound_struct *gs = gbc_sound_channel;
    u32 i;

    pthread_mutex_lock(&snd_mutex);

    sound_on = 0;
    sound_buffer_base = 0;
    sound_last_cpu_ticks = 0;
    memset(sound_buffer, 0, sizeof(sound_buffer));

    for (i = 0; i < 2; i++, ds++)
    {
        ds->buffer_index = 0;
        ds->status = DIRECT_SOUND_INACTIVE;
        ds->fifo_top = 0;
        ds->fifo_base = 0;
        ds->fifo_fractional = 0;
        ds->last_cpu_ticks = 0;
        memset(ds->fifo, 0, 32);
    }

    gbc_sound_buffer_index = 0;
    gbc_sound_last_cpu_ticks = 0;
    gbc_sound_partial_ticks = 0;

    gbc_sound_master_volume_left = 0;
    gbc_sound_master_volume_right = 0;
    gbc_sound_master_volume = 0;
    memset(wave_samples, 0, 64);

    for (i = 0; i < 4; i++, gs++)
    {
        gs->status = GBC_SOUND_INACTIVE;
        gs->sample_data = square_pattern_duty[2];
        gs->active_flag = 0;
    }

    pthread_mutex_unlock(&snd_mutex);
}

/* Safe on a partially initialized mypulse. Call without the mainloop lock. */
static void pulse_close(void)
{
    if (mypulse.mainloop) {
        pa_threaded_mainloop_stop(mypulse.mainloop);
    }
    if (mypulse.stream) {
        pa_stream_disconnect(mypulse.stream);
        pa_stream_unref(mypulse.stream);
        mypulse.stream = NULL;
    }
    if (mypulse.context) {
        pa_context_disconnect(mypulse.context);
        pa_context_unref(mypulse.context);
        mypulse.context = NULL;
    }
    if (mypulse.mainloop) {
        pa_threaded_mainloop_free(mypulse.mainloop);
        mypulse.mainloop = NULL;
    }
    mypulse.api = NULL;
}

void quit_sound(void)
{
    int thread_started = is_running;

    pthread_mutex_lock(&snd_mutex);
    gbc_sound_buffer_index = (sound_buffer_base + audio_buffer_size) % BUFFER_SIZE;
    is_running = 0;
    pthread_cond_broadcast(&snd_cond);
    pthread_mutex_unlock(&snd_mutex);

    if (mypulse.mainloop) {
        pa_threaded_mainloop_lock(mypulse.mainloop);
        pa_threaded_mainloop_signal(mypulse.mainloop, 0);
        pa_threaded_mainloop_unlock(mypulse.mainloop);
    }
    if (thread_started) {
        pthread_join(thread, NULL);
    }

    pulse_close();

    pthread_mutex_destroy(&snd_mutex);
    pthread_cond_destroy(&snd_cond);
}

static void pulse_context_state(pa_context *context, void *userdata)
{
    if (context) {
        switch (pa_context_get_state(context)) {
        case PA_CONTEXT_READY:
        case PA_CONTEXT_TERMINATED:
        case PA_CONTEXT_FAILED:
            pa_threaded_mainloop_signal(mypulse.mainloop, 0);
            break;
        case PA_CONTEXT_UNCONNECTED:
        case PA_CONTEXT_CONNECTING:
        case PA_CONTEXT_AUTHORIZING:
        case PA_CONTEXT_SETTING_NAME:
            break;
        }
    }
}

static void pulse_stream_state(pa_stream *stream, void *userdata)
{
    if (stream) {
        switch (pa_stream_get_state(stream)) {
        case PA_STREAM_READY:
        case PA_STREAM_FAILED:
        case PA_STREAM_TERMINATED:
            pa_threaded_mainloop_signal(mypulse.mainloop, 0);
            break;
        case PA_STREAM_UNCONNECTED:
        case PA_STREAM_CREATING:
            break;
        }
    }
}

static void pulse_stream_latency_update(pa_stream *stream, void *userdata)
{
    if (stream) {
        pa_threaded_mainloop_signal(mypulse.mainloop, 0);
    }
}

static void pulse_stream_request(pa_stream *stream, size_t length, void *userdata)
{
    if (stream) {
        pa_threaded_mainloop_signal(mypulse.mainloop, 0);
    }
}
int init_sound(int need_reset)
{
    audio_buffer_size = SND_SAMPLES;
    pthread_mutex_init(&snd_mutex, NULL);
    pthread_cond_init(&snd_cond, NULL);

    gbc_sound_tick_step = float_to_fp16_16(256.0f / sound_frequency);

    init_noise_table(noise_table15, 32767, 14);
    init_noise_table(noise_table7, 127, 6);

    if (need_reset) {
        reset_sound();
    }

    mypulse.mainloop = pa_threaded_mainloop_new();
    if (mypulse.mainloop == NULL) {
        error("failed to open PulseAudio device\n");
        return -1;
    }

    mypulse.api = pa_threaded_mainloop_get_api(mypulse.mainloop);
    mypulse.context = pa_context_new(mypulse.api, "GBA");
    if (mypulse.context == NULL) {
        error("failed to create PulseAudio context\n");
        pulse_close();
        return -1;
    }
    pa_context_set_state_callback(mypulse.context, pulse_context_state, &mypulse);
    if (pa_context_connect(mypulse.context, NULL, 0, NULL) < 0) {
        error("failed to connect PulseAudio context\n");
        pulse_close();
        return -1;
    }
    pa_threaded_mainloop_lock(mypulse.mainloop);
    if (pa_threaded_mainloop_start(mypulse.mainloop) < 0) {
        error("failed to start PulseAudio mainloop\n");
        pa_threaded_mainloop_unlock(mypulse.mainloop);
        pulse_close();
        return -1;
    }

    for (;;) {
        pa_context_state_t st = pa_context_get_state(mypulse.context);
        if (st == PA_CONTEXT_READY) {
            break;
        }
        if (!PA_CONTEXT_IS_GOOD(st)) {
            error("failed to connect PulseAudio context\n");
            pa_threaded_mainloop_unlock(mypulse.mainloop);
            pulse_close();
            return -1;
        }
        pa_threaded_mainloop_wait(mypulse.mainloop);
    }

    mypulse.spec.format = PA_SAMPLE_S16LE;
    mypulse.spec.channels = SND_CHANNELS;
    mypulse.spec.rate = SND_FREQ;
    mypulse.attr.tlength = pa_bytes_per_second(&mypulse.spec) / 25;
    if (mypulse.attr.tlength < SND_SAMPLES) {
        mypulse.attr.tlength = SND_SAMPLES;
    }
    mypulse.attr.minreq = SND_SAMPLES / 2;
    mypulse.attr.prebuf = SND_SAMPLES / 2;
    mypulse.attr.maxlength = (uint32_t)-1;
    mypulse.attr.fragsize = (uint32_t)-1;

    mypulse.stream = pa_stream_new(mypulse.context, "GBA", &mypulse.spec, NULL);
    if (mypulse.stream == NULL) {
        error("failed to create PulseAudio stream\n");
        pa_threaded_mainloop_unlock(mypulse.mainloop);
        pulse_close();
        return -1;
    }
    pa_stream_set_state_callback(mypulse.stream, pulse_stream_state, &mypulse);
    pa_stream_set_write_callback(mypulse.stream, pulse_stream_request, &mypulse);
    pa_stream_set_latency_update_callback(mypulse.stream, pulse_stream_latency_update, &mypulse);
    pa_stream_connect_playback(
        mypulse.stream,
        NULL,
        &mypulse.attr, 
        PA_STREAM_ADJUST_LATENCY | PA_STREAM_INTERPOLATE_TIMING | PA_STREAM_AUTO_TIMING_UPDATE,
        NULL,
        NULL
    );

    for (;;) {
        pa_stream_state_t st = pa_stream_get_state(mypulse.stream);
        if (st == PA_STREAM_READY) {
            break;
        }
        if (!PA_STREAM_IS_GOOD(st)) {
            error("failed to connect PulseAudio stream\n");
            pa_threaded_mainloop_unlock(mypulse.mainloop);
            pulse_close();
            return -1;
        }
        pa_threaded_mainloop_wait(mypulse.mainloop);
    }

    pa_threaded_mainloop_unlock(mypulse.mainloop);

    is_running = 1;
    if (pthread_create(&thread, NULL, audio_handler, (void *)NULL) != 0) {
        error("failed to create audio thread\n");
        is_running = 0;
        pulse_close();
        return -1;
    }

    return 0;
}

void audio_pause(int pause)
{
    pa_operation *op;

    if (mypulse.stream == NULL) {
        return;
    }

    pa_threaded_mainloop_lock(mypulse.mainloop);

    op = pa_stream_cork(mypulse.stream, pause, NULL, NULL);

    if (op)
        pa_operation_unref(op);

    pa_threaded_mainloop_unlock(mypulse.mainloop);
}

#define sound_savestate_builder(type)                                                              \
    void sound_##type##_savestate(file_tag_type savestate_file)                                    \
    {                                                                                              \
        file_##type##_variable(savestate_file, sound_on);                                          \
        file_##type##_variable(savestate_file, sound_buffer_base);                                 \
        file_##type##_variable(savestate_file, sound_last_cpu_ticks);                              \
        file_##type##_variable(savestate_file, gbc_sound_buffer_index);                            \
        file_##type##_variable(savestate_file, gbc_sound_last_cpu_ticks);                          \
        file_##type##_variable(savestate_file, gbc_sound_partial_ticks);                           \
        file_##type##_variable(savestate_file, gbc_sound_master_volume_left);                      \
        file_##type##_variable(savestate_file, gbc_sound_master_volume_right);                     \
        file_##type##_variable(savestate_file, gbc_sound_master_volume);                           \
        file_##type##_array(savestate_file, wave_samples);                                         \
        file_##type##_array(savestate_file, direct_sound_channel);                                 \
        file_##type##_array(savestate_file, gbc_sound_channel);                                    \
    }

sound_savestate_builder(read);
sound_savestate_builder(write_mem);
