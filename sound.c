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
#include <sys/ioctl.h>
#include <fcntl.h>
#include <sound/asound.h>

#include <SDL.h>

#include "cpu.h"
#include "main.h"
#include "timer.h"
#include "sound.h"
#include "memory.h"

extern mygba_t mygba;

int8_t square_pattern_duty[4][8] = {
    { 0xF8, 0xF8, 0xF8, 0xF8, 0x07, 0xF8, 0xF8, 0xF8 },
    { 0xF8, 0xF8, 0xF8, 0xF8, 0x07, 0x07, 0xF8, 0xF8 },
    { 0xF8, 0xF8, 0x07, 0x07, 0x07, 0x07, 0xF8, 0xF8 },
    { 0x07, 0x07, 0x07, 0x07, 0xF8, 0xF8, 0x07, 0x07 },
};

static SDL_cond *cond = NULL;
static SDL_mutex *mutex = NULL;
static int16_t *buf_addr = NULL;
static uint32_t buf_size = 0;
static uint32_t noise_table7[4] = { 0 };
static uint32_t noise_table15[1024] = { 0 };

static const uint32_t direct_sound_vol[8] = {
    fixed_div(0, 7, 12),
    fixed_div(1, 7, 12),
    fixed_div(2, 7, 12),
    fixed_div(3, 7, 12),
    fixed_div(4, 7, 12),
    fixed_div(5, 7, 12),
    fixed_div(6, 7, 12),
    fixed_div(7, 7, 12)
};

static const uint32_t gbc_sound_vol[4] = {
    1, 2, 4, 0
};

static const uint32_t gbc_sound_env_vol[16] = {
    fixed_div(0, 15, 14),
    fixed_div(1, 15, 14),
    fixed_div(2, 15, 14),
    fixed_div(3, 15, 14),
    fixed_div(4, 15, 14),
    fixed_div(5, 15, 14),
    fixed_div(6, 15, 14),
    fixed_div(7, 15, 14),
    fixed_div(8, 15, 14),
    fixed_div(9, 15, 14),
    fixed_div(10, 15, 14),
    fixed_div(11, 15, 14),
    fixed_div(12, 15, 14),
    fixed_div(13, 15, 14),
    fixed_div(14, 15, 14),
    fixed_div(15, 15, 14)
};

static int sound_timer_queue(direct_sound_struct *ds, int8_t value)
{
    ds->fifo[ds->fifo_top] = value;
    ds->fifo_top = (ds->fifo_top + 1) % 32;
    return 0;
}

int sound_timer_queue8(uint32_t channel, uint8_t value)
{
    direct_sound_struct *ds = mygba.snd.direct_sound.ch + channel;

    sound_timer_queue(ds, value);
    return 0;
}

int sound_timer_queue16(uint32_t channel, uint16_t value)
{
    direct_sound_struct *ds = mygba.snd.direct_sound.ch + channel;

    sound_timer_queue(ds, value & 0xff);
    sound_timer_queue(ds, value >> 8);
    return 0;
}

int sound_timer_queue32(uint32_t channel, uint32_t value)
{
    direct_sound_struct *ds = mygba.snd.direct_sound.ch + channel;

    sound_timer_queue(ds, value & 0xff);
    sound_timer_queue(ds, (value >> 8) & 0xff);
    sound_timer_queue(ds, (value >> 16) & 0xff);
    sound_timer_queue(ds, value >> 24);
    return 0;
}

