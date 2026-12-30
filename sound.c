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
#include <signal.h>
#include <errno.h>

#include <pthread.h>
#include <sys/soundcard.h>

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

static pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_t snd_thread;
static int snd_thread_started = 0;
// thread lifetime: mygba.snd.running is cleared by init_main() on every reset
static volatile int snd_thread_run = 0;
static int dsp_fd = -1;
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

    pthread_mutex_lock(&mutex);
    if (((mygba.snd.gbc_sound.buf_index - mygba.snd.direct_sound.off) % SND_BUF_SIZE) >= (buf_size * 2)) {
        while (((mygba.snd.gbc_sound.buf_index - mygba.snd.direct_sound.off) % SND_BUF_SIZE) > (buf_size * 3 / 2)) {
            pthread_cond_wait(&cond, &mutex);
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

    pthread_mutex_unlock(&mutex);
    pthread_cond_signal(&cond);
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

void sound_callback(void *userdata, uint8_t *stream, int length)
{
    uint32_t sample_length = length / 2;
    int16_t *stream_base = (int16_t *)stream;

    pthread_mutex_lock(&mutex);

    while (((mygba.snd.gbc_sound.buf_index - mygba.snd.direct_sound.off) % SND_BUF_SIZE) < sample_length && mygba.snd.running) {
        pthread_cond_wait(&cond, &mutex);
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

    pthread_cond_signal(&cond);
    pthread_mutex_unlock(&mutex);
}

/*
 * Output volume (xt897): adjust the codec's digital gain directly.
 * 0..124 where 84 = 0 dB, 1 dB per step.
 *   speaker   -> "RX3 Digital Volume"
 *   headphone -> "RX1 Digital Volume" + "RX2 Digital Volume"
 * The output is the headphone jack state in /sys/class/switch/h2w/state,
 * unless MYGBA_AUDIO_OUT=speaker|headphone forces one.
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

/*
 * Audio route (xt897): connect the MultiMedia5 front-end (/dev/adsp, low
 * latency) to the speaker or headphone before /dev/adsp is opened,
 * and put the codec back to its idle values on exit.
 */
#define SND_SPK_GAIN     9      // LINEOUT1/3, 0..12
#define SND_SPK_DIG      60     // RX3 digital, 0..124 (84 = 0 dB)
#define SND_HP_GAIN      10     // HPHL/HPHR, 0..12
#define SND_HP_DIG       60     // RX1/RX2 digital, 0..124 (84 = 0 dB)
#define SND_ROUTE_MAX    16

typedef struct {
    const char *name;
    const char *on;
    const char *off;
} route_item;

typedef struct {
    unsigned int numid;
    unsigned int count;
    int enumerated;
    long off;
} route_restore;

static route_restore route_saved[SND_ROUTE_MAX];
static int route_saved_cnt = 0;

/* value string -> number; enum item names are looked up */
static int ctl_value(int fd, struct snd_ctl_elem_info *info, const char *str, long *out)
{
    unsigned int i = 0;

    if (info->type == SNDRV_CTL_ELEM_TYPE_ENUMERATED) {
        for (i = 0; i < info->value.enumerated.items; i++) {
            struct snd_ctl_elem_info ei = *info;

            ei.value.enumerated.item = i;
            if ((ioctl(fd, SNDRV_CTL_IOCTL_ELEM_INFO, &ei) == 0) && !strcmp(ei.value.enumerated.name, str)) {
                *out = i;
                return 0;
            }
        }
        return -1;
    }

    *out = strtol(str, NULL, 0);
    return 0;
}

/* async-signal-safe: no allocation, only open/ioctl/close */
static void ctl_write(int fd, unsigned int numid, unsigned int count, int enumerated, long v)
{
    struct snd_ctl_elem_value val;
    unsigned int i = 0;

    memset(&val, 0, sizeof(val));
    val.id.numid = numid;
    for (i = 0; i < count && i < 128; i++) {
        if (enumerated) {
            val.value.enumerated.item[i] = (unsigned int)v;
        }
        else {
            val.value.integer.value[i] = v;
        }
    }
    ioctl(fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &val);
}

static void route_off(void)
{
    int i = 0;
    int fd = -1;

    if (route_saved_cnt == 0) {
        return;
    }

    fd = open(SND_VOL_CTL_DEV, O_RDWR);
    if (fd >= 0) {
        for (i = route_saved_cnt - 1; i >= 0; i--) {
            ctl_write(fd, route_saved[i].numid, route_saved[i].count, route_saved[i].enumerated, route_saved[i].off);
        }
        close(fd);
    }
    route_saved_cnt = 0;
}

static void route_signal(int sig)
{
    route_off();
    signal(sig, SIG_DFL);
    raise(sig);
}

static int route_on(void)
{
    char spk_gain[8], spk_dig[8], hp_gain[8], hp_dig[8];
    const route_item spk[] = {
        { "SLIMBUS_0_RX Audio Mixer MultiMedia5", "1", "0" },
        { "RX3 MIX1 INP1", "RX1", "ZERO" },
        { "RX4 DSM MUX", "DSM_INV", "CIC_OUT" },
        { "LINEOUT1 Volume", spk_gain, "0" },
        { "LINEOUT3 Volume", spk_gain, "0" },
        { "RX3 Digital Volume", spk_dig, "82" },
    };
    const route_item hp[] = {
        { "SLIM_0_RX Channels", "Two", "One" },
        { "SLIMBUS_0_RX Audio Mixer MultiMedia5", "1", "0" },
        { "RX1 MIX1 INP1", "RX1", "ZERO" },
        { "RX2 MIX1 INP1", "RX2", "ZERO" },
        { "HPHL DAC Switch", "1", "0" },
        { "HPHL Volume", hp_gain, "12" },
        { "HPHR Volume", hp_gain, "12" },
        { "RX1 Digital Volume", hp_dig, "84" },
        { "RX2 Digital Volume", hp_dig, "84" },
    };
    int headphone = is_headphone();
    const route_item *items = headphone ? hp : spk;
    int cnt = headphone ? (int)(sizeof(hp) / sizeof(hp[0])) : (int)(sizeof(spk) / sizeof(spk[0]));
    int i = 0;
    int fd = -1;

    snprintf(spk_gain, sizeof(spk_gain), "%d", SND_SPK_GAIN);
    snprintf(spk_dig, sizeof(spk_dig), "%d", SND_SPK_DIG);
    snprintf(hp_gain, sizeof(hp_gain), "%d", SND_HP_GAIN);
    snprintf(hp_dig, sizeof(hp_dig), "%d", SND_HP_DIG);

    fd = open(SND_VOL_CTL_DEV, O_RDWR);
    if (fd < 0) {
        error("failed to open %s\n", SND_VOL_CTL_DEV);
        return -1;
    }

    route_saved_cnt = 0;
    for (i = 0; i < cnt; i++) {
        struct snd_ctl_elem_info info = { 0 };
        long on = 0, off = 0;

        info.id.numid = find_vol_numid(fd, items[i].name);
        if (!info.id.numid || ioctl(fd, SNDRV_CTL_IOCTL_ELEM_INFO, &info) < 0 ||
            ctl_value(fd, &info, items[i].on, &on) < 0 || ctl_value(fd, &info, items[i].off, &off) < 0)
        {
            error("mixer control \"%s\" not usable\n", items[i].name);
            continue;
        }

        ctl_write(fd, info.id.numid, info.count, info.type == SNDRV_CTL_ELEM_TYPE_ENUMERATED, on);
        route_saved[route_saved_cnt].numid = info.id.numid;
        route_saved[route_saved_cnt].count = info.count;
        route_saved[route_saved_cnt].enumerated = (info.type == SNDRV_CTL_ELEM_TYPE_ENUMERATED);
        route_saved[route_saved_cnt].off = off;
        route_saved_cnt++;
    }
    close(fd);

    atexit(route_off);
    signal(SIGSEGV, route_signal);
    signal(SIGBUS, route_signal);
    signal(SIGILL, route_signal);
    signal(SIGFPE, route_signal);
    signal(SIGABRT, route_signal);
    signal(SIGINT, route_signal);
    signal(SIGTERM, route_signal);
    signal(SIGHUP, route_signal);

    printf("audio output: %s\n", headphone ? "headphone" : "speaker");
    return 0;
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

    pthread_mutex_lock(&mutex);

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

    pthread_mutex_unlock(&mutex);

    return 0;
}

int quit_sound(void)
{
    pthread_mutex_lock(&mutex);
    mygba.snd.gbc_sound.buf_index = (mygba.snd.direct_sound.off + buf_size) % SND_BUF_SIZE;
    mygba.snd.running = 0;
    snd_thread_run = 0;
    pthread_cond_broadcast(&cond);
    pthread_mutex_unlock(&mutex);

    if (snd_thread_started) {
        pthread_join(snd_thread, NULL);
        snd_thread_started = 0;
    }
    if (dsp_fd >= 0) {
        close(dsp_fd);
        dsp_fd = -1;
    }
    route_off();

    if (buf_addr) {
        free(buf_addr);
        buf_addr = NULL;
    }

    return 0;
}

/*
 * OSS output on /dev/adsp (MultiMedia5): 4 fragments x 1024 bytes = 21.3 ms.
 * The thread pulls SND_CHUNK bytes from the emulator buffer (sound_callback)
 * and the blocking write() paces it to the hardware rate.
 */
#define SND_DSP_DEV      "/dev/adsp"
#define SND_DSP_FRAGMENT 0x0004000A
#define SND_CHUNK        (512 * 2 * sizeof(int16_t))   // 512 stereo frames

static int open_dsp(void)
{
    const char *dev = getenv("AUDIODEV");
    int v = 0;

    if (dev == NULL) {
        dev = SND_DSP_DEV;
    }

    dsp_fd = open(dev, O_WRONLY);
    if (dsp_fd < 0) {
        error("failed to open %s\n", dev);
        return -1;
    }

    v = SND_DSP_FRAGMENT;
    ioctl(dsp_fd, SNDCTL_DSP_SETFRAGMENT, &v);
    v = AFMT_S16_LE;
    if (ioctl(dsp_fd, SNDCTL_DSP_SETFMT, &v) < 0 || v != AFMT_S16_LE) {
        error("%s: S16_LE not supported\n", dev);
    }
    v = 2;
    ioctl(dsp_fd, SNDCTL_DSP_CHANNELS, &v);
    v = SND_FREQ;
    ioctl(dsp_fd, SNDCTL_DSP_SPEED, &v);
    if (v != SND_FREQ) {
        error("%s: rate %d instead of %d\n", dev, v, SND_FREQ);
    }
    return 0;
}

static void *sound_thread(void *arg)
{
    uint8_t buf[SND_CHUNK];

    while (snd_thread_run) {
        int len = sizeof(buf);
        uint8_t *p = buf;

        sound_callback(NULL, buf, len);
        while (len > 0 && snd_thread_run) {
            int r = write(dsp_fd, p, len);

            if (r < 0) {
                if (errno == EINTR) {
                    continue;
                }

                /*
                 * The emulator produced nothing for a while (menu, loading):
                 * the PCM underran and the OSS write fails. Reopen it.
                 */
                error("write to %s failed (%s), reopening\n", SND_DSP_DEV, strerror(errno));
                close(dsp_fd);
                dsp_fd = -1;
                while (snd_thread_run && (open_dsp() < 0)) {
                    usleep(100000);
                }
                break;
            }
            p += r;
            len -= r;
        }
    }
    return NULL;
}


int init_sound(void)
{
    mygba.snd.enable = 0;
    mygba.snd.running = 1;
    buf_addr = malloc(SND_BUF_SIZE * 2);
    buf_size = SND_CHUNK;

    init_noise_table(noise_table15, 32767, 14);
    init_noise_table(noise_table7, 127, 6);
    reset_sound();

    route_on();
    if (open_dsp() < 0) {
        mygba.snd.running = 0;
        route_off();
        return -1;
    }

    snd_thread_run = 1;
    if (pthread_create(&snd_thread, NULL, sound_thread, NULL) != 0) {
        error("failed to create sound thread\n");
        mygba.snd.running = 0;
        return -1;
    }
    snd_thread_started = 1;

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

