#ifndef __XT897_H__
#define __XT897_H__

#include <wayland-client.h>
#include <wayland-egl.h>

#include <EGL/egl.h>
#include <GLES2/gl2.h>

#ifndef GL_BGRA
#define GL_BGRA 0x80E1
#endif

#define LCD_W    540
#define LCD_H    960
#define DEV_PATH "/dev/input/event1"

#define PLAT_BUTTON_COUNT 17
#define PLAT_MENU_BUTTON -1 // have one hardcoded

typedef enum filter_type{
    FILTER_PIXEL = 0,
    FILTER_BLUR
} filter_type;

typedef struct {
    struct wl_shell *shell;
    struct wl_region *region;
    struct wl_display *display;
    struct wl_surface *surface;
    struct wl_registry *registry;
    struct wl_egl_window *window;
    struct wl_compositor *compositor;
    struct wl_shell_surface *shell_surface;

    struct {
        EGLConfig config;
        EGLContext context;
        EGLDisplay display;
        EGLSurface surface;

        GLuint tex;
        GLuint program;

        GLint pos;
        GLint coord;
        GLint screen;
        GLint sampler;
    } egl;
    
    struct {
        int w;
        int h;
        int bpp;
        int size;
    } info;

    struct {
        int running;
        pthread_t id[3];
    } thread;

    int disp_ready;
    int draw_ready;

    int flip;
    int swap_color;
    void* pixels[2];

    filter_type filter;
} wayland;

extern u32 button_plat_mask_to_config[PLAT_BUTTON_COUNT];

void gpsp_plat_init(void);
void gpsp_plat_quit(void);
void* fb_flip_screen(void);
void fb_set_mode(int w, int h, int buffers, int scale, int filter, int filter2);
void fb_wait_vsync(void);


#endif