int sound_timer(uint32_t freq_step, uint32_t channel)
{
    direct_sound_struct *ds = mygba.snd.direct_sound.ch + channel;

    uint32_t fifo_fractional = ds->fifo_fractional;
    uint32_t buffer_index = ds->buffer_index;
    int16_t current_sample = 0;

    current_sample = ds->fifo[ds->fifo_base] << 4;
    ds->fifo_base = (ds->fifo_base + 1) % 32;

    if (mygba.snd.enable) {
        if (ds->volume == DIRECT_SOUND_VOLUME_50) {
            current_sample >>= 1;
        }

        switch (ds->status) {
        case DIRECT_SOUND_INACTIVE:
            while (fifo_fractional <= 0xffffff) {
                fifo_fractional += freq_step;
                buffer_index = (buffer_index + 2) % SND_BUF_SIZE;
            }
            break;

        case DIRECT_SOUND_RIGHT:
            while (fifo_fractional <= 0xffffff) {
                buf_addr[buffer_index + 1] += current_sample;
                fifo_fractional += freq_step;
                buffer_index = (buffer_index + 2) % SND_BUF_SIZE;
            }
            break;

        case DIRECT_SOUND_LEFT:
            while (fifo_fractional <= 0xffffff) {
                buf_addr[buffer_index] += current_sample;
                fifo_fractional += freq_step;
                buffer_index = (buffer_index + 2) % SND_BUF_SIZE;
            }
            break;

        case DIRECT_SOUND_LEFTRIGHT:
            while (fifo_fractional <= 0xffffff) {
                buf_addr[buffer_index] += current_sample;
                buf_addr[buffer_index + 1] += current_sample;
                fifo_fractional += freq_step;
                buffer_index = (buffer_index + 2) % SND_BUF_SIZE;
            }
            break;
        }
    }
    else {
        while (fifo_fractional <= 0xffffff) {
            fifo_fractional += freq_step;
            buffer_index = (buffer_index + 2) % SND_BUF_SIZE;
        }
    }

    ds->buffer_index = buffer_index;
    ds->fifo_fractional = fp8_24_fractional_part(fifo_fractional);

    if (((ds->fifo_top - ds->fifo_base) % 32) <= 16) {
        if (mygba.mem.dma[1].direct_sound_channel == channel) {
            dma_transfer(mygba.mem.dma + 1);
        }

        if (mygba.mem.dma[2].direct_sound_channel == channel) {
            dma_transfer(mygba.mem.dma + 2);
        }
    }

    return 0;
}

void sound_reset_fifo(uint32_t channel)
{
    direct_sound_struct *ds = mygba.snd.direct_sound.ch + channel;
    memset(ds->fifo, 0, 32);
}

static void gbc_sound_update_volume(const gbc_sound_struct *gs, uint32_t env, int32_t *left, int32_t *right)
{
    uint32_t base = env ? gbc_sound_env_vol[gs->envelope_volume] : gs->wave_volume;
    uint32_t master = gbc_sound_vol[mygba.snd.gbc_sound.vol_master];

    *left = base * direct_sound_vol[mygba.snd.gbc_sound.vol_left] * master;
    *right = base * direct_sound_vol[mygba.snd.gbc_sound.vol_right] * master;
}

static void gbc_sound_update_tone_sweep(gbc_sound_struct *gs, uint32_t *freq_step)
{
    if (gs->sweep_status) {
        uint32_t sweep_ticks = gs->sweep_ticks - 1;

        if (sweep_ticks == 0) {
            uint32_t rate = gs->rate;

            if (gs->sweep_direction) {
                rate = rate - (rate >> gs->sweep_shift);
            }
            else {
                rate = rate + (rate >> gs->sweep_shift);
            }

            if (rate > 2048) {
                rate = 2048;
            }

            *freq_step = float_to_fp16_16(((131072.0f / (2048 - rate)) * 8.0f) / SND_FREQ);

            gs->freq_step = *freq_step;
            gs->rate = rate;

            sweep_ticks = gs->sweep_initial_ticks;
        }
        gs->sweep_ticks = sweep_ticks;
    }
}

static void gbc_sound_update_tone_envelope(gbc_sound_struct *gs, int32_t *volume_left, int32_t *volume_right)
{
    if (gs->envelope_status) {
        uint32_t envelope_ticks = gs->envelope_ticks - 1;

        if (envelope_ticks == 0) {
            if (gs->envelope_direction) {
                if (gs->envelope_volume != 15) {
                    gs->envelope_volume++;
                }
            }
            else {
                if (gs->envelope_volume != 0) {
                    gs->envelope_volume--;
                }
            }

            gbc_sound_update_volume(gs, 1, volume_left, volume_right);
            gs->envelope_ticks = gs->envelope_initial_ticks;
        }
        else {
            gs->envelope_ticks = envelope_ticks;
        }
    }
}

