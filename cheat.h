// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef __CHEAT_H__
#define __CHEAT_H__

#define CHEAT_NAME_LENGTH 64

typedef enum {
    CHEAT_TYPE_GAMESHARK_V1,
    CHEAT_TYPE_GAMESHARK_V3,
    CHEAT_TYPE_RAW,
    CHEAT_TYPE_INVALID
} cheat_variant_enum;

typedef struct {
    char cheat_name[CHEAT_NAME_LENGTH];
    uint32_t cheat_active;
    uint32_t cheat_codes[255];      // address, value pairs
    uint8_t cheat_width[127];       // CHEAT_TYPE_RAW: bytes per write (1, 2, 4)
    uint32_t num_cheat_lines;
    cheat_variant_enum cheat_variant;
} cheat_type;

void add_cheats(char *fname);
int process_cheats(void);

#define MAX_CHEATS 16

#endif

