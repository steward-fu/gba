// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef __MENU_H__
#define __MENU_H__

#define SCREEN_W 960
#define SCREEN_H 540
#define MAX_FILE_LIST 22

typedef struct {
    int cur_sel;
    int cur_history;
    int total_file;
    int last_history;
    char rom_dir[255];
    char rom_file[255];
    char history[MAX_FILE_LIST][255];
} mycfg_t;

int load_file(char *result);
int get_shot_file(char *buf);

#endif