static int gbc_sound_update_tone_counters(gbc_sound_struct *gs, uint32_t envelope, uint32_t sweep, uint32_t *tick_counter, uint32_t *freq_step, int32_t *volume_left, int32_t *volume_right)
{
    *tick_counter += float_to_fp16_16(256.0f / SND_FREQ);
    if (*tick_counter > 0xffff) {
        if (gs->length_status) {
            uint32_t length_ticks = gs->length_ticks - 1;
            gs->length_ticks = length_ticks;

            if (length_ticks == 0) {
                gs->active = 0;
                return 0;
            }
        }

        if (envelope) {
            gbc_sound_update_tone_envelope(gs, volume_left, volume_right);
        }
        if (sweep) {
            gbc_sound_update_tone_sweep(gs, freq_step);
        }

        *tick_counter &= 0xFFFF;
    }

    return 1;
}

static void gbc_sound_render_channel(gbc_sound_struct *gs, const int8_t *sample_data, uint32_t sample_length, gbc_render_type type, uint32_t envelope, uint32_t sweep, uint32_t buffer_ticks)
{
    uint32_t i;
    uint32_t buffer_index = mygba.snd.gbc_sound.buf_index;
    uint32_t sample_index = gs->sample_index;
    uint32_t freq_step = gs->freq_step;
    uint32_t tick_counter = gs->tick_counter;
    int32_t volume_left, volume_right;
    int32_t current_sample;
    int render_left = (gs->status == GBC_SOUND_LEFT) || (gs->status == GBC_SOUND_LEFTRIGHT);
    int render_right = (gs->status == GBC_SOUND_RIGHT) || (gs->status == GBC_SOUND_LEFTRIGHT);
    const uint32_t *noise_table = (type == GBC_RENDER_NOISE_HALF) ? noise_table7 : noise_table15;
    uint32_t noise_wrap = (type == GBC_RENDER_NOISE_HALF) ? GBC_NOISE_WRAP_HALF : GBC_NOISE_WRAP_FULL;

    gbc_sound_update_volume(gs, envelope, &volume_left, &volume_right);

    if (render_left || render_right) {
        for (i = 0; i < buffer_ticks; i++) {
            if (type == GBC_RENDER_SAMPLES) {
                current_sample = sample_data[fp16_16_to_u32(sample_index) % sample_length];
            }
            else {
                uint32_t pos = fp16_16_to_u32(sample_index);
                current_sample = ((int32_t)(noise_table[pos >> 5] << (pos & 0x1F)) >> 31) & 0x0F;
            }

            if (render_right) {
                buf_addr[buffer_index + 1] += (current_sample * volume_right) >> 22;
            }
            if (render_left) {
                buf_addr[buffer_index] += (current_sample * volume_left) >> 22;
            }

            sample_index += freq_step;
            if (type != GBC_RENDER_SAMPLES) {
                if (sample_index >= u32_to_fp16_16(noise_wrap))
                    sample_index -= u32_to_fp16_16(noise_wrap);
            }

            buffer_index = (buffer_index + 2) % SND_BUF_SIZE;

            if (!gbc_sound_update_tone_counters(gs, envelope, sweep, &tick_counter, &freq_step, &volume_left, &volume_right)) {
                break;
            }
        }
    }

    gs->sample_index = sample_index;
    gs->tick_counter = tick_counter;
}

static void gbc_sound_load_wave_ram(uint32_t bank)
{
    uint32_t i, i2;
    const uint8_t *wave_ram = ((uint8_t *)io_registers) + 0x90;
    int8_t *wave_bank = mygba.snd.wave + (bank * 32);

    for (i = 0, i2 = 0; i < 16; i++, i2 += 2) {
        uint8_t current_sample = wave_ram[i];
        wave_bank[i2] = (((current_sample >> 4) & 0x0F) - 8);
        wave_bank[i2 + 1] = ((current_sample & 0x0F) - 8);
    }
}

