// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef __MAIN_H__
#define __MAIN_H__

#include "sound.h"

#define RES_PATH "res"
#define SHOT_PATH "shot"
#define QSAVE_PATH "save"
#define GBA_CFG_FILE "mygba.cfg"

#define error(...)                                                                                                                                                                                     \
    {                                                                                                                                                                                                  \
        printf("[ERROR] %s, ", __func__);                                                                                                                                                              \
        printf("%s, ", __func__);                                                                                                                                                                      \
        printf(__VA_ARGS__);                                                                                                                                                                           \
    }

#define PATH_SEPARATOR "/"
#define PATH_SEPARATOR_CHAR '/'

#define address8(base, offset) *((uint8_t *)((uint8_t *)base + (offset)))
#define address16(base, offset) *((uint16_t *)((uint8_t *)base + (offset)))
#define address32(base, offset) *((uint32_t *)((uint8_t *)base + (offset)))

#define file_open(filename_tag, filename, mode) FILE *filename_tag = fopen(filename, stdio_file_open_##mode)
#define file_check_valid(filename_tag) (filename_tag)
#define file_close(filename_tag) fclose(filename_tag)
#define file_read(filename_tag, buffer, size) fread(buffer, 1, size, filename_tag)
#define file_write(filename_tag, buffer, size) fwrite(buffer, 1, size, filename_tag)
#define file_seek(filename_tag, offset, type) fseek(filename_tag, offset, type)
#define file_read_variable(filename_tag, variable) file_read(filename_tag, &variable, sizeof(variable))
#define file_write_variable(filename_tag, variable) file_write(filename_tag, &variable, sizeof(variable))
#define file_read_array(filename_tag, array) file_read(filename_tag, array, sizeof(array))
#define file_write_array(filename_tag, array) file_write(filename_tag, array, sizeof(array))

#define file_write_mem(filename_tag, buffer, size)                                                                                                                                                     \
    {                                                                                                                                                                                                  \
        memcpy(write_mem_ptr, buffer, size);                                                                                                                                                           \
        write_mem_ptr += size;                                                                                                                                                                         \
    }

#define file_write_mem_array(filename_tag, array) file_write_mem(filename_tag, array, sizeof(array))
#define file_write_mem_variable(filename_tag, variable) file_write_mem(filename_tag, &variable, sizeof(variable))

#define convert_palette(value) value = ((value & 0x1F) << 11) | ((value & 0x03E0) << 1) | (value >> 10)

typedef enum { TIMER_INACTIVE, TIMER_PRESCALE, TIMER_CASCADE } timer_status_type;

typedef enum { TIMER_NO_IRQ, TIMER_TRIGGER_IRQ } timer_irq_type;

typedef enum { TIMER_DS_CHANNEL_NONE, TIMER_DS_CHANNEL_A, TIMER_DS_CHANNEL_B, TIMER_DS_CHANNEL_BOTH } timer_ds_channel_type;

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

typedef enum { auto_frameskip, manual_frameskip, no_frameskip } frameskip_type;

extern uint32_t cpu_ticks;
extern uint32_t frame_ticks;
extern uint32_t execute_cycles;
extern frameskip_type current_frameskip_type;
extern uint32_t frameskip_value;
extern uint32_t random_skip;
extern uint32_t global_cycles_per_instruction;
extern uint32_t skip_next_frame;

extern uint32_t cycle_memory_access;
extern uint32_t cycle_pc_relative_access;
extern uint32_t cycle_sp_relative_access;
extern uint32_t cycle_block_memory_access;
extern uint32_t cycle_block_memory_sp_access;
extern uint32_t cycle_block_memory_words;
extern uint32_t cycle_dma16_words;
extern uint32_t cycle_dma32_words;
extern uint32_t flush_ram_count;

extern uint64_t base_timestamp;

extern char main_path[255];

extern uint32_t clock_speed;

uint32_t update_gba(void);
void reset_gba(void);
int init_main(void);
int quit_main(void);
void delay_us(uint32_t us_count);
void get_ticks_us(uint64_t *tick_return);
void game_name_ext(char *src, char *buffer, char *extension);
void main_write_mem_savestate(FILE *savestate_file);
void main_read_savestate(FILE *savestate_file);

uint32_t file_length(char *dummy, FILE *fp);

extern uint32_t real_frame_count;
extern uint32_t virtual_frame_count;
extern uint32_t max_frameskip;
extern uint32_t num_skipped_frames;

