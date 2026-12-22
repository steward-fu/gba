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

#include <sys/syscall.h>
#include <SDL.h>
#include <SDL_ttf.h>
#include <SDL_image.h>

#include "common.h"

#define FONT_FILE_SIZE      20
#define FONT_INFO_SIZE      10

#define RES_PATH            "res"
#define THUMB_PATH          "thumbnails"

TTF_Font *font_file = NULL;
TTF_Font *font_info = NULL;
SDL_Surface *dir_icon = NULL;
SDL_Surface *rom_icon = NULL;

SDL_Surface *screen = NULL;
timer_type timer[4];

uint32_t breakpoint_value = 0x7c5000;
debug_state current_debug_state = RUN;

frameskip_type current_frameskip_type = auto_frameskip;
uint32_t global_cycles_per_instruction = 1;

uint32_t random_skip = 0;
uint32_t fps_debug = 0;

uint32_t frameskip_value = 2;

u64 last_frame_interval_timestamp;

uint32_t skip_next_frame = 0;

uint32_t frameskip_counter = 0;

uint32_t cpu_ticks = 0;
uint32_t frame_ticks = 0;

uint32_t execute_cycles = 960;
int32_t video_count = 960;
uint32_t ticks;

uint32_t arm_frame = 0;
uint32_t thumb_frame = 0;
uint32_t last_frame = 0;

uint32_t cycle_memory_access = 0;
uint32_t cycle_pc_relative_access = 0;
uint32_t cycle_sp_relative_access = 0;
uint32_t cycle_block_memory_access = 0;
uint32_t cycle_block_memory_sp_access = 0;
uint32_t cycle_block_memory_words = 0;
uint32_t cycle_dma16_words = 0;
uint32_t cycle_dma32_words = 0;
uint32_t flush_ram_count = 0;
uint32_t gbc_update_count = 0;
uint32_t oam_update_count = 0;

uint32_t synchronize_flag = 1;

uint32_t update_backup_flag = 1;
char main_path[255];

void flush_cache(void *start, uint32_t size)
{
#ifdef __ARM_EABI__
    int num = __ARM_NR_cacheflush;
    __asm__("mov  r0, %0 ;"
            "mov  r1, %1 ;"
            "mov  r2, #0 ;"
            "mov  r7, %2 ;"
            "swi  0"
            :
            : "r"(start), "r"(start + size), "r"(num)
            : "r0", "r1", "r2", "r3", "r7");
#else
    /* OABI */
    __asm__("mov  r0, %0 ;"
            "mov  r1, %1 ;"
            "mov  r2, #0 ;"
            "swi  %2"
            :
            : "r"(start), "r"(start + size), "i" __ARM_NR_cacheflush
            : "r0", "r1", "r2", "r3");
#endif
}

void trigger_ext_event();

#define check_count(count_var)                                                                     \
    if (count_var < execute_cycles)                                                                \
        execute_cycles = count_var;

#define check_timer(timer_number)                                                                  \
    if (timer[timer_number].status == TIMER_PRESCALE)                                              \
        check_count(timer[timer_number].count);