void update_gbc_sound(uint32_t cpu_ticks)
{
    uint32_t buffer_ticks = float_to_fp16_16((float)(cpu_ticks - mygba.snd.cpu_ticks) * SND_FREQ / GBA_XTAL);
    gbc_sound_struct *gs = mygba.snd.gbc_sound.ch;
    uint32_t sound_status = address16(io_registers, 0x84) & 0xFFF0;

    mygba.snd.gbc_sound.ticks += fp16_16_fractional_part(buffer_ticks);
    buffer_ticks = fp16_16_to_u32(buffer_ticks);

    if (mygba.snd.gbc_sound.ticks > 0xFFFF) {
        buffer_ticks += 1;
        mygba.snd.gbc_sound.ticks &= 0xFFFF;
    }

    SDL_LockMutex(mutex);
    if (((mygba.snd.gbc_sound.buf_index - mygba.snd.direct_sound.off) % SND_BUF_SIZE) >= (buf_size * 2)) {
        while (((mygba.snd.gbc_sound.buf_index - mygba.snd.direct_sound.off) % SND_BUF_SIZE) > (buf_size * 3 / 2)) {
            SDL_CondWait(cond, mutex);
        }
    }

    if (mygba.snd.enable) {
        gs = mygba.snd.gbc_sound.ch + 0;
        if (gs->active) {
            sound_status |= 0x01;
            gbc_sound_render_channel(gs, gs->sample_data, 8, GBC_RENDER_SAMPLES, 1, 1, buffer_ticks);
        }

        gs = mygba.snd.gbc_sound.ch + 1;
        if (gs->active) {
            sound_status |= 0x02;
            gbc_sound_render_channel(gs, gs->sample_data, 8, GBC_RENDER_SAMPLES, 1, 0, buffer_ticks);
        }

        gs = mygba.snd.gbc_sound.ch + 2;
        if (gbc_sound_wave_update) {
            gbc_sound_load_wave_ram((gs->wave_bank == 1) ? 1 : 0);

            gbc_sound_wave_update = 0;
        }

        if ((gs->active) && (gs->master_enable)) {
            sound_status |= 0x04;
            if (gs->wave_type == 0) {
                const int8_t *sample_data = mygba.snd.wave + ((gs->wave_bank == 1) ? 32 : 0);
                gbc_sound_render_channel(gs, sample_data, 32, GBC_RENDER_SAMPLES, 0, 0, buffer_ticks);
            }
            else {
                gbc_sound_render_channel(gs, mygba.snd.wave, 64, GBC_RENDER_SAMPLES, 0, 0, buffer_ticks);
            }
        }

        gs = mygba.snd.gbc_sound.ch + 3;
        if (gs->active) {
            sound_status |= 0x08;
            if (gs->noise_type == 1) {
                gbc_sound_render_channel(gs, NULL, 0, GBC_RENDER_NOISE_HALF, 1, 0, buffer_ticks);
            }
            else {
                gbc_sound_render_channel(gs, NULL, 0, GBC_RENDER_NOISE_FULL, 1, 0, buffer_ticks);
            }
        }
    }

    address16(io_registers, 0x84) = sound_status;

    mygba.snd.cpu_ticks = cpu_ticks;
    mygba.snd.gbc_sound.buf_index = (mygba.snd.gbc_sound.buf_index + (buffer_ticks * 2)) % SND_BUF_SIZE;

    SDL_UnlockMutex(mutex);
    SDL_CondSignal(cond);
}

static void sound_copy(int16_t *dest, uint32_t source_offset, uint32_t samples, int copy)
{
    uint32_t i;
    int16_t *source = buf_addr + source_offset;

    for (i = 0; i < samples; i++) {
        if (copy) {
            int32_t current_sample = source[i];

            if (current_sample > 2047) {
                current_sample = 2047;
            }
            if (current_sample < -2048) {
                current_sample = -2048;
            }

            dest[i] = current_sample << 4;
        }
        else {
            dest[i] = 0;
        }
        source[i] = 0;
    }
}

