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

#ifndef __MAIN_H__
#define __MAIN_H__

#define QSAVE_PATH "qsave"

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
    fixed8_24 frequency_step;
    timer_ds_channel_type direct_sound_channels;
    timer_irq_type irq;
    timer_status_type status;
} timer_type;

typedef enum {
    auto_frameskip,
    manual_frameskip,
    no_frameskip
} frameskip_type;

extern uint32_t cpu_ticks;
extern uint32_t frame_ticks;
extern uint32_t execute_cycles;
extern frameskip_type current_frameskip_type;
extern uint32_t frameskip_value;
extern uint32_t random_skip;
extern uint32_t global_cycles_per_instruction;
extern uint32_t synchronize_flag;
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

extern u64 base_timestamp;

extern char main_path[255];

extern uint32_t update_backup_flag;
extern uint32_t clock_speed;

uint32_t update_gba();
void reset_gba();
void synchronize();
void quit();
void delay_us(uint32_t us_count);
void get_ticks_us(u64 *tick_return);
void game_name_ext(char *src, char *buffer, char *extension);
void main_write_mem_savestate(file_tag_type savestate_file);
void main_read_savestate(file_tag_type savestate_file);

#ifdef PSP_BUILD

uint32_t file_length(char *filename, int32_t dummy);

#else

uint32_t file_length(char *dummy, FILE *fp);

#endif

extern uint32_t real_frame_count;
extern uint32_t virtual_frame_count;
extern uint32_t max_frameskip;
extern uint32_t num_skipped_frames;

#ifdef IN_MEMORY_C

extern timer_type timer[4];
static uint32_t prescale_table[] = {0, 6, 8, 10};

#define count_timer(timer_number)                                                                  \
    timer[timer_number].reload = 0x10000 - value;                                                  \
    if (timer_number < 2)                                                                          \
    {                                                                                              \
        uint32_t timer_reload = timer[timer_number].reload << timer[timer_number].prescale;             \
        sound_update_frequency_step(timer_number);                                                 \
    }

#define adjust_sound_buffer(timer_number, channel)                                                 \
    if (timer[timer_number].direct_sound_channels & (0x01 << channel))                             \
    {                                                                                              \
        direct_sound_channel[channel].buffer_index =                                               \
            (gbc_sound_buffer_index + buffer_adjust) % BUFFER_SIZE;                                \
    }

#define trigger_timer(timer_number)                                                                \
    if (value & 0x80)                                                                              \
    {                                                                                              \
        if (timer[timer_number].status == TIMER_INACTIVE)                                          \
        {                                                                                          \
            uint32_t prescale = prescale_table[value & 0x03];                                           \
            uint32_t timer_reload = timer[timer_number].reload;                                         \
                                                                                                   \
            if ((value >> 2) & 0x01)                                                               \
                timer[timer_number].status = TIMER_CASCADE;                                        \
            else                                                                                   \
                timer[timer_number].status = TIMER_PRESCALE;                                       \
                                                                                                   \
            timer[timer_number].prescale = prescale;                                               \
            timer[timer_number].irq = (value >> 6) & 0x01;                                         \
                                                                                                   \
            address16(io_registers, 0x100 + (timer_number * 4)) = -timer_reload;                   \
                                                                                                   \
            timer_reload <<= prescale;                                                             \
            timer[timer_number].count = timer_reload;                                              \
                                                                                                   \
            if (timer_reload < execute_cycles)                                                     \
                execute_cycles = timer_reload;                                                     \
                                                                                                   \
            if (timer_number < 2)                                                                  \
            {                                                                                      \
                uint32_t buffer_adjust =                                                                \
                    (uint32_t)(((float)(cpu_ticks - gbc_sound_last_cpu_ticks) * sound_frequency) /      \
                          GBC_BASE_RATE) *                                                         \
                    2;                                                                             \
                                                                                                   \
                sound_update_frequency_step(timer_number);                                         \
                adjust_sound_buffer(timer_number, 0);                                              \
                adjust_sound_buffer(timer_number, 1);                                              \
            }                                                                                      \
        }                                                                                          \
    }                                                                                              \
    else                                                                                           \
    {                                                                                              \
        if (timer[timer_number].status != TIMER_INACTIVE)                                          \
        {                                                                                          \
            timer[timer_number].status = TIMER_INACTIVE;                                           \
            timer[timer_number].stop_cpu_ticks = cpu_ticks;                                        \
        }                                                                                          \
    }                                                                                              \
    address16(io_registers, 0x102 + (timer_number * 4)) = value;

#endif // IN_MEMORY_C

void change_ext(const char *src, char *buffer, const char *extension);
void make_rpath(char *buff, size_t size, const char *ext);

void set_clock_speed();
void flush_cache(void *start, uint32_t size);

#endif
