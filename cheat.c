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

/*
 * .cht file next to the rom (same name), UTF-8:
 *
 *   [<type>] [on|off] <name>
 *   <code line>
 *   ...
 *   <empty line ends the cheat>
 *
 * Without a type the cheat is raw, e.g.
 *   off 戰後金錢
 *   02029750:0098967F
 *
 * type: gameshark_v1 / gameshark_v2 / PAR_v1 / PAR_v2   (encrypted)
 *       gameshark_v3 / PAR_v3                           (encrypted)
 *       raw    unencrypted "AAAAAAAA:VVVVVVVV" or "AAAAAAAA VVVVVVVV";
 *              the number of value digits picks the write size:
 *              1-2 = 8 bit, 3-4 = 16 bit, 5-8 = 32 bit
 * on/off: whether the cheat is applied (default on)
 * Lines starting with '#' or ';' are comments.
 */
static char *trim(char *s)
{
    char *e = NULL;

    while (*s == ' ' || *s == '\t') {
        s++;
    }
    e = s + strlen(s);
    while ((e > s) && ((e[-1] == '\n') || (e[-1] == '\r') || (e[-1] == ' ') || (e[-1] == '\t'))) {
        *--e = 0;
    }
    return s;
}

static cheat_variant_enum cheat_type_of(const char *s)
{
    if (!strcasecmp(s, "gameshark_v1") || !strcasecmp(s, "gameshark_v2") || !strcasecmp(s, "PAR_v1") || !strcasecmp(s, "PAR_v2")) {
        return CHEAT_TYPE_GAMESHARK_V1;
    }
    if (!strcasecmp(s, "gameshark_v3") || !strcasecmp(s, "PAR_v3")) {
        return CHEAT_TYPE_GAMESHARK_V3;
    }
    if (!strcasecmp(s, "raw")) {
        return CHEAT_TYPE_RAW;
    }
    return CHEAT_TYPE_INVALID;
}

// "AAAAAAAA:VVVVVVVV" or "AAAAAAAA VVVVVVVV"; returns value digits, 0 if invalid
static int parse_code(char *line, uint32_t *address, uint32_t *value)
{
    char *end = NULL;
    char *v = NULL;

    *address = strtoul(line, &end, 16);
    if ((end == line) || ((*end != ':') && (*end != ' ') && (*end != '\t'))) {
        return 0;
    }

    v = end + 1;
    while (*v == ' ' || *v == '\t') {
        v++;
    }
    *value = strtoul(v, &end, 16);
    if (end == v) {
        return 0;
    }
    return (int)(end - v);
}

void add_cheats(char *fname)
{
    FILE *f = NULL;
    char buf[255] = { 0 };
    cheat_type *ch = NULL;

    num_cheats = 0;
    f = fopen(fname, "rb");
    if (f == NULL) {
        return;
    }

    while ((num_cheats < MAX_CHEATS) && fgets(buf, sizeof(buf), f)) {
        char *line = trim(buf);
        char *name = NULL;
        char *sp = NULL;
        char header[sizeof(buf)] = { 0 };
        cheat_variant_enum type = CHEAT_TYPE_INVALID;
        int active = 1;

        if ((line[0] == 0) || (line[0] == '#') || (line[0] == ';')) {
            continue;
        }

        snprintf(header, sizeof(header), "%s", line);
        sp = strpbrk(line, " \t");
        name = "";
        if (sp) {
            *sp = 0;
            name = trim(sp + 1);
        }
        type = cheat_type_of(line);
        if (type == CHEAT_TYPE_INVALID) {
            uint32_t a = 0, v = 0;

            // a code line without a header: skip it
            if (parse_code(header, &a, &v)) {
                continue;
            }
            // no type keyword: the whole line is the name of a raw cheat
            type = CHEAT_TYPE_RAW;
            name = header;
        }

        if (!strncasecmp(name, "on", 2) && ((name[2] == 0) || (name[2] == ' ') || (name[2] == '\t'))) {
            name = trim(name + 2);
        }
        else if (!strncasecmp(name, "off", 3) && ((name[3] == 0) || (name[3] == ' ') || (name[3] == '\t'))) {
            active = 0;
            name = trim(name + 3);
        }

        ch = &cheats[num_cheats];
        memset(ch, 0, sizeof(*ch));
        snprintf(ch->cheat_name, sizeof(ch->cheat_name), "%s", name);
        ch->cheat_variant = type;
        ch->cheat_active = active;

        while (fgets(buf, sizeof(buf), f)) {
            uint32_t address = 0;
            uint32_t value = 0;
            int digits = 0;

            line = trim(buf);
            if (line[0] == 0) {
                break;
            }
            if ((line[0] == '#') || (line[0] == ';')) {
                continue;
            }
            if (ch->num_cheat_lines >= (sizeof(ch->cheat_width) / sizeof(ch->cheat_width[0]))) {
                continue;
            }

            digits = parse_code(line, &address, &value);
            if (digits == 0) {
                printf("cheat \"%s\": invalid line \"%s\"\n", ch->cheat_name, line);
                continue;
            }

            if (type == CHEAT_TYPE_RAW) {
                ch->cheat_width[ch->num_cheat_lines] = (digits <= 2) ? 1 : ((digits <= 4) ? 2 : 4);
            }
            else {
                decrypt_gsa_code(&address, &value, type);
            }

            ch->cheat_codes[ch->num_cheat_lines * 2 + 0] = address;
            ch->cheat_codes[ch->num_cheat_lines * 2 + 1] = value;
            ch->num_cheat_lines++;
        }

        if (ch->num_cheat_lines == 0) {
            continue;       // e.g. a stray "on" line: not a cheat
        }

        printf("cheat %s: %s (%u line%s)\n", ch->cheat_active ? "on " : "off", ch->cheat_name,
            ch->num_cheat_lines, (ch->num_cheat_lines == 1) ? "" : "s");
        num_cheats++;
    }

    fclose(f);
}

static void process_cheat_raw(cheat_type *cheat)
{
    uint32_t i = 0;

    for (i = 0; i < cheat->num_cheat_lines; i++) {
        uint32_t address = cheat->cheat_codes[i * 2 + 0];
        uint32_t value = cheat->cheat_codes[i * 2 + 1];

        switch (cheat->cheat_width[i]) {
        case 1:
            write_memory8(address, value & 0xFF);
            break;
        case 2:
            write_memory16(address, value & 0xFFFF);
            break;
        default:
            write_memory32(address, value);
            break;
        }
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
        case CHEAT_TYPE_RAW:
            process_cheat_raw(cheats + i);
            break;
        default:
            break;
        }
    }

    return 0;
}