void sound_callback(void *userdata, Uint8 *stream, int length)
{
    uint32_t sample_length = length / 2;
    int16_t *stream_base = (int16_t *)stream;

    SDL_LockMutex(mutex);

    while (((mygba.snd.gbc_sound.buf_index - mygba.snd.direct_sound.off) % SND_BUF_SIZE) < sample_length && mygba.snd.running) {
        SDL_CondWait(cond, mutex);
    }

    if ((mygba.snd.direct_sound.off + sample_length) >= SND_BUF_SIZE) {
        uint32_t partial_length = SND_BUF_SIZE - mygba.snd.direct_sound.off;

        sound_copy(stream_base, mygba.snd.direct_sound.off, partial_length, mygba.snd.enable);
        sound_copy(stream_base + partial_length, 0, sample_length - partial_length, mygba.snd.enable);
        mygba.snd.direct_sound.off = sample_length - partial_length;
    }
    else {
        sound_copy(stream_base, mygba.snd.direct_sound.off, sample_length, mygba.snd.enable);
        mygba.snd.direct_sound.off += sample_length;
    }

    SDL_CondSignal(cond);
    SDL_UnlockMutex(mutex);
}

/*
 * Output volume (xt897): adjust the codec's digital gain directly.
 * 0..124 where 84 = 0 dB, 1 dB per step.
 *   speaker   -> "RX3 Digital Volume"
 *   headphone -> "RX1 Digital Volume" + "RX2 Digital Volume"
 * The output is chosen by MYGBA_AUDIO_OUT (set by run.sh), falling back to
 * the headphone jack state in /sys/class/switch/h2w/state.
 */
#define SND_VOL_CTL_DEV  "/dev/snd/controlC0"
#define SND_VOL_H2W      "/sys/class/switch/h2w/state"
#define SND_VOL_MIN      0
#define SND_VOL_MAX      84
#define SND_VOL_STEP     4

static int is_headphone(void)
{
    const char *out = getenv("MYGBA_AUDIO_OUT");
    char buf[8] = { 0 };
    int fd = -1;

    if (out) {
        return !strcmp(out, "headphone");
    }

    fd = open(SND_VOL_H2W, O_RDONLY);
    if (fd < 0) {
        return 0;
    }
    if (read(fd, buf, sizeof(buf) - 1) <= 0) {
        buf[0] = '0';
    }
    close(fd);
    return buf[0] != '0';
}

static unsigned int find_vol_numid(int fd, const char *name)
{
    struct snd_ctl_elem_list list = { 0 };
    struct snd_ctl_elem_id *ids = NULL;
    unsigned int i, numid = 0;

    if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_LIST, &list) < 0 || list.count == 0) {
        return 0;
    }

    ids = calloc(list.count, sizeof(*ids));
    if (!ids) {
        return 0;
    }

    list.space = list.count;
    list.pids = ids;
    if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_LIST, &list) == 0) {
        for (i = 0; i < list.used; i++) {
            if (!strcmp((char *)ids[i].name, name)) {
                numid = ids[i].numid;
                break;
            }
        }
    }
    free(ids);
    return numid;
}

static int write_vol(int fd, unsigned int numid, long v)
{
    struct snd_ctl_elem_value val = { 0 };

    val.id.numid = numid;
    val.value.integer.value[0] = v;
    return ioctl(fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &val);
}

static int change_volume(int delta)
{
    static int inited = 0;
    static int headphone = 0;
    static unsigned int numid[2] = { 0 };
    struct snd_ctl_elem_value val = { 0 };
    long v = 0;
    int fd = open(SND_VOL_CTL_DEV, O_RDWR);

    if (fd < 0) {
        return -1;
    }

    if (!inited) {
        headphone = is_headphone();
        if (headphone) {
            numid[0] = find_vol_numid(fd, "RX1 Digital Volume");
            numid[1] = find_vol_numid(fd, "RX2 Digital Volume");
        }
        else {
            numid[0] = find_vol_numid(fd, "RX3 Digital Volume");
        }
        inited = 1;
    }

    val.id.numid = numid[0];
    if (!numid[0] || ioctl(fd, SNDRV_CTL_IOCTL_ELEM_READ, &val) < 0) {
        close(fd);
        return -1;
    }

    v = val.value.integer.value[0] + delta;
    if (v < SND_VOL_MIN) {
        v = SND_VOL_MIN;
    }
    if (v > SND_VOL_MAX) {
        v = SND_VOL_MAX;
    }

    if (write_vol(fd, numid[0], v) < 0 || (headphone && numid[1] && write_vol(fd, numid[1], v) < 0)) {
        close(fd);
        return -1;
    }

    close(fd);
    printf("%s volume %ld (%+ld dB)\n", headphone ? "headphone" : "speaker", v, v - 84);
    return (int)v;
}

