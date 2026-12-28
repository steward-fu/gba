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

#include <SDL.h>
#include <SDL_ttf.h>
#include <SDL_image.h>

#include "common.h"

#define SCREEN_W 960
#define SCREEN_H 540
#define MAX_FILE_LIST 22
#define FONT_FILE_SIZE 20
#define FONT_INFO_SIZE 10

extern SDL_Surface *screen;
extern SDL_Surface *dir_icon;
extern SDL_Surface *rom_icon;
extern TTF_Font *font_file;
extern TTF_Font *font_info;
extern char main_path[255];

struct {
    int cur_sel;
    int cur_history;
    int total_file;
    int last_history;
    char rom_dir[255];
    char rom_file[255];
    char history[MAX_FILE_LIST][255];
} mycfg = { 0 };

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
    uint32_t bg = 0;
    int w = 0, h = 0;
    SDL_Rect rt = { 0 };
    SDL_Color col = { 0 };
    SDL_Surface *t1 = NULL;

    if (hl) {
        col.r = 255;
        col.g = 255;
        col.b = 255;
        bg = SDL_MapRGB(screen->format, 255, 0, 0);
    }
    else {
        col.r = 255;
        col.g = 255;
        col.b = 255;
        bg = SDL_MapRGB(screen->format, 0, 0, 0);
    }

    TTF_SizeUTF8(font_file, text, &w, &h);
    SDL_Surface *t0 = TTF_RenderUTF8_Solid(font_file, text, col);
    if (t0) {
        if (hl) {
            t1 = SDL_CreateRGBSurface(SDL_SWSURFACE, t0->w, t0->h + 2, 16, 0, 0, 0, 0);
            if (t1) {
                SDL_FillRect(t1, &t1->clip_rect, bg);
                SDL_BlitSurface(t0, NULL, t1, NULL);
                rt.x = 28;
                rt.y = y - 1;
                rt.w = SCREEN_W - 5;
                rt.h = t0->h + 2;
                SDL_FillRect(screen, &rt, bg);

                rt.x = 32;
                rt.w = 0;
                rt.h = 0;
                SDL_BlitSurface(t1, NULL, screen, &rt);
                SDL_FreeSurface(t1);
            }
        }
        else {
            rt.x = 32;
            rt.y = y - 1;
            rt.w = 0;
            rt.h = 0;
            SDL_BlitSurface(t0, NULL, screen, &rt);
        }
        SDL_FreeSurface(t0);
    }
}

