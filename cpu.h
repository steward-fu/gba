// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef __CPU_H__
#define __CPU_H__

#include <stdint.h>

#define ror(dest, value, shift) dest = ((value) >> shift) | ((value) << (32 - shift))

#define ROM_TRANSLATION_CACHE_SIZE (1024 * 512 * 4 * 5)
#define RAM_TRANSLATION_CACHE_SIZE (1024 * 384 * 2)
#define BIOS_TRANSLATION_CACHE_SIZE (1024 * 128 * 2)
#define TRANSLATION_CACHE_LIMIT_THRESHOLD (1024 * 32)

#define MAX_TRANSLATION_GATES 8
#define ROM_BRANCH_HASH_SIZE (1024 * 64)

typedef enum {
    MODE_USER,
    MODE_IRQ,
    MODE_FIQ,
    MODE_SUPERVISOR,
    MODE_ABORT,
    MODE_UNDEFINED,
    MODE_INVALID
} cpu_mode_type;

typedef enum {
    CPU_ALERT_NONE,
    CPU_ALERT_HALT,
    CPU_ALERT_SMC,
    CPU_ALERT_IRQ
} cpu_alert_type;

typedef enum {
    CPU_ACTIVE,
    CPU_HALT,
    CPU_STOP
} cpu_halt_type;

typedef enum {
    IRQ_NONE = 0x0000,
    IRQ_VBLANK = 0x0001,
    IRQ_HBLANK = 0x0002,
    IRQ_VCOUNT = 0x0004,
    IRQ_TIMER0 = 0x0008,
    IRQ_TIMER1 = 0x0010,
    IRQ_TIMER2 = 0x0020,
    IRQ_TIMER3 = 0x0040,
    IRQ_SERIAL = 0x0080,
    IRQ_DMA0 = 0x0100,
    IRQ_DMA1 = 0x0200,
    IRQ_DMA2 = 0x0400,
    IRQ_DMA3 = 0x0800,
    IRQ_KEYPAD = 0x1000,
    IRQ_GAMEPAK = 0x2000,
} irq_type;

typedef enum {
    REG_SP = 13,
    REG_LR = 14,
    REG_PC = 15,
    REG_N_FLAG = 16,
    REG_Z_FLAG = 17,
    REG_C_FLAG = 18,
    REG_V_FLAG = 19,
    REG_CPSR = 20,
    REG_SAVE = 21,
    REG_SAVE2 = 22,
    REG_SAVE3 = 23,
    CPU_MODE = 29,
    CPU_HALT_STATE = 30,
    CHANGED_PC_STATUS = 31
} ext_reg_numbers;

typedef enum {
    STEP,
    PC_BREAKPOINT,
    VCOUNT_BREAKPOINT,
    Z_BREAKPOINT,
    COUNTDOWN_BREAKPOINT,
    COUNTDOWN_BREAKPOINT_B,
    COUNTDOWN_BREAKPOINT_C,
    STEP_RUN,
    RUN
} debug_state;

typedef enum {
    TRANSLATION_REGION_RAM,
    TRANSLATION_REGION_ROM,
    TRANSLATION_REGION_BIOS
} translation_region_type;

typedef struct {
    struct {
        struct {
            uint32_t u8[16];
            uint32_t s8[16];
            uint32_t u16[16];
            uint32_t s16[16];
            uint32_t u32[16];
        } read;

        struct {
            uint32_t u8[16];
            uint32_t u16[16];
            uint32_t u32[16];
        } write;
    } region;

    struct {
        uint32_t u8;
        uint32_t s8;
        uint32_t u16;
        uint32_t s16;
        uint32_t u32;
    } read;

    struct {
        uint32_t u8;
        uint32_t u16;
        uint32_t u32;
    } write;
} mycpu_t;

void execute_arm(uint32_t cycles);
void raise_interrupt(irq_type irq_raised);
void set_cpu_mode(cpu_mode_type new_mode);

uint32_t execute_load_u8(uint32_t address);
uint32_t execute_load_u16(uint32_t address);
uint32_t execute_load_u32(uint32_t address);
uint32_t execute_load_s8(uint32_t address);
uint32_t execute_load_s16(uint32_t address);

void execute_store_u8(uint32_t address, uint32_t source);
void execute_store_u16(uint32_t address, uint32_t source);
void execute_store_u32(uint32_t address, uint32_t source);

uint32_t execute_arm_translate(uint32_t cycles);

void init_translater(void);
void cpu_write_mem_savestate(FILE *savestate_file);
void cpu_read_savestate(FILE *savestate_file);

uint8_t *block_lookup_address_arm(uint32_t pc);
uint8_t *block_lookup_address_thumb(uint32_t pc);
int32_t translate_block_arm(uint32_t pc, translation_region_type translation_region, uint32_t smc_enable);
int32_t translate_block_thumb(uint32_t pc, translation_region_type translation_region, uint32_t smc_enable);

void flush_translation_cache_rom(void);
void flush_translation_cache_ram(void);
void flush_translation_cache_bios(void);
void dump_translation_cache(void);

void init_cpu(void);
void move_reg(uint32_t *new_reg);

#endif