int sound_volume_up(void)
{
    return change_volume(SND_VOL_STEP);
}

int sound_volume_down(void)
{
    return change_volume(-SND_VOL_STEP);
}

void init_noise_table(uint32_t *table, uint32_t period, uint32_t bit_length)
{
    uint32_t shift_register = 0xff;
    uint32_t mask = ~(1 << bit_length);
    int32_t table_pos, bit_pos;
    uint32_t current_entry;
    uint32_t table_period = (period + 31) / 32;

    for (table_pos = 0; table_pos < table_period; table_pos++) {
        current_entry = 0;
        for (bit_pos = 31; bit_pos >= 0; bit_pos--) {
            current_entry |= (shift_register & 0x01) << bit_pos;

            shift_register = ((1 & (shift_register ^ (shift_register >> 1))) << bit_length) | ((shift_register >> 1) & mask);
        }

        table[table_pos] = current_entry;
    }
}

int reset_sound(void)
{
    uint32_t i = 0;
    gbc_sound_struct *gs = mygba.snd.gbc_sound.ch;
    direct_sound_struct *ds = mygba.snd.direct_sound.ch;

    SDL_LockMutex(mutex);

    mygba.snd.direct_sound.off = 0;
    mygba.snd.cpu_ticks = 0;
    memset(buf_addr, 0, SND_BUF_SIZE * sizeof(int16_t));

    for (i = 0; i < 2; i++, ds++) {
        ds->buffer_index = 0;
        ds->status = DIRECT_SOUND_INACTIVE;
        ds->fifo_top = 0;
        ds->fifo_base = 0;
        ds->fifo_fractional = 0;
        ds->last_cpu_ticks = 0;
        memset(ds->fifo, 0, 32);
    }

    mygba.snd.gbc_sound.buf_index = 0;
    mygba.snd.gbc_sound.ticks = 0;

    mygba.snd.gbc_sound.vol_left = 0;
    mygba.snd.gbc_sound.vol_right = 0;
    mygba.snd.gbc_sound.vol_master = 0;
    memset(mygba.snd.wave, 0, 64);

    for (i = 0; i < 4; i++, gs++) {
        gs->status = GBC_SOUND_INACTIVE;
        gs->sample_data = square_pattern_duty[2];
        gs->active = 0;
    }

    SDL_UnlockMutex(mutex);

    return 0;
}

int quit_sound(void)
{
    SDL_PauseAudio(1);

    SDL_LockMutex(mutex);
    mygba.snd.gbc_sound.buf_index = (mygba.snd.direct_sound.off + buf_size) % SND_BUF_SIZE;
    mygba.snd.running = 0;
    SDL_CondBroadcast(cond);
    SDL_UnlockMutex(mutex);
    SDL_CloseAudio();
    SDL_DestroyMutex(mutex);
    mutex = NULL;
    SDL_DestroyCond(cond);
    if (buf_addr) {
        free(buf_addr);
        buf_addr = NULL;
    }

    return 0;
}

int init_sound(void)
{
    mygba.snd.enable = 0;
    mygba.snd.running = 1;
    buf_addr = malloc(SND_BUF_SIZE * 2);
    SDL_AudioSpec desired_spec = {
        SND_FREQ,
        AUDIO_S16,
        2,
        0,
        512,
        0,
        0,
        sound_callback,
        NULL
    };

    cond = SDL_CreateCond();
    mutex = SDL_CreateMutex();

    if (SDL_OpenAudio(&desired_spec, NULL) < 0) {
        error("failed to open audio (%s)\n", SDL_GetError());
        return -1;
    }

    buf_size = desired_spec.size;
    init_noise_table(noise_table15, 32767, 14);
    init_noise_table(noise_table7, 127, 6);

    reset_sound();
    SDL_PauseAudio(0);

    return 0;
}

