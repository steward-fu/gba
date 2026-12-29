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

#include "cpu.h"
#include "main.h"
#include "menu.h"
#include "timer.h"
#include "video.h"
#include "input.h"
#include "sound.h"
#include "cheat.h"
#include "memory.h"

cheat_type cheats[MAX_CHEATS];
uint32_t num_cheats;

void decrypt_gsa_code(uint32_t *address_ptr, uint32_t *value_ptr, cheat_variant_enum cheat_variant)
{
    uint32_t i = 0;
    uint32_t address = *address_ptr;
    uint32_t value = *value_ptr;
    uint32_t r = 0xc6ef3720;

    uint32_t seeds_v1[4] = { 0x09f4fbbd, 0x9681884a, 0x352027e9, 0xf3dee5a7 };
    uint32_t seeds_v3[4] = { 0x7aa9648f, 0x7fae6994, 0xc0efaad5, 0x42712c57 };
    uint32_t *seeds = NULL;

    if (cheat_variant == CHEAT_TYPE_GAMESHARK_V1) {
        seeds = seeds_v1;
    }
    else {
        seeds = seeds_v3;
    }

    for (i = 0; i < 32; i++) {
        value -= ((address << 4) + seeds[2]) ^ (address + r) ^ ((address >> 5) + seeds[3]);
        address -= ((value << 4) + seeds[0]) ^ (value + r) ^ ((value >> 5) + seeds[1]);
        r -= 0x9e3779b9;
    }

    *address_ptr = address;
    *value_ptr = value;
}

void add_cheats(char *fname)
{
    FILE *cheats_file = NULL;
    char current_line[255] = { 0 };
    char *name_ptr = NULL;
    uint32_t *cheat_code_ptr = NULL;
    uint32_t address = 0;
    uint32_t value = 0;
    uint32_t num_cheat_lines = 0;
    uint32_t cheat_name_length = 0;
    cheat_variant_enum current_cheat_variant = { 0 };

    num_cheats = 0;
    cheats_file = fopen(fname, "rb");

    if (cheats_file) {
        while (fgets(current_line, 255, cheats_file)) {
            name_ptr = strchr(current_line, ' ');
            if (name_ptr) {
                *name_ptr = 0;
                name_ptr++;
            }

            if (!strcasecmp(current_line, "gameshark_v1") || !strcasecmp(current_line, "gameshark_v2") || !strcasecmp(current_line, "PAR_v1") || !strcasecmp(current_line, "PAR_v2")) {
                current_cheat_variant = CHEAT_TYPE_GAMESHARK_V1;
            }
            else if (!strcasecmp(current_line, "gameshark_v3") || !strcasecmp(current_line, "PAR_v3")) {
                current_cheat_variant = CHEAT_TYPE_GAMESHARK_V3;
            }
            else {
                current_cheat_variant = CHEAT_TYPE_INVALID;
            }

            if (current_cheat_variant != CHEAT_TYPE_INVALID) {
                strncpy(cheats[num_cheats].cheat_name, name_ptr, CHEAT_NAME_LENGTH - 1);
                cheats[num_cheats].cheat_name[CHEAT_NAME_LENGTH - 1] = 0;
                cheat_name_length = strlen(cheats[num_cheats].cheat_name);
                if (cheat_name_length && ((cheats[num_cheats].cheat_name[cheat_name_length - 1] == '\n') || (cheats[num_cheats].cheat_name[cheat_name_length - 1] == '\r'))) {
                    cheats[num_cheats].cheat_name[cheat_name_length - 1] = 0;
                    cheat_name_length--;
                }

                if (cheat_name_length && cheats[num_cheats].cheat_name[cheat_name_length - 1] == '\r') {
                    cheats[num_cheats].cheat_name[cheat_name_length - 1] = 0;
                }

                cheats[num_cheats].cheat_variant = current_cheat_variant;
                cheat_code_ptr = cheats[num_cheats].cheat_codes;
                num_cheat_lines = 0;

                while (fgets(current_line, 255, cheats_file)) {
                    if (strlen(current_line) < 3) {
                        break;
                    }

                    sscanf(current_line, "%08x %08x", &address, &value);

                    decrypt_gsa_code(&address, &value, current_cheat_variant);

                    cheat_code_ptr[0] = address;
                    cheat_code_ptr[1] = value;

                    cheat_code_ptr += 2;
                    num_cheat_lines++;
                }

                cheats[num_cheats].num_cheat_lines = num_cheat_lines;

                num_cheats++;
            }
        }

        fclose(cheats_file);
    }
}

