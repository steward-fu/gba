// SPDX-License-Identifier: GPL-2.0-or-later

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <wchar.h>
#include <libgen.h>
#include <string.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <pthread.h>
#include <sys/time.h>
#include <linux/input.h>

#include "cpu.h"
#include "memory.h"
#include "video.h"
#include "input.h"
#include "sound.h"
#include "main.h"
#include "menu.h"
#include "zip.h"
#include "cheat.h"

mycfg_t mycfg = { 0 };
extern myvideo_t myvideo;

static int skip_file(const struct dirent *entry)
{
    const char *n = entry->d_name;
    size_t len = strlen(n);

    if (!strcmp(n, ".")) {
        return 0;
    }
    if ((len > 4) && !strcasecmp(n + len - 4, ".sav")) {
        return 0;
    }
    return 1;
}

static int get_file_path(const char *folder, int idx, char *buf, int fullpath)
{
    int i = 0;
    int r = -1;
    int cnt = 0;
    int pos = 0;
    DIR *d = NULL;
    struct dirent **namelist = NULL;

    if (!folder || !buf) {
        error("Invalid args\n");
        return r;
    }

    cnt = scandir(folder, &namelist, skip_file, alphasort);
    if (cnt == -1) {
        error("Failed to scan dir \"%s\"\n", folder);
        return r;
    }

    pos = 0;
    for (i = 0; i < cnt; i++) {
        if (pos == idx) {
            r = namelist[i]->d_type;
            if (fullpath) {
                sprintf(buf, "%s/%s", folder, namelist[i]->d_name);
            }
            else {
                strcpy(buf, namelist[i]->d_name);
            }
        }
        pos += 1;
        free(namelist[i]);
    }
    free(namelist);

    return r;
}

static int get_file_cnt(const char *path, int type)
{
    int i = 0;
    int cnt = 0;
    int ret = 0;
    DIR *d = NULL;
    struct dirent **namelist = NULL;

    if (!path) {
        error("Invalid arg\n");
        return -1;
    }

    cnt = scandir(path, &namelist, skip_file, alphasort);
    if (cnt == -1) {
        error("Failed to scan dir \"%s\"\n", path);
        return -1;
    }

    ret = 0;
    for (i = 0; i < cnt; i++) {
        if (type == 0) {
            if (namelist[i]->d_type == DT_DIR) {
                ret += 1;
            }
        }
        else if (type == 1) {
            if ((namelist[i]->d_type == DT_REG) || (namelist[i]->d_type == DT_LNK)) {
                ret += 1;
            }
        }
        else {
            ret += 1;
        }
        free(namelist[i]);
    }
    free(namelist);

    return ret;
}

void draw_file(const char *text, int hl, int x, int y)
{
    int w = 0, h = 0;
    gfx_rect_t rt = { 0 };
    gfx_surface_t *t0 = NULL;
    uint32_t bg = hl ? gfx_map_rgb(myvideo.screen, 255, 0, 0) : gfx_map_rgb(myvideo.screen, 0, 0, 0);

    gfx_text_size(myvideo.font_file, text, &w, &h);
    t0 = gfx_render_text(myvideo.font_file, text, 255, 255, 255);
    if (t0) {
        if (hl) {
            rt.x = 28;
            rt.y = y - 1;
            rt.w = SCREEN_W - 5;
            rt.h = t0->h + 2;
            gfx_fill_rect(myvideo.screen, &rt, bg);
        }
        rt.x = 32;
        rt.y = y - 1;
        rt.w = 0;
        rt.h = 0;
        gfx_blit(t0, NULL, myvideo.screen, &rt);
        gfx_free_surface(t0);
    }
}

int get_shot_file(char *buf)
{
    int i = 0;
    int pos = 0;
    char name[255] = { 0 };
    int len = strlen(mycfg.rom_file);

    strcpy(name, mycfg.rom_file);

    for (i = len - 1; i > 0; i--) {
        if (name[i] == '/') {
            strcat(buf, SHOT_PATH);
            strcat(buf, "/");
            strcat(buf, &name[i + 1]);
            strcat(buf, ".png");
            break;
        }
    }

    return 0;
}

