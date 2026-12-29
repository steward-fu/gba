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

mygba_t mygba = { 0 };
char home[255] = { 0 };

int init_main(void)
{
    struct stat st = { 0 };

    memset(&mygba, 0, sizeof(mygba));

    if (stat(SAVE_PATH, &st) == -1) {
        mkdir(SAVE_PATH, 0700);
    }

    if (stat(SHOT_PATH, &st) == -1) {
        mkdir(SHOT_PATH, 0700);
    }

    mygba.cpu_ticks = 0;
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
    char fname[255] = { 0 };

    init_jit();
    init_main();
    init_video();
    init_dma();
    init_timer();
    init_sound();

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
    if (argc > 1) {
        if (load_gamepak(argv[1]) == -1) {
            r = -1;
            error("Failed to load gamepak (%s)\n", argv[1]);
        }
    }
    else {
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
        mygba.cpu_ticks += mygba.exe_cycles;

        reg[CHANGED_PC_STATUS] = 0;

        if (gbc_sound_update) {
            update_gbc_sound(mygba.cpu_ticks);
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
                mygba.video_cnt += (272);
                dispstat |= 2;

                if ((dispstat & 1) == 0) {
                    update_scanline();
                    for (int i = 0; i < 4; i++) {
                        if (mygba.mem.dma[i].start_type == DMA_START_HBLANK) {
                            dma_transfer(mygba.mem.dma + i);
                        }
                    }
                }

                if (dispstat & 0x10)
                    irq_raised |= IRQ_HBLANK;
            }
            else {
                mygba.video_cnt += 960;
                dispstat &= ~2;
                vcount += 1;

                if (vcount == 160) {
                    dispstat |= 1;
                    if (dispstat & 8) {
                        irq_raised |= IRQ_VBLANK;
                    }

                    mygba.mem.affine.x[0] = (int32_t)(address32(io_registers, 0x28) << 4) >> 4;
                    mygba.mem.affine.y[0] = (int32_t)(address32(io_registers, 0x2C) << 4) >> 4;
                    mygba.mem.affine.x[1] = (int32_t)(address32(io_registers, 0x38) << 4) >> 4;
                    mygba.mem.affine.y[1] = (int32_t)(address32(io_registers, 0x3C) << 4) >> 4;

                    for (int i = 0; i < 4; i++) {
                        if (mygba.mem.dma[i].start_type == DMA_START_VBLANK) {
                            dma_transfer(mygba.mem.dma + i);
                        }
                    }
                }
                else if (vcount == 228) {
                    dispstat &= ~1;

                    if (update_input()) {
                        continue;
                    }

                    update_gbc_sound(mygba.cpu_ticks);
                    update_screen();
                    update_backup();
                    process_cheats();
                    vcount = 0;
                }

                if (vcount == (dispstat >> 8)) {
                    dispstat |= 4;
                    if (dispstat & 0x20) {
                        irq_raised |= IRQ_VCOUNT;
                    }
                }
                else {
                    dispstat &= ~4;
                }

                io_registers[REG_VCOUNT] = vcount;
            }
            io_registers[REG_DISPSTAT] = dispstat;
        }

        if (irq_raised) {
            raise_interrupt(irq_raised);
        }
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