void process_cheat_gs1(cheat_type *cheat)
{
    uint32_t cheat_opcode;
    uint32_t *code_ptr = cheat->cheat_codes;
    uint32_t address = 0;
    uint32_t value = 0;
    uint32_t i = 0;

    for (i = 0; i < cheat->num_cheat_lines; i++) {
        address = code_ptr[0];
        value = code_ptr[1];

        code_ptr += 2;
        cheat_opcode = address >> 28;
        address &= 0xFFFFFFF;

        switch (cheat_opcode) {
        case 0x0:
            write_memory8(address, value);
            break;

        case 0x1:
            write_memory16(address, value);
            break;

        case 0x2:
            write_memory32(address, value);
            break;

        case 0x3: {
            uint32_t num_addresses = address & 0xFFFF;
            uint32_t address1, address2;
            uint32_t i2;

            for (i2 = 0; i2 < num_addresses; i2++) {
                address1 = code_ptr[0];
                address2 = code_ptr[1];
                code_ptr += 2;
                i++;

                write_memory32(address1, value);
                if (address2 != 0)
                    write_memory32(address2, value);
            }
            break;
        }

        // ROM patch not supported yet
        case 0x6:
            break;

        // GS button down not supported yet
        case 0x8:
            break;

        // Reencryption (DEADFACE) not supported yet
        case 0xD:
            if (read_memory16(address) != (value & 0xFFFF)) {
                code_ptr += 2;
                i++;
            }
            break;

        case 0xE:
            if (read_memory16(value & 0xFFFFFFF) != (address & 0xFFFF)) {
                uint32_t skip = ((address >> 16) & 0x03);
                code_ptr += skip * 2;
                i += skip;
            }
            break;

        // Hook routine not supported yet (not important??)
        case 0x0F:
            break;
        }
    }
}

void process_cheat_gs3(cheat_type *cheat)
{
    uint32_t cheat_opcode = 0;
    uint32_t *code_ptr = cheat->cheat_codes;
    uint32_t address = 0;
    uint32_t value = 0;
    uint32_t i = 0;

    for (i = 0; i < cheat->num_cheat_lines; i++) {
        address = code_ptr[0];
        value = code_ptr[1];

        code_ptr += 2;
        cheat_opcode = address >> 28;
        address &= 0xFFFFFFF;

        switch (cheat_opcode) {
        case 0x0:
            cheat_opcode = address >> 24;
            address = (address & 0xFFFFF) + ((address << 4) & 0xF000000);

            switch (cheat_opcode) {
            case 0x0: {
                uint32_t iterations = value >> 24;
                uint32_t i2 = 0;

                value &= 0xff;
                for (i2 = 0; i2 <= iterations; i2++, address++) {
                    write_memory8(address, value);
                }
                break;
            }

            case 0x2: {
                uint32_t iterations = value >> 16;
                uint32_t i2 = 0;

                value &= 0xFFFF;

                for (i2 = 0; i2 <= iterations; i2++, address += 2) {
                    write_memory16(address, value);
                }
                break;
            }

            case 0x4:
                write_memory32(address, value);
                break;
            }
            break;

        case 0x4:
            cheat_opcode = address >> 24;
            address = (address & 0xFFFFF) + ((address << 4) & 0xF000000);

            switch (cheat_opcode) {
            case 0x0:
                address = read_memory32(address) + (value >> 24);
                write_memory8(address, value & 0xFF);
                break;

            case 0x2:
                address = read_memory32(address) + ((value >> 16) * 2);
                write_memory16(address, value & 0xFFFF);
                break;

            case 0x4:
                address = read_memory32(address);
                write_memory32(address, value);
                break;
            }
            break;

        case 0x8:
            cheat_opcode = address >> 24;
            address = (address & 0xFFFFF) + ((address << 4) & 0xF000000);

            switch (cheat_opcode) {
            case 0x0:
                value = (value & 0xFF) + read_memory8(address);
                write_memory8(address, value);
                break;

            case 0x2:
                value = (value & 0xFFFF) + read_memory16(address);
                write_memory16(address, value);
                break;

            case 0x4:
                value = value + read_memory32(address);
                write_memory32(address, value);
                break;
            }
            break;

        case 0xC:
            cheat_opcode = address >> 24;
            address = (address & 0xFFFFFF) + 0x4000000;

            switch (cheat_opcode) {
            case 0x6:
                write_memory16(address, value);
                break;

            case 0x7:
                write_memory32(address, value);
                break;
            }
            break;
        }
    }
}

int process_cheats(void)
{
    for (int i = 0; i < num_cheats; i++) {
        if (cheats[i].cheat_active == 0) {
            continue;
        }

        switch (cheats[i].cheat_variant) {
        case CHEAT_TYPE_GAMESHARK_V1:
            process_cheat_gs1(cheats + i);
            break;
        case CHEAT_TYPE_GAMESHARK_V3:
            process_cheat_gs3(cheats + i);
            break;
        default:
            break;
        }
    }

    return 0;
}

