#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include <pthread.h>
#include <errno.h>
#include <syscall.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <sys/eventfd.h>
#include <linux/input.h>
#include <SDL/SDL.h>
  
#include "../common.h"
#include "xt897.h"

u32 gamepad_config_map[PLAT_BUTTON_COUNT] = {
    BUTTON_ID_UP,          // Up
    BUTTON_ID_LEFT,        // Left
    BUTTON_ID_DOWN,        // Down
    BUTTON_ID_RIGHT,       // Right
    BUTTON_ID_START,       // Start
    BUTTON_ID_SELECT,      // Select
    BUTTON_ID_L,           // Ltrigger
    BUTTON_ID_R,           // Rtrigger
    BUTTON_ID_A,           // A
    BUTTON_ID_B,           // B
    BUTTON_ID_B,           // X
    BUTTON_ID_A,           // Y
    BUTTON_ID_SAVESTATE,   // 1
    BUTTON_ID_LOADSTATE,   // 2
    BUTTON_ID_FASTFORWARD, // 3
    BUTTON_ID_NONE,        // 4
    BUTTON_ID_MENU         // Space
};

static SDL_Surface *screen = NULL;
  
void gpsp_plat_init(void)
{
    SDL_Init(SDL_INIT_VIDEO);
}

void gpsp_plat_quit(void)
{
}

void* fb_flip_screen(void)
{
    SDL_Flip(screen);
    return screen->pixels;
}

void fb_wait_vsync(void)
{
}

void fb_set_mode(int w, int h, int buffers, int scale, int filter, int filter2)
{
    screen = SDL_SetVideoMode(w, h, 16, SDL_SWSURFACE | SDL_DOUBLEBUF);
}