int gbc_sound_tone_control_low(uint32_t channel, uint32_t address, uint32_t value)
{
    uint32_t initial_volume = (value >> 12) & 0x0f;
    uint32_t envelope_ticks = ((value >> 8) & 0x07) * 4;

    mygba.snd.gbc_sound.ch[channel].length_ticks = 64 - (value & 0x3f);
    mygba.snd.gbc_sound.ch[channel].sample_data = square_pattern_duty[(value >> 6) & 0x03];
    mygba.snd.gbc_sound.ch[channel].envelope_direction = (value >> 11) & 1;
    mygba.snd.gbc_sound.ch[channel].envelope_initial_volume = initial_volume;
    mygba.snd.gbc_sound.ch[channel].envelope_volume = initial_volume;
    mygba.snd.gbc_sound.ch[channel].envelope_initial_ticks = envelope_ticks;
    mygba.snd.gbc_sound.ch[channel].envelope_ticks = envelope_ticks;
    mygba.snd.gbc_sound.ch[channel].envelope_status = (envelope_ticks != 0);
    mygba.snd.gbc_sound.ch[channel].envelope_volume = initial_volume;
    gbc_sound_update = 1;
    address16(io_registers, address) = value;

    return 0;
}

int gbc_sound_tone_control_high(uint32_t channel, uint32_t address, uint32_t value)
{
    uint32_t rate = value & 0x7ff;

    mygba.snd.gbc_sound.ch[channel].rate = rate;
    mygba.snd.gbc_sound.ch[channel].freq_step = float_to_fp16_16(((131072.0 / (2048 - rate)) * 8.0) / SND_FREQ);
    mygba.snd.gbc_sound.ch[channel].length_status = (value >> 14) & 0x01;
    if (value & 0x8000) {
        mygba.snd.gbc_sound.ch[channel].active = 1;
        mygba.snd.gbc_sound.ch[channel].sample_index -= float_to_fp16_16(1.0 / 12.0);
        mygba.snd.gbc_sound.ch[channel].envelope_ticks = mygba.snd.gbc_sound.ch[channel].envelope_initial_ticks;
        mygba.snd.gbc_sound.ch[channel].envelope_volume = mygba.snd.gbc_sound.ch[channel].envelope_initial_volume;
    }

    gbc_sound_update = 1;
    address16(io_registers, address) = value;
    return 0;
}

int gbc_sound_tone_control_sweep(uint32_t value)
{
    uint32_t sweep_ticks = ((value >> 4) & 0x07) * 2;

    mygba.snd.gbc_sound.ch[0].sweep_shift = value & 0x07;
    mygba.snd.gbc_sound.ch[0].sweep_direction = (value >> 3) & 0x01;
    mygba.snd.gbc_sound.ch[0].sweep_status = (value != 8);
    mygba.snd.gbc_sound.ch[0].sweep_ticks = sweep_ticks;
    mygba.snd.gbc_sound.ch[0].sweep_initial_ticks = sweep_ticks;
    gbc_sound_update = 1;
    address16(io_registers, 0x60) = value;

    return 0;
}

int gbc_sound_wave_control(uint32_t value)
{
    mygba.snd.gbc_sound.ch[2].wave_type = (value >> 5) & 0x01;
    mygba.snd.gbc_sound.ch[2].wave_bank = (value >> 6) & 0x01;
    if (value & 0x80) {
        mygba.snd.gbc_sound.ch[2].master_enable = 1;
    }
    else {
        mygba.snd.gbc_sound.ch[2].master_enable = 0;
    }

    gbc_sound_update = 1;
    address16(io_registers, 0x70) = value;

    return 0;
}

int gbc_sound_tone_control_low_wave(uint32_t value)
{
    const uint32_t vol[4] = { 0, 16384, 8192, 4096 };

    mygba.snd.gbc_sound.ch[2].length_ticks = 256 - (value & 0xff);
    if ((value >> 15) & 1) {
        mygba.snd.gbc_sound.ch[2].wave_volume = 12288;
    }
    else {
        mygba.snd.gbc_sound.ch[2].wave_volume = vol[(value >> 13) & 3];
    }
    gbc_sound_update = 1;
    address16(io_registers, 0x72) = value;

    return 0;
}

