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

#include <SDL.h>
#include <SDL_ttf.h>
#include <SDL_image.h>

#include "cpu.h"
#include "main.h"
#include "menu.h"
#include "timer.h"
#include "video.h"
#include "input.h"
#include "sound.h"
#include "cheat.h"
#include "memory.h"

extern mymem_t mymem;
mygba_t mygba = { 0 };

uint32_t breakpoint_value = 0x7c5000;
uint32_t global_cycles_per_instruction = 1;

uint32_t frameskip_value = 2;
uint32_t frameskip_counter = 0;

uint32_t skip_next_frame = 0;

uint32_t cpu_ticks = 0;
uint32_t frame_ticks = 0;

char home[255] = { 0 };

int init_main(void)
{
    struct stat st = { 0 };

    if (stat(SAVE_PATH, &st) == -1) {
        mkdir(SAVE_PATH, 0700);
    }

    if (stat(SHOT_PATH, &st) == -1) {
        mkdir(SHOT_PATH, 0700);
    }

    cpu_ticks = 0;
    frame_ticks = 0;

    mygba.video_cnt = 960;
    mygba.exe_cycles = 960;

    flush_translation_cache_rom();
    flush_translation_cache_ram();
    flush_translation_cache_bios();

    return 0;
}

int main(int argc, char *argv[])
{
    int r = 0;
    char bios[255] = { 0 };

    init_gamepak_buffer();
    getcwd(home, sizeof(home));
    gamepak_filename[0] = 0;

    sprintf(bios, "%s/%s", home, "gba_bios.bin");
    r = load_bios(bios);
    if (r != 0) {
        error("Failed to load bios (%s)\n", bios);
        quit_main();
        return r;
    }

    r = 0;
    init_main();
    init_video();
    init_dma();
    init_timer();
    init_sound();

    if (argc > 1) {
        if (load_gamepak(argv[1]) == -1) {
            r = -1;
            error("Failed to load gamepak (%s)\n", argv[1]);
        }
    }
    else {
        char fname[255] = { 0 };

        if (load_file(fname) == -1) {
            r = -1;
            error("Failed to load rom (%s)\n", fname);
        }
        else if (load_gamepak(fname) == -1) {
            r = -1;
            error("Failed to load gamepak (%s)\n", fname);
        }
    }
    
    if (r < 0) {
        quit_main();
        return -1;
    }

    init_cpu();
    init_memory();
    execute_arm_translate(mygba.exe_cycles);
    execute_arm(mygba.exe_cycles);

    return 0;
}

uint32_t update_gba(void)
{
    irq_type irq_raised = IRQ_NONE;

    do {
        cpu_ticks += mygba.exe_cycles;

        reg[CHANGED_PC_STATUS] = 0;

        if (gbc_sound_update) {
            update_gbc_sound(cpu_ticks);
            gbc_sound_update = 0;
        }

        irq_raised |= update_timer(0);
        irq_raised |= update_timer(1);
        irq_raised |= update_timer(2);
        irq_raised |= update_timer(3);

        mygba.video_cnt -= mygba.exe_cycles;

        if (mygba.video_cnt <= 0) {
            uint32_t vcount = io_registers[REG_VCOUNT];
            uint32_t dispstat = io_registers[REG_DISPSTAT];

            if ((dispstat & 2) == 0) {
                // Transition from hrefresh to hblank
                mygba.video_cnt += (272);
                dispstat |= 2;

                if ((dispstat & 1) == 0) {
                    int i;

                    update_scanline();
                    for (i = 0; i < 4; i++) {
                        if (dma[i].start_type == DMA_START_HBLANK) {
                            dma_transfer(dma + i);
                        }
                    }
                }

                if (dispstat & 0x10)
                    irq_raised |= IRQ_HBLANK;
            }
            else {
                // Transition from hblank to next line
                mygba.video_cnt += 960;
                dispstat &= ~0x02;

                vcount++;

                if (vcount == 160) {
                    // Transition from vrefresh to vblank
                    uint32_t i;

                    dispstat |= 0x01;
                    if (dispstat & 0x8) {
                        irq_raised |= IRQ_VBLANK;
                    }

                    mymem.affine.x[0] = (int32_t)(address32(io_registers, 0x28) << 4) >> 4;
                    mymem.affine.y[0] = (int32_t)(address32(io_registers, 0x2C) << 4) >> 4;
                    mymem.affine.x[1] = (int32_t)(address32(io_registers, 0x38) << 4) >> 4;
                    mymem.affine.y[1] = (int32_t)(address32(io_registers, 0x3C) << 4) >> 4;

                    for (i = 0; i < 4; i++) {
                        if (dma[i].start_type == DMA_START_VBLANK)
                            dma_transfer(dma + i);
                    }
                }
                else

                    if (vcount == 228) {
                    // Transition from vblank to next screen
                    dispstat &= ~0x01;
                    frame_ticks++;

                    if (update_input())
                        continue;

                    update_gbc_sound(cpu_ticks);

                    update_screen();
                    // synchronize();

                    update_backup();

                    process_cheats();

                    vcount = 0;
                }

                if (vcount == (dispstat >> 8)) {
                    // vcount trigger
                    dispstat |= 0x04;
                    if (dispstat & 0x20) {
                        irq_raised |= IRQ_VCOUNT;
                    }
                }
                else {
                    dispstat &= ~0x04;
                }

                io_registers[REG_VCOUNT] = vcount;
            }
            io_registers[REG_DISPSTAT] = dispstat;
        }

        if (irq_raised)
            raise_interrupt(irq_raised);

        mygba.exe_cycles = mygba.video_cnt;

        check_timer(0);
        check_timer(1);
        check_timer(2);
        check_timer(3);
    } while (reg[CPU_HALT_STATE] != CPU_ACTIVE);

    return mygba.exe_cycles;
}

int quit_main(void)
{
    quit_sound();
    quit_video();
    system("sync");
    exit(0);

    return 0;
}

int reset_gba(void)
{
    init_main();
    init_dma();
    init_timer();
    init_memory();
    init_cpu();
    reset_sound();

    return 0;
}

int change_ext(const char *src, char *buf, const char *ext)
{
    char *p = NULL;

    strcpy(buf, src);
    p = strrchr(buf, '.');
    if (p) {
        strcpy(p, ext);
    }

    return 0;
}

int make_save_path(char *buf, size_t size, const char *ext)
{
    char *p = NULL;

    p = strrchr(gamepak_filename, '/');
    if (p == NULL) {
        p = gamepak_filename;
    }

    snprintf(buf, size, "%s/%s/%s", home, SAVE_PATH, p);
    p = strrchr(buf, '.');
    if (p != NULL) {
        strcpy(p, ext);
    }

    return 0;
}

