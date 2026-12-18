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



#define SCREEN_W            960
#define SCREEN_H            540

#define MAX_PATH 255
#define MAX_FILE_LIST       22
#define FONT_FILE_SIZE      20
#define FONT_INFO_SIZE      10
#define THUMB_PATH          "thumbnails"

int SDL_ChangeShaderCode(const char *n);

extern SDL_Surface *screen;
extern TTF_Font *font_file;
extern TTF_Font *font_info;
extern SDL_Surface *dir_icon;
extern SDL_Surface *rom_icon;
extern char main_path[512];

static char rom_file[MAX_PATH] = { 0 };

static int total_file = 0;
int cur_sel;
    char rom_folder[MAX_PATH];
    char gb_internal_palette[MAX_PATH];
    char gb_palette_twb64_1[MAX_PATH];
    char gb_palette_twb64_2[MAX_PATH];
    char gb_palette_twb64_3[MAX_PATH];
    char gb_palette_pixelshift_1[MAX_PATH];

    int cur_history;
    int last_history;
    char history[MAX_FILE_LIST][MAX_PATH];

static int skip_file(const struct dirent *entry)
{
    const char *ext = strrchr(entry->d_name, '.');

    return !(strcmp(entry->d_name, "..") && (!ext || strcmp(ext, ".gba")));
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
        error("invalid parameters\n");
        return r;
    }

    cnt = scandir(folder, &namelist, skip_file, alphasort);
    if (cnt == -1) {
        error("failed to scan dir \"%s\"\n", folder);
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
        error("invalid path\n");
        return -1;
    }

    cnt = scandir(path, &namelist, skip_file, alphasort);
    if (cnt == -1) {
        error("failed to scan dir \"%s\"\n", path);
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
            if ((namelist[i]->d_type == DT_REG) ||
                (namelist[i]->d_type == DT_LNK))
            {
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

static int get_thumb_file(char *buf)
{
    int i = 0;
    int pos = 0;
    char ext[32] = { 0 };
    char name[MAX_PATH] = { 0 };
    int len = strlen(rom_file);

    strcpy(name, rom_file);

    for (i = len - 1; i > 0; i--) {
        if ((ext[0] == 0) && (name[i] == '.')) {
            name[i] = 0;
            strcpy(ext, &name[i + 1]);
        }
        else if (name[i] == '/') {
            strcpy(buf, main_path);
            strcat(buf, "/");
            strcat(buf, THUMB_PATH);
            strcat(buf, "/");
            strcat(buf, ext);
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
    char file[MAX_PATH] = { 0 };
    char buf[MAX_PATH] = { 0 };
    SDL_Surface *png = NULL;

    SDL_FillRect(screen, &screen->clip_rect, SDL_MapRGB(screen->format, 0, 0, 0));

    for (i = 0; i < MAX_FILE_LIST; i++) {
        SDL_Rect rt = { 3, 8 + (i * (FONT_FILE_SIZE + 4)), 20, 20 };
        SDL_BlitSurface(rom_icon, NULL, screen, &rt);

        sprintf(buf, "%s", basename(history[i]));
        draw_file(buf, i == cur_history, 54, 8 + (i * (FONT_FILE_SIZE + 4)));

        if (i == cur_history) {
            strcpy(rom_file, history[i]);

            memset(buf, 0, sizeof(buf));
            get_thumb_file(buf);
            png = IMG_Load(buf);
        }
    }

    if (png) {
        SDL_Rect rt = { 0 };
        int w = png->w;
        int h = png->h;
        float mul = 320.0 / w;

        rt.w = png->w * mul + 2;
        rt.h = png->h * mul + 2;
        rt.x = SCREEN_W - rt.w;
        rt.y = SCREEN_H - rt.h;
        SDL_FillRect(screen, &rt, SDL_MapRGB(screen->format, 255, 0, 0));

        SDL_Surface *t0 = SDL_CreateRGBSurface(SDL_SWSURFACE, png->w * mul, png->h * mul, 32, 0, 0, 0, 0);
        SDL_Surface *t1 = SDL_ConvertSurface(png, t0->format, 0);
        rt.w = t0->w;
        rt.h = t0->h;
        rt.x = SCREEN_W - t0->w - 1;
        rt.y = SCREEN_H - t0->h - 1;
        SDL_SoftStretch(t1, NULL, t0, NULL);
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
    char file[MAX_PATH] = { 0 };
    char buf[MAX_PATH] = { 0 };
    SDL_Surface *png = NULL;

    if (total_file > MAX_FILE_LIST) {
        s0 = cur_sel - 11;
        s1 = cur_sel + 11;
        if (s0 < 0) {
            s1 -= s0;
            s0 = 0;
        }
        if (s1 > total_file) {
            s0 -= (s1 - total_file);
            s1 = total_file;
        }
    }
    else {
        s0 = 0;
        s1 = total_file;
    }
    SDL_FillRect(screen, &screen->clip_rect, SDL_MapRGB(screen->format, 0, 0, 0));

    for (i = s0; i < s1; i++) {
        SDL_Rect rt = { 3, 8 + ((i - s0) * (FONT_FILE_SIZE + 4)), 20, 20 };
        int r = get_file_path(rom_folder, i, file, 0);

        if (r == DT_DIR) {
            strcat(file, "/");
            SDL_BlitSurface(dir_icon, NULL, screen, &rt);
        }
        else {
            SDL_BlitSurface(rom_icon, NULL, screen, &rt);
        }

        sprintf(buf, "%s", file);
        draw_file(buf, i == cur_sel, 54, 8 + ((i - s0) * (FONT_FILE_SIZE + 4)));
        if (i == cur_sel) {
            cur_sel_type = r;
            get_file_path(rom_folder, i, rom_file, 1);

            memset(buf, 0, sizeof(buf));
            get_thumb_file(buf);
            png = IMG_Load(buf);
        }
    }

    if (png) {
        SDL_Rect rt = { 0 };
        int w = png->w;
        int h = png->h;
        float mul = 320.0 / w;

        rt.w = png->w * mul + 2;
        rt.h = png->h * mul + 2;
        rt.x = SCREEN_W - rt.w;
        rt.y = SCREEN_H - rt.h;
        SDL_FillRect(screen, &rt, SDL_MapRGB(screen->format, 255, 0, 0));

        SDL_Surface *t0 = SDL_CreateRGBSurface(SDL_SWSURFACE, png->w * mul, png->h * mul, 32, 0, 0, 0, 0);
        SDL_Surface *t1 = SDL_ConvertSurface(png, t0->format, 0);
        rt.w = t0->w;
        rt.h = t0->h;
        rt.x = SCREEN_W - t0->w - 1;
        rt.y = SCREEN_H - t0->h - 1;
        SDL_SoftStretch(t1, NULL, t0, NULL);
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
    int delay_time = 30;
    int last_keysym = 0;
    int show_history = 0;
    int cur_sel_type = 0;
    char buf[MAX_PATH] = { 0 };
    char path[MAX_PATH] = { 0 };
    SDL_Event event = { 0 };

    SDL_ChangeShaderCode(NULL);
    screen = SDL_SetVideoMode(960, 540, 16, SDL_SWSURFACE);
    strcpy(rom_folder, "/sdcard/ROM/GBA");

    update = 1;
    total_file = get_file_cnt("/sdcard/ROM/GBA", 2);

    while (1) {
        if (SDL_PollEvent(&event)) {
            switch (event.type) {
            case SDL_KEYUP:
                last_keysym = 0;
                if ((show_history == 0) &&
                    (event.key.keysym.sym == MYKEY_DEL))
                {
                    sprintf(buf, "rm -rf \"%s\"", rom_file);
                    printf("cmd: \"%s\"\n", buf);
                    system(buf);

                    update = 1;
                    cur_sel = 0;
                    total_file = get_file_cnt(rom_folder, 2);
                    printf("total file count: %d\n", total_file);
                }
                break;
            case SDL_KEYDOWN:
                delay_time = 100;
                last_keysym = event.key.keysym.sym;
                break;
            }
        }

        if (last_keysym == MYKEY_UP) {
            if (show_history) {
                if (cur_history > 0) {
                    update = 1;
                    cur_history -= 1;
                }
            }
            else {
                if (cur_sel > 0) {
                    update = 1;
                    cur_sel -= 1;
                }
            }
        }
        else if (last_keysym == MYKEY_DOWN) {
            if (show_history) {
                if (cur_history < (MAX_FILE_LIST - 1)) {
                    update = 1;
                    cur_history += 1;
                }
            }
            else {
                if ((total_file > 0) && (cur_sel < (total_file - 1))) {
                    update = 1;
                    cur_sel += 1;
                }
            }
        }
        else if (last_keysym == MYKEY_L) {
            if (show_history) {
                update = 1;
                cur_history = 0;
            }
            else {
                update = 1;
                cur_sel -= MAX_FILE_LIST;
                if (cur_sel < 0) {
                    cur_sel = 0;
                }
            }
        }
        else if (last_keysym == MYKEY_R) {
            if (show_history) {
                update = 1;
                cur_history = MAX_FILE_LIST - 1;
            }
            else {
                update = 1;
                cur_sel += MAX_FILE_LIST;
                if (cur_sel >= total_file) {
                    cur_sel = total_file - 1;
                }
            }
        }
        else if (last_keysym == MYKEY_A) {
            if (show_history) {
                if (strlen(history[cur_history]) == 0) {
                    update = 1;
                    cur_history = 0;
                }
                else {
                    ret = 1;
                    strcpy(rom_file, history[cur_history]);
                    break;
                }
            }
            else {
                if (cur_sel_type != DT_DIR) {
                    int i = 0;
                    int found = 0;

                    for (i = 0; i < MAX_FILE_LIST; i++) {
                        if (!strcmp(rom_file, history[i])) {
                            found = 1;
                            break;
                        }
                    }

                    ret = 1;
                    if (found == 0) {
                        strcpy(history[last_history++], rom_file);
                        last_history %= MAX_FILE_LIST;
                    }
                    break;
                }
                else {
                    int i = 0;
                    int cnt = 2;
                    int len = strlen(rom_file);

                    if ((len >= 2) && 
                        (rom_file[len - 1] != '.') &&
                        (rom_file[len - 2] != '.'))
                    {
                        // next dir
                        update = 1;
                    }
                    else {
                        // previous dir
                        for(i = len - 1; i > 0; i--) {
                            if (rom_file[i] == '/') {
                                cnt -= 1;
                                if (cnt == 0) {
                                    update = 1;
                                    rom_file[i] = 0;
                                    break;
                                }
                            }
                        }
                    }

                    if (update) {
                        cur_sel = 0;
                        strcpy(rom_folder, rom_file);
                        total_file = get_file_cnt(rom_folder, 2);
                    }
                }
            }
        }
        else if (last_keysym == MYKEY_B) {
            if (show_history == 0) {
                int i = 0;
                int cnt = 2;
                int len = strlen(rom_file);

                for(i = len - 1; i > 0; i--) {
                    if (rom_file[i] == '/') {
                        cnt -= 1;
                        if (cnt == 0) {
                            update = 1;
                            rom_file[i] = 0;
                            break;
                        }
                    }
                }

                if (update) {
                    cur_sel = 0;
                    strcpy(rom_folder, rom_file);
                    total_file = get_file_cnt(rom_folder, 2);
                }
            }
        }
        else if (last_keysym == MYKEY_SELECT) {
            ret = -1;
            break;
        }
        else if (last_keysym == MYKEY_START) {
            show_history ^= 1;
            update = 1;
        }
        else if (last_keysym == MYKEY_EXIT) {
            quit(-1);
        }

        if (update) {
            update = 0;
            if (show_history) {
                draw_history_list();
            }
            else {
                cur_sel_type = draw_file_list(rom_folder, cur_sel);
            }
            SDL_Flip(screen);
        }

        SDL_Delay(delay_time);
        if (delay_time != 30) {
            delay_time = 30;
        }
    }

    SDL_ChangeShaderCode("LCD3X");
    screen = SDL_SetVideoMode(240, 160, 16, SDL_SWSURFACE);

    if (ret > 0) {
        strcpy(result, rom_file);
    }
    return ret;
}
