// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef __JIT_H__
#define __JIT_H__

#include <stdint.h>

#include "cpu.h"

#define MAX_BLOCK_SIZE 8192
#define MAX_EXITS 256

typedef struct {
    uint8_t *block_offset;
    uint16_t flag_data;
    uint8_t condition;
    uint8_t update_cycles;
} block_data_type;

typedef struct {
    uint32_t branch_target;
    uint8_t *branch_source;
} block_exit_type;

typedef struct {
    struct {
        uint8_t rom[ROM_TRANSLATION_CACHE_SIZE] __attribute__((aligned(4096)));
        uint8_t ram[RAM_TRANSLATION_CACHE_SIZE] __attribute__((aligned(4096)));
        uint8_t bios[BIOS_TRANSLATION_CACHE_SIZE] __attribute__((aligned(4096)));
    } cache;

    struct {
        uint8_t *rom;
        uint8_t *ram;
        uint8_t *bios;
    } ptr;

    struct {
        uint8_t *rom;
        uint8_t *ram;
        uint8_t *bios;
    } last_ptr;

    uint32_t *rom_branch_hash[ROM_BRANCH_HASH_SIZE];

    struct {
        uint8_t *ptrs[1024 * 64];
        uint32_t tag_top;
    } ram_block;

    struct {
        uint8_t *ptrs[1024 * 8];
        uint32_t tag_top;
    } bios_block;

    struct {
        uint32_t min;
        uint32_t max;
    } iwram_code, ewram_code;

    struct {
        uint32_t idle_loop_target_pc;
        uint32_t force_pc_update_target;
        uint32_t gate_target_pc[MAX_TRANSLATION_GATES];
        uint32_t gate_targets;
        uint32_t iwram_stack_optimize;

        struct {
            uint32_t u8;
            uint32_t u16;
            uint32_t u32;
        } allow_smc_ram;
    } cfg;

    block_data_type block_data[MAX_BLOCK_SIZE];
    block_exit_type block_exits[MAX_EXITS];
    uint32_t recursion_level;
    uint32_t flush_count;
} myjit_t;

int init_jit(void);

#endif