static uint64_t get_time_us(void)
{
    struct timeval tv = { 0 };

    gettimeofday(&tv, NULL);

    return (uint64_t)tv.tv_sec * 1000000ULL + tv.tv_usec;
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

static int draw_history_list(void)
{
    int i = 0;
    int s0 = 0;
    int s1 = 0;
    int cur_sel_type = 0;
    char buf[255] = { 0 };
    char file[255] = { 0 };
    SDL_Surface *png = NULL;

    SDL_FillRect(screen, &screen->clip_rect, SDL_MapRGB(screen->format, 0, 0, 0));

    for (i = 0; i < MAX_FILE_LIST; i++) {
        SDL_Rect rt = { 3, 8 + (i * (FONT_FILE_SIZE + 4)), 20, 20 };
        SDL_BlitSurface(rom_icon, NULL, screen, &rt);

        sprintf(buf, "%s", basename(mycfg.history[i]));
        draw_file(buf, i == mycfg.cur_history, 54, 8 + (i * (FONT_FILE_SIZE + 4)));

        if (i == mycfg.cur_history) {
            strcpy(mycfg.rom_file, mycfg.history[i]);

            memset(buf, 0, sizeof(buf));
            get_shot_file(buf);
            png = IMG_Load(buf);
        }
    }

    if (png) {
        SDL_Rect rt = { 0 };
        int w = png->w;
        int h = png->h;
        float mul = 480.0 / png->w;

        rt.w = png->w * mul + 2;
        rt.h = png->h * mul + 2;
        rt.x = SCREEN_W - rt.w;
        rt.y = SCREEN_H - rt.h;

        SDL_Rect b;
        Uint32 red = SDL_MapRGB(screen->format, 255, 0, 0);

        b = (SDL_Rect){ rt.x, rt.y, rt.w, 1 };
        SDL_FillRect(screen, &b, red);
        b = (SDL_Rect){ rt.x, rt.y + rt.h - 1, rt.w, 1 };
        SDL_FillRect(screen, &b, red);
        b = (SDL_Rect){ rt.x, rt.y, 1, rt.h };
        SDL_FillRect(screen, &b, red);
        b = (SDL_Rect){ rt.x + rt.w - 1, rt.y, 1, rt.h };
        SDL_FillRect(screen, &b, red);

        SDL_Surface *t0 = SDL_CreateRGBSurface(SDL_SWSURFACE, png->w * mul, png->h * mul, 32, 0, 0, 0, 0);
        SDL_Surface *t1 = SDL_ConvertSurface(png, t0->format, 0);
        rt.w = t0->w;
        rt.h = t0->h;
        rt.x = SCREEN_W - t0->w - 1;
        rt.y = SCREEN_H - t0->h - 1;
        SDL_SoftStretch(t1, NULL, t0, NULL);
        SDL_SetAlpha(t0, SDL_SRCALPHA, 96);
        SDL_BlitSurface(t0, NULL, screen, &rt);
        SDL_FreeSurface(t0);
        SDL_FreeSurface(t1);
        SDL_FreeSurface(png);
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
    SDL_Surface *png = NULL;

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
    SDL_FillRect(screen, &screen->clip_rect, SDL_MapRGB(screen->format, 0, 0, 0));

    for (i = s0; i < s1; i++) {
        SDL_Rect rt = { 3, 8 + ((i - s0) * (FONT_FILE_SIZE + 4)), 20, 20 };
        int r = get_file_path(mycfg.rom_dir, i, file, 0);

        if (r == DT_DIR) {
            strcat(file, "/");
            SDL_BlitSurface(dir_icon, NULL, screen, &rt);
        }
        else {
            SDL_BlitSurface(rom_icon, NULL, screen, &rt);
        }

        sprintf(buf, "%s", file);
        draw_file(buf, i == mycfg.cur_sel, 54, 8 + ((i - s0) * (FONT_FILE_SIZE + 4)));
        if (i == mycfg.cur_sel) {
            cur_sel_type = r;
            get_file_path(mycfg.rom_dir, i, mycfg.rom_file, 1);

            memset(buf, 0, sizeof(buf));
            get_shot_file(buf);
            png = IMG_Load(buf);
        }
    }

    if (png) {
        SDL_Rect rt = { 0 };
        int w = png->w;
        int h = png->h;
        float mul = 480.0 / png->w;

        rt.w = png->w * mul + 2;
        rt.h = png->h * mul + 2;
        rt.x = SCREEN_W - rt.w;
        rt.y = SCREEN_H - rt.h;

        SDL_Rect b;
        Uint32 red = SDL_MapRGB(screen->format, 255, 0, 0);

        b = (SDL_Rect){ rt.x, rt.y, rt.w, 1 };
        SDL_FillRect(screen, &b, red);
        b = (SDL_Rect){ rt.x, rt.y + rt.h - 1, rt.w, 1 };
        SDL_FillRect(screen, &b, red);
        b = (SDL_Rect){ rt.x, rt.y, 1, rt.h };
        SDL_FillRect(screen, &b, red);
        b = (SDL_Rect){ rt.x + rt.w - 1, rt.y, 1, rt.h };
        SDL_FillRect(screen, &b, red);

        SDL_Surface *t0 = SDL_CreateRGBSurface(SDL_SWSURFACE, png->w * mul, png->h * mul, 32, 0, 0, 0, 0);
        SDL_Surface *t1 = SDL_ConvertSurface(png, t0->format, 0);
        rt.w = t0->w;
        rt.h = t0->h;
        rt.x = SCREEN_W - t0->w - 1;
        rt.y = SCREEN_H - t0->h - 1;
        SDL_SoftStretch(t1, NULL, t0, NULL);
        SDL_SetAlpha(t0, SDL_SRCALPHA, 96);
        SDL_BlitSurface(t0, NULL, screen, &rt);
        SDL_FreeSurface(t0);
        SDL_FreeSurface(t1);
        SDL_FreeSurface(png);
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
    SDL_Event event = { 0 };

    memset(&mycfg, 0, sizeof(mycfg));

    SDL_ChangeShaderCode(NULL);
    screen = SDL_SetVideoMode(960, 540, 16, SDL_SWSURFACE);
    if (!screen) {
        error("Failed to set video mode to 960x540\n");
        quit_main();
        return -1;
    }

    if (access(GBA_CFG_FILE, F_OK) == 0) {
        fd = open(GBA_CFG_FILE, O_RDONLY);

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
        if (SDL_PollEvent(&event)) {
            switch (event.type) {
            case SDL_KEYUP:
                last_keysym = 0;
                if ((show_history == 0) && (event.key.keysym.sym == MYKEY_DEL)) {
                    sprintf(buf, "rm -rf \"%s\"", mycfg.rom_file);
                    system(buf);

                    update = 1;
                    mycfg.cur_sel = 0;
                    mycfg.total_file = get_file_cnt(mycfg.rom_dir, 2);
                }
                break;
            case SDL_KEYDOWN:
                last_keysym = event.key.keysym.sym;
                break;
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
            SDL_Flip(screen);
        }

        SDL_Delay(100);
    }

    if (ret > 0) {
        strcpy(result, mycfg.rom_file);
    }

    fd = open(GBA_CFG_FILE, O_WRONLY | O_CREAT, 0644);
    if (fd > 0) {
        write(fd, &mycfg, sizeof(mycfg));
        close(fd);
    }

    SDL_ChangeShaderCode("LCD3X");
    screen = SDL_SetVideoMode(240, 160, 16, SDL_SWSURFACE);
    if (!screen) {
        error("Failed to set video mode to 240x160\n");
        quit_main();
        return -1;
    }

    return ret;
}