extern timer_type timer[4];
static uint32_t prescale_table[] = { 0, 6, 8, 10 };

#define sound_update_frequency_step(timer_number) timer[timer_number].frequency_step = float_to_fp8_24(GBA_XTAL / (timer_reload * SND_FREQ))

#define count_timer(timer_number)                                                                                                                                                                      \
    timer[timer_number].reload = 0x10000 - value;                                                                                                                                                      \
    if (timer_number < 2) {                                                                                                                                                                            \
        uint32_t timer_reload = timer[timer_number].reload << timer[timer_number].prescale;                                                                                                            \
        sound_update_frequency_step(timer_number);                                                                                                                                                     \
    }

#define adjust_sound_buffer(timer_number, channel)                                                                                                                                                     \
    if (timer[timer_number].direct_sound_channels & (0x01 << channel)) {                                                                                                                               \
        mysnd.ds.ch[channel].buffer_index = (mysnd.gs.buf_index + buffer_adjust) % SND_BUF_SIZE;                                                                                           \
    }

#define trigger_timer(timer_number)                                                                                                                                                                    \
    if (value & 0x80) {                                                                                                                                                                                \
        if (timer[timer_number].status == TIMER_INACTIVE) {                                                                                                                                            \
            uint32_t prescale = prescale_table[value & 0x03];                                                                                                                                          \
            uint32_t timer_reload = timer[timer_number].reload;                                                                                                                                        \
                                                                                                                                                                                                       \
            if ((value >> 2) & 0x01)                                                                                                                                                                   \
                timer[timer_number].status = TIMER_CASCADE;                                                                                                                                            \
            else                                                                                                                                                                                       \
                timer[timer_number].status = TIMER_PRESCALE;                                                                                                                                           \
                                                                                                                                                                                                       \
            timer[timer_number].prescale = prescale;                                                                                                                                                   \
            timer[timer_number].irq = (value >> 6) & 0x01;                                                                                                                                             \
                                                                                                                                                                                                       \
            address16(io_registers, 0x100 + (timer_number * 4)) = -timer_reload;                                                                                                                       \
                                                                                                                                                                                                       \
            timer_reload <<= prescale;                                                                                                                                                                 \
            timer[timer_number].count = timer_reload;                                                                                                                                                  \
                                                                                                                                                                                                       \
            if (timer_reload < execute_cycles)                                                                                                                                                         \
                execute_cycles = timer_reload;                                                                                                                                                         \
                                                                                                                                                                                                       \
            if (timer_number < 2) {                                                                                                                                                                    \
                uint32_t buffer_adjust = (uint32_t)(((float)(cpu_ticks - mysnd.cpu_ticks) * SND_FREQ) / GBA_XTAL) * 2;                                                            \
                                                                                                                                                                                                       \
                sound_update_frequency_step(timer_number);                                                                                                                                             \
                adjust_sound_buffer(timer_number, 0);                                                                                                                                                  \
                adjust_sound_buffer(timer_number, 1);                                                                                                                                                  \
            }                                                                                                                                                                                          \
        }                                                                                                                                                                                              \
    }                                                                                                                                                                                                  \
    else {                                                                                                                                                                                             \
        if (timer[timer_number].status != TIMER_INACTIVE) {                                                                                                                                            \
            timer[timer_number].status = TIMER_INACTIVE;                                                                                                                                               \
            timer[timer_number].stop_cpu_ticks = cpu_ticks;                                                                                                                                            \
        }                                                                                                                                                                                              \
    }                                                                                                                                                                                                  \
    address16(io_registers, 0x102 + (timer_number * 4)) = value;

#define float_to_fp16_16(value) (uint32_t)((value)*65536.0)

#define fp16_16_to_float(value) (float)((value) / 65536.0)

#define u32_to_fp16_16(value) ((value) << 16)

#define fp16_16_to_u32(value) ((value) >> 16)

#define fp16_16_fractional_part(value) ((value)&0xFFFF)

#define float_to_fp8_24(value) (uint32_t)((value)*16777216.0)

#define fp8_24_fractional_part(value) ((value)&0xFFFFFF)

#define fixed_div(numerator, denominator, bits) (((numerator * (1 << bits)) + (denominator / 2)) / denominator)

void change_ext(const char *src, char *buffer, const char *extension);
void make_rpath(char *buff, size_t size, const char *ext);

void flush_cache(void *start, uint32_t size);
int SDL_ChangeShaderCode(const char *n);


#endif