int gbc_sound_tone_control_high_wave(uint32_t value)
{
    uint32_t rate = value & 0x7ff;

    mygba.snd.gbc_sound.ch[2].rate = rate;
    mygba.snd.gbc_sound.ch[2].freq_step = float_to_fp16_16((2097152.0 / (2048 - rate)) / SND_FREQ);
    mygba.snd.gbc_sound.ch[2].length_status = (value >> 14) & 0x01;
    if (value & 0x8000) {
        mygba.snd.gbc_sound.ch[2].sample_index = 0;
        mygba.snd.gbc_sound.ch[2].active = 1;
    }
    gbc_sound_update = 1;
    address16(io_registers, 0x74) = value;

    return 0;
}

int gbc_sound_noise_control(uint32_t value)
{
    uint32_t dividing_ratio = value & 0x07;
    uint32_t frequency_shift = (value >> 4) & 0x0f;

    if (dividing_ratio == 0) {
        mygba.snd.gbc_sound.ch[3].freq_step = float_to_fp16_16(1048576.0 / (1 << (frequency_shift + 1)) / SND_FREQ);
    }
    else {
        mygba.snd.gbc_sound.ch[3].freq_step = float_to_fp16_16(524288.0 / (dividing_ratio * (1 << (frequency_shift + 1))) / SND_FREQ);
    }
    mygba.snd.gbc_sound.ch[3].noise_type = (value >> 3) & 1;
    mygba.snd.gbc_sound.ch[3].length_status = (value >> 14) & 1;
    if (value & 0x8000) {
        mygba.snd.gbc_sound.ch[3].sample_index = 0;
        mygba.snd.gbc_sound.ch[3].active = 1;
        mygba.snd.gbc_sound.ch[3].envelope_ticks = mygba.snd.gbc_sound.ch[3].envelope_initial_ticks;
        mygba.snd.gbc_sound.ch[3].envelope_volume = mygba.snd.gbc_sound.ch[3].envelope_initial_volume;
    }
    gbc_sound_update = 1;
    address16(io_registers, 0x7c) = value;

    return 0;
}

static int gbc_trigger_sound_channel(uint32_t channel, uint32_t value)
{
    mygba.snd.gbc_sound.vol_right = value & 0x07;
    mygba.snd.gbc_sound.vol_left = (value >> 4) & 0x07;
    mygba.snd.gbc_sound.ch[channel].status = ((value >> (channel + 8)) & 0x01) | ((value >> (channel + 11)) & 0x03);

    return 0;
}

int trigger_gbc_sound(uint32_t value)
{
    gbc_trigger_sound_channel(0, value);
    gbc_trigger_sound_channel(1, value);
    gbc_trigger_sound_channel(2, value);
    gbc_trigger_sound_channel(3, value);
    address16(io_registers, 0x80) = value;

    return 0;
}

int trigger_direct_sound(uint32_t value)
{
    mygba.timer[0].ds_sel = (((value >> 10) & 1) == 0) | ((((value >> 14) & 1) == 0) << 1);
    mygba.timer[1].ds_sel = (((value >> 10) & 1) == 1) | ((((value >> 14) & 1) == 1) << 1);
    mygba.snd.direct_sound.ch[0].volume = (value >> 2) & 1;
    mygba.snd.direct_sound.ch[0].status = (value >> 8) & 3;
    mygba.snd.direct_sound.ch[1].volume = (value >> 3) & 1;
    mygba.snd.direct_sound.ch[1].status = (value >> 12) & 3;
    mygba.snd.gbc_sound.vol_master = value & 3;

    if ((value >> 11) & 0x01) {
        sound_reset_fifo(0);
    }
    if ((value >> 15) & 0x01) {
        sound_reset_fifo(1);
    }
    address16(io_registers, 0x82) = value;

    return 0;
}

int enable_sound(uint32_t value)
{
    if (value & 0x80) {
        if (mygba.snd.enable == 0) {
            mygba.snd.enable = 1;
        }
    }
    else {
        for (int i = 0; i < 4; i++) {
            mygba.snd.gbc_sound.ch[i].active = 0;
        }
        mygba.snd.enable = 0;
    }
    address16(io_registers, 0x84) = (address16(io_registers, 0x84) & 0x000f) | (value & 0xfff0);

    return 0;
}