#define update_timer(timer_number)                                                                 \
    if (timer[timer_number].status != TIMER_INACTIVE)                                              \
    {                                                                                              \
        if (timer[timer_number].status != TIMER_CASCADE)                                           \
        {                                                                                          \
            timer[timer_number].count -= execute_cycles;                                           \
            io_registers[REG_TM##timer_number##D] =                                                \
                -(timer[timer_number].count >> timer[timer_number].prescale);                      \
        }                                                                                          \
                                                                                                   \
        if (timer[timer_number].count <= 0)                                                        \
        {                                                                                          \
            if (timer[timer_number].irq == TIMER_TRIGGER_IRQ)                                      \
                irq_raised |= IRQ_TIMER##timer_number;                                             \
                                                                                                   \
            if ((timer_number != 3) && (timer[timer_number + 1].status == TIMER_CASCADE))          \
            {                                                                                      \
                timer[timer_number + 1].count--;                                                   \
                io_registers[REG_TM0D + (timer_number + 1) * 2] =                                  \
                    -(timer[timer_number + 1].count);                                              \
            }                                                                                      \
                                                                                                   \
            if (timer_number < 2)                                                                  \
            {                                                                                      \
                if (timer[timer_number].direct_sound_channels & 0x01)                              \
                    sound_timer(timer[timer_number].frequency_step, 0);                            \
                                                                                                   \
                if (timer[timer_number].direct_sound_channels & 0x02)                              \
                    sound_timer(timer[timer_number].frequency_step, 1);                            \
            }                                                                                      \
                                                                                                   \
            timer[timer_number].count +=                                                           \
                (timer[timer_number].reload << timer[timer_number].prescale);                      \
        }                                                                                          \
    }

static const char *file_ext[] = {".gba", ".bin", ".zip", NULL};

static void ChangeWorkingDirectory(char *exe)
{
    char *s = strrchr(exe, '/');

    if (s != NULL) {
        *s = '\0';
        chdir(exe);
        *s = '/';
    }
}

void init_main(void)
{
    uint32_t i = 0;

    skip_next_frame = 0;

    for (i = 0; i < 4; i++) {
        dma[i].start_type = DMA_INACTIVE;
        dma[i].direct_sound_channel = DMA_NO_DIRECT_SOUND;
        timer[i].status = TIMER_INACTIVE;
        timer[i].reload = 0x10000;
        timer[i].stop_cpu_ticks = 0;
    }

    timer[0].direct_sound_channels = TIMER_DS_CHANNEL_BOTH;
    timer[1].direct_sound_channels = TIMER_DS_CHANNEL_NONE;

    cpu_ticks = 0;
    frame_ticks = 0;

    execute_cycles = 960;
    video_count = 960;

    flush_translation_cache_rom();
    flush_translation_cache_ram();
    flush_translation_cache_bios();
}

int main(int argc, char *argv[])
{
    int ret = 0;
    char bios_filename[512] = { 0 };

    SDL_Init(SDL_INIT_VIDEO);

    TTF_Init();

    font_file = TTF_OpenFont(RES_PATH "/font.ttf", FONT_FILE_SIZE);
    if (font_file == NULL) {
        error("failed to open font for file\n");
        return -1;
    }

    font_info = TTF_OpenFont(RES_PATH "/font.ttf", FONT_INFO_SIZE);
    if (font_info == NULL) {
        error("failed to open font for info\n");
        return -1;
    }

    dir_icon = IMG_Load(RES_PATH "/dir.png");
    rom_icon = IMG_Load(RES_PATH "/rom.png");

    init_gamepak_buffer();
    ChangeWorkingDirectory(argv[0]);
    getcwd(main_path, sizeof(main_path));
    //load_config_file();

    gamepak_filename[0] = 0;

    init_video();

    sprintf(bios_filename, "%s" PATH_SEPARATOR "%s", main_path, "gba_bios.bin");
    ret = load_bios(bios_filename);
    if (ret != 0) {
        quit();
    }

    init_main();
    init_sound(1);
    video_resolution_large();

    if (argc > 1) {
        if (load_gamepak(argv[1]) == -1) {
            printf("Failed to load gamepak %s, exiting.\n", argv[1]);
            exit(-1);
        }

        set_gba_resolution(screen_scale);
        video_resolution_small();

        init_cpu();
        init_memory();
    }
    else {
        char load_filename[512] = { 0 };

        if (load_file(load_filename) == -1) {
            error("Failed to load rom\n");
            exit(-1);
        }
        else {
            if (load_gamepak(load_filename) == -1) {
                error("Failed to load gamepak %s, exiting.\n", load_filename);
                exit(-1);
            }

            set_gba_resolution(screen_scale);
            video_resolution_small();

            init_cpu();
            init_memory();
        }
    }

    last_frame = 0;
    if (argc > 2) {
        current_debug_state = COUNTDOWN_BREAKPOINT;
        breakpoint_value = strtol(argv[2], NULL, 16);
    }

    trigger_ext_event();
    execute_arm_translate(execute_cycles);
    execute_arm(execute_cycles);

    return 0;
}

void print_memory_stats(uint32_t *counter, uint32_t *region_stats, char *stats_str)
{
    uint32_t other_region_counter = region_stats[0x1] + region_stats[0xE] + region_stats[0xF];
    uint32_t rom_region_counter = region_stats[0x8] + region_stats[0x9] + region_stats[0xA] +
                             region_stats[0xB] + region_stats[0xC] + region_stats[0xD];
    uint32_t _counter = *counter;

    printf("memory access stats: %s (out of %d)\n", stats_str, _counter);
    printf("bios: %f%%\tiwram: %f%%\tewram: %f%%\tvram: %f\n", region_stats[0x0] * 100.0 / _counter,
           region_stats[0x3] * 100.0 / _counter, region_stats[0x2] * 100.0 / _counter,
           region_stats[0x6] * 100.0 / _counter);

    printf("oam: %f%%\tpalette: %f%%\trom: %f%%\tother: %f%%\n",
           region_stats[0x7] * 100.0 / _counter, region_stats[0x5] * 100.0 / _counter,
           rom_region_counter * 100.0 / _counter, other_region_counter * 100.0 / _counter);

    *counter = 0;
    memset(region_stats, 0, sizeof(uint32_t) * 16);
}

uint32_t event_cycles = 0;
const uint32_t event_cycles_trigger = 60 * 5;
uint32_t no_alpha = 0;

void trigger_ext_event()
{
    static uint32_t event_number = 0;
    static u64 benchmark_ticks[16];
    u64 new_ticks;
    char current_savestate_filename[512];

    return;

    if (event_number)
    {
        get_ticks_us(&new_ticks);
        benchmark_ticks[event_number - 1] = new_ticks - benchmark_ticks[event_number - 1];
    }

    current_frameskip_type = no_frameskip;
    no_alpha = 0;
    synchronize_flag = 0;

    get_savestate_filename(savestate_slot, current_savestate_filename);
    load_state(current_savestate_filename);

    switch (event_number)
    {
    case 0:
        // Full benchmark, run normally
        break;

    case 1:
        // No alpha blending
        no_alpha = 1;
        break;

    case 2:
        // No video benchmark
        // Set frameskip really high + manual
        current_frameskip_type = manual_frameskip;
        frameskip_value = 1000000;
        break;

    case 3:
        // No CPU benchmark
        // Put CPU in halt mode, put it in IRQ mode with interrupts off
        reg[CPU_HALT_STATE] = CPU_HALT;
        reg[REG_CPSR] = 0xD2;
        break;

    case 4:
        // No CPU or video benchmark
        reg[CPU_HALT_STATE] = CPU_HALT;
        reg[REG_CPSR] = 0xD2;
        current_frameskip_type = manual_frameskip;
        frameskip_value = 1000000;
        break;

    case 5:
    {
        // Done
        char *print_strings[] = {"Full test   ", "No blending ", "No video    ", "No CPU      ",
                                 "No CPU/video", "CPU speed   ", "Video speed ", "Alpha cost  "};
        uint32_t i;

        benchmark_ticks[6] = benchmark_ticks[0] - benchmark_ticks[2];
        benchmark_ticks[5] = benchmark_ticks[0] - benchmark_ticks[4] - benchmark_ticks[6];
        benchmark_ticks[7] = benchmark_ticks[0] - benchmark_ticks[1];

        printf("Benchmark results (%d frames): \n", event_cycles_trigger);
        for (i = 0; i < 8; i++)
        {
            printf("   %s: %d ms (%f ms per frame)\n", print_strings[i],
                   (uint32_t)benchmark_ticks[i] / 1000,
                   (float)(benchmark_ticks[i] / (1000.0 * event_cycles_trigger)));
            if (i == 4)
                printf("\n");
        }
        quit();
    }
    }

    event_cycles = 0;

    get_ticks_us(benchmark_ticks + event_number);
    event_number++;
}

static uint32_t fps = 60;
static uint32_t frames_drawn = 60;

uint32_t update_gba()
{
    irq_type irq_raised = IRQ_NONE;

    do
    {
        cpu_ticks += execute_cycles;

        reg[CHANGED_PC_STATUS] = 0;

        if (gbc_sound_update)
        {
            gbc_update_count++;
            update_gbc_sound(cpu_ticks);
            gbc_sound_update = 0;
        }

        update_timer(0);
        update_timer(1);
        update_timer(2);
        update_timer(3);

        video_count -= execute_cycles;

        if (video_count <= 0)
        {
            uint32_t vcount = io_registers[REG_VCOUNT];
            uint32_t dispstat = io_registers[REG_DISPSTAT];

            if ((dispstat & 0x02) == 0)
            {
                // Transition from hrefresh to hblank
                video_count += (272);
                dispstat |= 0x02;

                if ((dispstat & 0x01) == 0)
                {
                    uint32_t i;
                    if (oam_update)
                        oam_update_count++;

                    if (no_alpha)
                        io_registers[REG_BLDCNT] = 0;
                    update_scanline();

                    // If in visible area also fire HDMA
                    for (i = 0; i < 4; i++)
                    {
                        if (dma[i].start_type == DMA_START_HBLANK)
                            dma_transfer(dma + i);
                    }
                }

                if (dispstat & 0x10)
                    irq_raised |= IRQ_HBLANK;
            }
            else
            {
                // Transition from hblank to next line
                video_count += 960;
                dispstat &= ~0x02;

                vcount++;

                if (vcount == 160)
                {
                    // Transition from vrefresh to vblank
                    uint32_t i;

                    dispstat |= 0x01;
                    if (dispstat & 0x8)
                    {
                        irq_raised |= IRQ_VBLANK;
                    }

                    affine_reference_x[0] = (int32_t)(address32(io_registers, 0x28) << 4) >> 4;
                    affine_reference_y[0] = (int32_t)(address32(io_registers, 0x2C) << 4) >> 4;
                    affine_reference_x[1] = (int32_t)(address32(io_registers, 0x38) << 4) >> 4;
                    affine_reference_y[1] = (int32_t)(address32(io_registers, 0x3C) << 4) >> 4;

                    for (i = 0; i < 4; i++)
                    {
                        if (dma[i].start_type == DMA_START_VBLANK)
                            dma_transfer(dma + i);
                    }
                }
                else

                    if (vcount == 228)
                {
                    // Transition from vblank to next screen
                    dispstat &= ~0x01;
                    frame_ticks++;

                    if (update_input())
                        continue;

                    update_gbc_sound(cpu_ticks);

                    if (fps_debug)
                    {
                        char print_buffer[32];
                        sprintf(print_buffer, "%2d (%2d)", fps, frames_drawn);
                        print_string(print_buffer, 0xFFFF, 0x000, 0, 0);
                    }
                    if (!synchronize_flag)
                        print_string("-FF-", 0xFFFF, 0x000, 216, 0);

                    update_screen();

                    synchronize();

                    if (update_backup_flag)
                        update_backup();

                    process_cheats();

                    event_cycles++;
                    if (event_cycles == event_cycles_trigger)
                    {
                        trigger_ext_event();
                        continue;
                    }

                    vcount = 0;
                }

                if (vcount == (dispstat >> 8))
                {
                    // vcount trigger
                    dispstat |= 0x04;
                    if (dispstat & 0x20)
                    {
                        irq_raised |= IRQ_VCOUNT;
                    }
                }
                else
                {
                    dispstat &= ~0x04;
                }

                io_registers[REG_VCOUNT] = vcount;
            }
            io_registers[REG_DISPSTAT] = dispstat;
        }

        if (irq_raised)
            raise_interrupt(irq_raised);

        execute_cycles = video_count;

        check_timer(0);
        check_timer(1);
        check_timer(2);
        check_timer(3);
    } while (reg[CPU_HALT_STATE] != CPU_ACTIVE);

    return execute_cycles;
}

uint32_t real_frame_count = 0;
uint32_t virtual_frame_count = 0;
uint32_t num_skipped_frames = 0;
uint32_t interval_skipped_frames;
uint32_t frames;

const uint32_t frame_interval = 60;

void synchronize()
{
    u64 new_ticks;
    u64 time_delta;

    get_ticks_us(&new_ticks);

    skip_next_frame = 0;
    virtual_frame_count++;

    real_frame_count = (new_ticks * 3) / 50000;

    if (real_frame_count >= virtual_frame_count)
    {
        if ((real_frame_count > virtual_frame_count) &&
            (current_frameskip_type == auto_frameskip) && (num_skipped_frames < frameskip_value))
        {
            skip_next_frame = 1;
            num_skipped_frames++;
        }
        else
        {
            virtual_frame_count = real_frame_count;
            num_skipped_frames = 0;
        }
    }
    else if (synchronize_flag)
    {
        //fb_wait_vsync();
    }

    frames++;

    if (frames == frame_interval)
    {
        uint32_t new_fps;
        uint32_t new_frames_drawn;

        time_delta = new_ticks - last_frame_interval_timestamp;
        new_fps = (u64)((u64)1000000 * (u64)frame_interval) / time_delta;
        new_frames_drawn = (frame_interval - interval_skipped_frames) * (60 / frame_interval);

        // Left open for rolling averages
        fps = new_fps;
        frames_drawn = new_frames_drawn;

        last_frame_interval_timestamp = new_ticks;
        interval_skipped_frames = 0;
        frames = 0;
    }

    if (current_frameskip_type == manual_frameskip)
    {
        frameskip_counter = (frameskip_counter + 1) % (frameskip_value + 1);
        if (random_skip)
        {
            if (frameskip_counter != (rand() % (frameskip_value + 1)))
                skip_next_frame = 1;
        }
        else
        {
            if (frameskip_counter)
                skip_next_frame = 1;
        }
    }

    interval_skipped_frames += skip_next_frame;
}

void quit(void)
{
    if (!update_backup_flag) {
        update_backup_force();
    }

#ifdef REGISTER_USAGE_ANALYZE
    print_register_usage();
#endif

    quit_sound();

    if (dir_icon) {
        SDL_FreeSurface(dir_icon);
    }
    if (rom_icon) {
        SDL_FreeSurface(rom_icon);
    }
    if (font_file) {
        TTF_CloseFont(font_file);
    }
    if (font_info) {
        TTF_CloseFont(font_info);
    }
    TTF_Quit();
    SDL_Quit();

    exit(0);
}

void reset_gba(void)
{
    init_main();
    init_memory();
    init_cpu();
    reset_sound();
}

uint32_t file_length(char *dummy, FILE *fp)
{
    uint32_t length;

    fseek(fp, 0, SEEK_END);
    length = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    return length;
}

void delay_us(uint32_t us_count)
{
    // usleep(us_count);
    SDL_Delay(us_count / 1000);
}

void get_ticks_us(u64 *ticks_return)
{
    struct timeval current_time;
    gettimeofday(&current_time, NULL);

    *ticks_return = (u64)current_time.tv_sec * 1000000 + current_time.tv_usec;
}

void change_ext(const char *src, char *buffer, const char *extension)
{
    char *dot_position;
    strcpy(buffer, src);
    dot_position = strrchr(buffer, '.');

    if (dot_position)
        strcpy(dot_position, extension);
}

void make_rpath(char *buff, size_t size, const char *ext)
{
    char *p;
    p = strrchr(gamepak_filename, PATH_SEPARATOR_CHAR);
    if (p == NULL)
        p = gamepak_filename;

    snprintf(buff, size, "%s/%s/%s", main_path, QSAVE_PATH, p);
    p = strrchr(buff, '.');
    if (p != NULL)
        strcpy(p, ext);
}

#define main_savestate_builder(type)                                                               \
    void main_##type##_savestate(file_tag_type savestate_file)                                     \
    {                                                                                              \
        file_##type##_variable(savestate_file, cpu_ticks);                                         \
        file_##type##_variable(savestate_file, execute_cycles);                                    \
        file_##type##_variable(savestate_file, video_count);                                       \
        file_##type##_array(savestate_file, timer);                                                \
    }

main_savestate_builder(read);
main_savestate_builder(write_mem);

void printout(void *str, uint32_t val) { printf(str, val); }