// screenshot of the selected rom, bottom right, 480 px wide, 96/255 alpha
static void draw_shot(const gfx_surface_t *png)
{
    gfx_rect_t rt = { 0 };
    gfx_rect_t b = { 0 };
    float mul = 480.0 / png->w;
    uint32_t red = gfx_map_rgb(myvideo.screen, 255, 0, 0);
    gfx_surface_t *t0 = NULL;

    rt.w = png->w * mul + 2;
    rt.h = png->h * mul + 2;
    rt.x = SCREEN_W - rt.w;
    rt.y = SCREEN_H - rt.h;

    b = (gfx_rect_t){ rt.x, rt.y, rt.w, 1 };
    gfx_fill_rect(myvideo.screen, &b, red);
    b = (gfx_rect_t){ rt.x, rt.y + rt.h - 1, rt.w, 1 };
    gfx_fill_rect(myvideo.screen, &b, red);
    b = (gfx_rect_t){ rt.x, rt.y, 1, rt.h };
    gfx_fill_rect(myvideo.screen, &b, red);
    b = (gfx_rect_t){ rt.x + rt.w - 1, rt.y, 1, rt.h };
    gfx_fill_rect(myvideo.screen, &b, red);

    t0 = gfx_create_surface(png->w * mul, png->h * mul, 32);
    if (t0) {
        gfx_stretch(png, t0);
        t0->has_alpha = 0;
        t0->alpha = 96;
        rt.w = t0->w;
        rt.h = t0->h;
        rt.x = SCREEN_W - t0->w - 1;
        rt.y = SCREEN_H - t0->h - 1;
        gfx_blit(t0, NULL, myvideo.screen, &rt);
        gfx_free_surface(t0);
    }
}

static int draw_history_list(void)
{
    int i = 0;
    int s0 = 0;
    int s1 = 0;
    int cur_sel_type = 0;
    char buf[255] = { 0 };
    char file[255] = { 0 };
    gfx_surface_t *png = NULL;

    gfx_fill_rect(myvideo.screen, NULL, gfx_map_rgb(myvideo.screen, 0, 0, 0));

    for (i = 0; i < MAX_FILE_LIST; i++) {
        gfx_rect_t rt = { 3, 8 + (i * (FONT_FILE_SIZE + 4)), 20, 20 };
        gfx_blit(myvideo.rom_icon, NULL, myvideo.screen, &rt);

        sprintf(buf, "%s", basename(mycfg.history[i]));
        draw_file(buf, i == mycfg.cur_history, 54, 8 + (i * (FONT_FILE_SIZE + 4)));

        if (i == mycfg.cur_history) {
            strcpy(mycfg.rom_file, mycfg.history[i]);

            memset(buf, 0, sizeof(buf));
            get_shot_file(buf);
            png = gfx_load_png(buf);
        }
    }

    if (png) {
        draw_shot(png);
        gfx_free_surface(png);
    }

    return 0;
}

static int draw_file_list(const char *path, int start)
{
    int i = 0;
    int s0 = 0;
    int s1 = 0;
    int cur_sel_type = 0;
    char file[255] = { 0 };
    char buf[255] = { 0 };
    gfx_surface_t *png = NULL;

    if (mycfg.total_file > MAX_FILE_LIST) {
        s0 = mycfg.cur_sel - 11;
        s1 = mycfg.cur_sel + 11;
        if (s0 < 0) {
            s1 -= s0;
            s0 = 0;
        }
        if (s1 > mycfg.total_file) {
            s0 -= (s1 - mycfg.total_file);
            s1 = mycfg.total_file;
        }
    }
    else {
        s0 = 0;
        s1 = mycfg.total_file;
    }
    gfx_fill_rect(myvideo.screen, NULL, gfx_map_rgb(myvideo.screen, 0, 0, 0));

    for (i = s0; i < s1; i++) {
        gfx_rect_t rt = { 3, 8 + ((i - s0) * (FONT_FILE_SIZE + 4)), 20, 20 };
        int r = get_file_path(mycfg.rom_dir, i, file, 0);

        if (r == DT_DIR) {
            strcat(file, "/");
            gfx_blit(myvideo.dir_icon, NULL, myvideo.screen, &rt);
        }
        else {
            gfx_blit(myvideo.rom_icon, NULL, myvideo.screen, &rt);
        }

        sprintf(buf, "%s", file);
        draw_file(buf, i == mycfg.cur_sel, 54, 8 + ((i - s0) * (FONT_FILE_SIZE + 4)));
        if (i == mycfg.cur_sel) {
            cur_sel_type = r;
            get_file_path(mycfg.rom_dir, i, mycfg.rom_file, 1);

            memset(buf, 0, sizeof(buf));
            get_shot_file(buf);
            png = gfx_load_png(buf);
        }
    }

    if (png) {
        draw_shot(png);
        gfx_free_surface(png);
    }

    return cur_sel_type;
}

int load_file(char *result)
{
    int i = 0;
    int fd = -1;
    int ret = 0;
    int update = 0;
    int last_keysym = 0;
    int show_history = 0;
    int cur_sel_type = 0;
    char buf[255] = { 0 };
    char path[255] = { 0 };
    int key_code = 0;
    int key_pressed = 0;

    memset(&mycfg, 0, sizeof(mycfg));

    gfx_set_shader(NULL);
    myvideo.screen = gfx_set_mode(960, 540);
    if (!myvideo.screen) {
        error("Failed to set video mode to 960x540\n");
        quit_main();
        return -1;
    }

    if (access(CFG_FILE, F_OK) == 0) {
        fd = open(CFG_FILE, O_RDONLY);

        if (fd > 0) {
            read(fd, &mycfg, sizeof(mycfg));
            close(fd);
        }
    }

    if (mycfg.rom_dir[0] == 0) {
        strcpy(mycfg.rom_dir, "/");
        strcpy(mycfg.rom_file, mycfg.rom_dir);
    }

    update = 1;
    mycfg.total_file = get_file_cnt(mycfg.rom_dir, 2);

    while (1) {
        if (read_key(&key_code, &key_pressed)) {
            if (!key_pressed) {
                last_keysym = 0;
                if ((show_history == 0) && (key_code == MYKEY_DEL)) {
                    sprintf(buf, "rm -rf \"%s\"", mycfg.rom_file);
                    system(buf);

                    update = 1;
                    mycfg.cur_sel = 0;
                    mycfg.total_file = get_file_cnt(mycfg.rom_dir, 2);
                }
            }
            else {
                last_keysym = key_code;
            }
        }

        if (last_keysym == MYKEY_UP) {
            if (show_history) {
                if (mycfg.cur_history > 0) {
                    update = 1;
                    mycfg.cur_history -= 1;
                }
            }
            else {
                if (mycfg.cur_sel > 0) {
                    update = 1;
                    mycfg.cur_sel -= 1;
                }
            }
        }
        else if (last_keysym == MYKEY_DOWN) {
            if (show_history) {
                if (mycfg.cur_history < (MAX_FILE_LIST - 1)) {
                    update = 1;
                    mycfg.cur_history += 1;
                }
            }
            else {
                if ((mycfg.total_file > 0) && (mycfg.cur_sel < (mycfg.total_file - 1))) {
                    update = 1;
                    mycfg.cur_sel += 1;
                }
            }
        }
        else if (last_keysym == MYKEY_L) {
            if (show_history) {
                update = 1;
                mycfg.cur_history = 0;
            }
            else {
                update = 1;
                mycfg.cur_sel -= MAX_FILE_LIST;
                if (mycfg.cur_sel < 0) {
                    mycfg.cur_sel = 0;
                }
            }
        }
        else if (last_keysym == MYKEY_R) {
            if (show_history) {
                update = 1;
                mycfg.cur_history = MAX_FILE_LIST - 1;
            }
            else {
                update = 1;
                mycfg.cur_sel += MAX_FILE_LIST;
                if (mycfg.cur_sel >= mycfg.total_file) {
                    mycfg.cur_sel = mycfg.total_file - 1;
                }
            }
        }
        else if (last_keysym == MYKEY_A) {
            if (show_history) {
                if (strlen(mycfg.history[mycfg.cur_history]) == 0) {
                    update = 1;
                    mycfg.cur_history = 0;
                }
                else {
                    ret = 1;
                    strcpy(mycfg.rom_file, mycfg.history[mycfg.cur_history]);
                    break;
                }
            }
            else {
                if (cur_sel_type != DT_DIR) {
                    int i = 0;
                    int found = 0;

                    for (i = 0; i < MAX_FILE_LIST; i++) {
                        if (!strcmp(mycfg.rom_file, mycfg.history[i])) {
                            found = 1;
                            break;
                        }
                    }

                    if (strcasestr(mycfg.rom_file, ".gba")) {
                        ret = 1;
                        if (found == 0) {
                            strcpy(mycfg.history[mycfg.last_history++], mycfg.rom_file);
                            mycfg.last_history %= MAX_FILE_LIST;
                        }
                        break;
                    }
                }
                else {
                    int i = 0;
                    int cnt = 2;
                    int len = strlen(mycfg.rom_file);

                    if ((len >= 2) && (mycfg.rom_file[len - 1] != '.') && (mycfg.rom_file[len - 2] != '.')) {
                        // next dir
                        update = 1;
                    }
                    else {
                        // previous dir
                        for (i = len - 1; i > 0; i--) {
                            if (mycfg.rom_file[i] == '/') {
                                cnt -= 1;
                                if (cnt == 0) {
                                    update = 1;
                                    mycfg.rom_file[i] = 0;
                                    break;
                                }
                            }
                        }
                    }

                    if (update) {
                        mycfg.cur_sel = 0;
                        strcpy(mycfg.rom_dir, mycfg.rom_file);
                        mycfg.total_file = get_file_cnt(mycfg.rom_dir, 2);
                    }
                }
            }
        }
        else if (last_keysym == MYKEY_B) {
            if (show_history == 0) {
                int i = 0;
                int cnt = 2;
                int len = strlen(mycfg.rom_file);

                for (i = len - 1; i > 0; i--) {
                    if (mycfg.rom_file[i] == '/') {
                        cnt -= 1;
                        if (cnt == 0) {
                            update = 1;
                            mycfg.rom_file[i] = 0;
                            break;
                        }
                    }
                }

                if (update) {
                    mycfg.cur_sel = 0;
                    strcpy(mycfg.rom_dir, mycfg.rom_file);
                    mycfg.total_file = get_file_cnt(mycfg.rom_dir, 2);
                }
            }
        }
        else if (last_keysym == MYKEY_START) {
            show_history ^= 1;
            update = 1;
        }
        else if (last_keysym == MYKEY_MENU) {
            ret = -1;
            break;
        }
        else if (last_keysym == MYKEY_EXIT) {
            quit_main();
        }

        if (update) {
            update = 0;
            if (show_history) {
                draw_history_list();
            }
            else {
                cur_sel_type = draw_file_list(mycfg.rom_dir, mycfg.cur_sel);
            }
            gfx_flip(myvideo.screen);
        }

        usleep(100000);
    }

    if (ret > 0) {
        strcpy(result, mycfg.rom_file);
    }

    fd = open(CFG_FILE, O_WRONLY | O_CREAT, 0644);
    if (fd > 0) {
        write(fd, &mycfg, sizeof(mycfg));
        close(fd);
    }

    gfx_set_shader("LCD3X");
    myvideo.screen = gfx_set_mode(240, 160);
    if (!myvideo.screen) {
        error("Failed to set video mode to 240x160\n");
        quit_main();
        return -1;
    }

    return ret;
}
