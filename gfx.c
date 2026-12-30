// SPDX-License-Identifier: GPL-2.0-or-later
//
// Graphics layer for mygba on xt897 (see gfx.h). The Wayland/EGL part is
// ported from the SDL 1.2 sfos video driver (src/video/sfos/xt897_video.c).

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <poll.h>
#include <errno.h>
#include <sched.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/resource.h>
#include <sys/syscall.h>

#include <wayland-client.h>
#include <wayland-egl.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>

#include <png.h>
#include <ft2build.h>
#include FT_FREETYPE_H

#include "gfx.h"

#define LCD_W       540
#define LCD_H       960
#define GL_BGRA     0x80E1

#define gfx_error(...) fprintf(stderr, "[gfx] " __VA_ARGS__)

typedef enum {
    FILTER_PIXEL = 0,
    FILTER_BLUR
} gfx_filter_t;

static struct {
    struct wl_shell *shell;
    struct wl_region *region;
    struct wl_display *display;
    struct wl_surface *surface;
    struct wl_registry *registry;
    struct wl_compositor *compositor;
    struct wl_shell_surface *shell_surface;

    struct {
        struct wl_egl_window *window;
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
    } info;

    struct {
        volatile int running;
        pthread_t id[2];
    } thread;

    pthread_mutex_t lock;
    pthread_cond_t frame_cond;
    pthread_cond_t done_cond;

    volatile int change_shader;
    char shader_name[32];
    volatile int disp_ready;
    volatile int draw_ready;

    int back;
    int ready;
    int front;
    int new_frame;
    unsigned int submit_seq;
    unsigned int done_seq;

    int aspect;
    int wait_vsync;
    gfx_filter_t filter;

    void *pixels[3];
    GLfloat vertices[20];

    gfx_surface_t screen;
} wl;

static FT_Library ft_lib = NULL;

struct gfx_font {
    FT_Face face;
};

static const EGLint surf_cfg[] = {
    EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
    EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
    EGL_RED_SIZE, 8,
    EGL_GREEN_SIZE, 8,
    EGL_BLUE_SIZE, 8,
    EGL_ALPHA_SIZE, 8,
    EGL_NONE
};

static const EGLint ctx_cfg[] = {
    EGL_CONTEXT_CLIENT_VERSION, 2,
    EGL_NONE
};

static GLfloat bg_vertices[] = {
    -1.0f,  1.0f, 0.0f, 0.0f, 0.0f,
    -1.0f, -1.0f, 0.0f, 0.0f, 1.0f,
     1.0f, -1.0f, 0.0f, 1.0f, 1.0f,
     1.0f,  1.0f, 0.0f, 1.0f, 0.0f
};

static const GLfloat fb_vertices[] = {
    -0.5f,  0.5f, 0.0f, 0.0f, 0.0f,
    -0.5f, -0.5f, 0.0f, 0.0f, 1.0f,
     0.5f, -0.5f, 0.0f, 1.0f, 1.0f,
     0.5f,  0.5f, 0.0f, 1.0f, 0.0f
};

static const GLushort indices[] = {
    0, 1, 2, 0, 2, 3
};

// the panel is portrait: rotate the picture by 90 degrees
static const char *vert_src =
    "attribute vec4 vert_tex_pos;\n"
    "attribute vec2 vert_tex_coord;\n"
    "varying vec2 frag_tex_coord;\n"
    "void main()\n"
    "{\n"
    "   gl_Position = vec4(vert_tex_pos.y, -vert_tex_pos.x, vert_tex_pos.z, vert_tex_pos.w);\n"
    "   frag_tex_coord = vert_tex_coord;\n"
    "}\n";

static const char *frag_src =
    "precision highp float;\n"
    "varying vec2 frag_tex_coord;\n"
    "uniform vec4 frag_screen;\n"
    "uniform sampler2D frag_tex_sampler;\n"
    "void main()\n"
    "{\n"
    "   vec3 tex = texture2D(frag_tex_sampler, frag_tex_coord).rgb;\n"
    "   gl_FragColor = vec4(tex, 1.0);\n"
    "}\n";

static const char *frag_lcd1x_src =
    "precision highp float;\n"
    "uniform vec4 frag_screen;\n"
    "varying vec2 frag_tex_coord;\n"
    "uniform sampler2D frag_tex_sampler;\n"
    "#define BRIGHTEN_SCANLINES 16.0\n"
    "#define BRIGHTEN_LCD 4.0\n"
    "#define PI 3.141592654\n"
    "const float NDS_SCREEN_HEIGHT = 240.0;\n"
    "const float INV_BRIGHTEN_SCANLINES_INC = 1.0 / (BRIGHTEN_SCANLINES + 1.0);\n"
    "const float INV_BRIGHTEN_LCD_INC = 1.0 / (BRIGHTEN_LCD + 1.0);\n"
    "void main()\n"
    "{\n"
    "   vec2 angle = 2.0 * PI * (((frag_tex_coord.xy * frag_screen.zw) * NDS_SCREEN_HEIGHT * frag_screen.y) - 0.25);\n"
    "   float yfactor = (BRIGHTEN_SCANLINES + sin(angle.y)) * INV_BRIGHTEN_SCANLINES_INC;\n"
    "   float xfactor = (BRIGHTEN_LCD + sin(angle.x)) * INV_BRIGHTEN_LCD_INC;\n"
    "   vec3 colour = texture2D(frag_tex_sampler, frag_tex_coord.xy).rgb;\n"
    "   colour.rgb = yfactor * xfactor * colour.rgb;\n"
    "   gl_FragColor = vec4(colour.rgb, 1.0);\n"
    "}";

static const char *frag_lcd3x_src =
    "precision highp float;\n"
    "uniform vec4 frag_screen;\n"
    "varying vec2 frag_tex_coord;\n"
    "uniform sampler2D frag_tex_sampler;\n"
    "#define PI 3.141592654\n"
    "#define brighten_scanlines 16.0\n"
    "#define brighten_lcd 4.0\n"
    "void main()\n"
    "{\n"
    "   vec3 res = texture2D(frag_tex_sampler, frag_tex_coord).xyz;\n"
    "   vec2 omega = PI * 2.0 * frag_screen.xy;\n"
    "   vec3 offsets = PI * vec3(0.5, 0.5 - (2.0 / 3.0), 0.5 - (4.0 / 3.0));\n"
    "   vec2 angle = frag_tex_coord * omega;\n"
    "   float yfactor = (brighten_scanlines + sin(angle.y)) / (brighten_scanlines + 1.0);\n"
    "   vec3 xfactors = (brighten_lcd + sin(angle.x + offsets)) / (brighten_lcd + 1.0);\n"
    "   vec3 color = yfactor * xfactors * res;\n"
    "   gl_FragColor = vec4(color.x, color.y, color.z, 1.0);\n"
    "}\n";

/* ------------------------------------------------------------------------ */
/* Wayland / EGL                                                            */
/* ------------------------------------------------------------------------ */

static void cb_handle(void *dat, struct wl_registry *reg, uint32_t id, const char *intf, uint32_t ver)
{
    if (strcmp(intf, "wl_compositor") == 0) {
        wl.compositor = wl_registry_bind(reg, id, &wl_compositor_interface, 1);
    }
    else if (strcmp(intf, "wl_shell") == 0) {
        wl.shell = wl_registry_bind(reg, id, &wl_shell_interface, 1);
    }
}

static void cb_remove(void *dat, struct wl_registry *reg, uint32_t id)
{
}

static const struct wl_registry_listener cb_global = {
    .global = cb_handle,
    .global_remove = cb_remove
};

static void cb_ping(void *dat, struct wl_shell_surface *shell_surf, uint32_t serial)
{
    wl_shell_surface_pong(shell_surf, serial);
}

static void cb_configure(void *dat, struct wl_shell_surface *shell_surf, uint32_t edges, int32_t w, int32_t h)
{
}

static void cb_popup_done(void *dat, struct wl_shell_surface *shell_surf)
{
}

static const struct wl_shell_surface_listener cb_shell_surf = {
    cb_ping,
    cb_configure,
    cb_popup_done
};

static void *disp_handler(void *arg)
{
    struct pollfd pfd = { 0 };

    wl.disp_ready = 1;
    while (wl.thread.running) {
        if (wl.draw_ready <= 0) {
            usleep(15000);
            continue;
        }

        while (wl_display_prepare_read(wl.display) != 0) {
            wl_display_dispatch_pending(wl.display);
        }
        wl_display_flush(wl.display);

        pfd.fd = wl_display_get_fd(wl.display);
        pfd.events = POLLIN;
        if (poll(&pfd, 1, 100) > 0) {
            wl_display_read_events(wl.display);
            wl_display_dispatch_pending(wl.display);
        }
        else {
            wl_display_cancel_read(wl.display);
        }
    }
    wl.disp_ready = 0;
    return NULL;
}

static int wl_init(void)
{
    wl.display = wl_display_connect(NULL);
    if (wl.display == NULL) {
        gfx_error("failed to connect to wayland (WAYLAND_DISPLAY, XDG_RUNTIME_DIR)\n");
        return -1;
    }

    wl.registry = wl_display_get_registry(wl.display);
    wl_registry_add_listener(wl.registry, &cb_global, NULL);
    wl_display_dispatch(wl.display);
    wl_display_roundtrip(wl.display);
    if ((wl.compositor == NULL) || (wl.shell == NULL)) {
        gfx_error("wl_compositor or wl_shell not available\n");
        return -1;
    }

    wl.surface = wl_compositor_create_surface(wl.compositor);
    wl.shell_surface = wl_shell_get_shell_surface(wl.shell, wl.surface);
    wl_shell_surface_set_toplevel(wl.shell_surface);
    wl_shell_surface_add_listener(wl.shell_surface, &cb_shell_surf, NULL);

    wl.region = wl_compositor_create_region(wl.compositor);
    wl_region_add(wl.region, 0, 0, LCD_W, LCD_H);
    wl_surface_set_opaque_region(wl.surface, wl.region);
    wl.egl.window = wl_egl_window_create(wl.surface, LCD_W, LCD_H);
    return 0;
}

static void wl_quit(void)
{
    if (wl.egl.window) {
        wl_egl_window_destroy(wl.egl.window);
    }
    if (wl.region) {
        wl_region_destroy(wl.region);
    }
    if (wl.shell_surface) {
        wl_shell_surface_destroy(wl.shell_surface);
    }
    if (wl.shell) {
        wl_shell_destroy(wl.shell);
    }
    if (wl.surface) {
        wl_surface_destroy(wl.surface);
    }
    if (wl.compositor) {
        wl_compositor_destroy(wl.compositor);
    }
    if (wl.registry) {
        wl_registry_destroy(wl.registry);
    }
    if (wl.display) {
        wl_display_disconnect(wl.display);
    }
}

static void shader_log(const char *type, GLuint sh)
{
    static int reported = 0;
    char log[512] = { 0 };

    if (reported++ >= 3) {
        return;
    }
    const char *ver = (const char *)glGetString(GL_VERSION);

    glGetShaderInfoLog(sh, sizeof(log) - 1, NULL, log);
    gfx_error("failed to compile %s shader (id %u, glError 0x%x, GL %s, EGL error 0x%x, tid %ld, ctx %p/%p): %s\n",
        type, sh, glGetError(), ver ? ver : "none", eglGetError(), (long)syscall(SYS_gettid),
        (void *)eglGetCurrentContext(), (void *)wl.egl.context, log);
}

static int load_shader(const char *name)
{
    GLint ok = 0;
    GLuint vs = 0;
    GLuint fs = 0;
    const char *fsrc = frag_src;

    if (name && !strcmp(name, "LCD1X")) {
        fsrc = frag_lcd1x_src;
    }
    else if (name && !strcmp(name, "LCD3X")) {
        fsrc = frag_lcd3x_src;
    }

    vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &vert_src, NULL);
    glCompileShader(vs);
    glGetShaderiv(vs, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        shader_log("vertex", vs);
        glDeleteShader(vs);
        return -1;
    }

    fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &fsrc, NULL);
    glCompileShader(fs);
    glGetShaderiv(fs, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        shader_log("fragment", fs);
        glDeleteShader(vs);
        glDeleteShader(fs);
        return -1;
    }

    glUseProgram(0);
    if (wl.egl.program) {
        glDeleteProgram(wl.egl.program);
    }

    wl.egl.program = glCreateProgram();
    glAttachShader(wl.egl.program, vs);
    glAttachShader(wl.egl.program, fs);
    glLinkProgram(wl.egl.program);
    glDeleteShader(vs);
    glDeleteShader(fs);

    glGetProgramiv(wl.egl.program, GL_LINK_STATUS, &ok);
    if (!ok) {
        gfx_error("failed to link shader program\n");
        glDeleteProgram(wl.egl.program);
        wl.egl.program = 0;
        return -1;
    }

    glUseProgram(wl.egl.program);
    wl.egl.pos = glGetAttribLocation(wl.egl.program, "vert_tex_pos");
    wl.egl.coord = glGetAttribLocation(wl.egl.program, "vert_tex_coord");
    wl.egl.screen = glGetUniformLocation(wl.egl.program, "frag_screen");
    wl.egl.sampler = glGetUniformLocation(wl.egl.program, "frag_tex_sampler");
    return 0;
}

static int egl_init(void)
{
    EGLint cnt = 0;
    EGLint major = 0;
    EGLint minor = 0;
    EGLConfig cfg = 0;
    GLint filter = (wl.filter == FILTER_PIXEL) ? GL_NEAREST : GL_LINEAR;

    wl.egl.display = eglGetDisplay((EGLNativeDisplayType)wl.display);
    if (!eglInitialize(wl.egl.display, &major, &minor)) {
        gfx_error("eglInitialize failed (EGL_PLATFORM=wayland ?)\n");
        return -1;
    }
    if (!eglChooseConfig(wl.egl.display, surf_cfg, &cfg, 1, &cnt) || (cnt < 1)) {
        gfx_error("eglChooseConfig failed (0x%x)\n", eglGetError());
        return -1;
    }
    wl.egl.surface = eglCreateWindowSurface(wl.egl.display, cfg, (EGLNativeWindowType)wl.egl.window, NULL);
    if (wl.egl.surface == EGL_NO_SURFACE) {
        gfx_error("eglCreateWindowSurface failed (0x%x)\n", eglGetError());
        return -1;
    }
    wl.egl.context = eglCreateContext(wl.egl.display, cfg, EGL_NO_CONTEXT, ctx_cfg);
    if (wl.egl.context == EGL_NO_CONTEXT) {
        gfx_error("eglCreateContext failed (0x%x)\n", eglGetError());
        return -1;
    }
    if (!eglMakeCurrent(wl.egl.display, wl.egl.surface, wl.egl.surface, wl.egl.context)) {
        gfx_error("eglMakeCurrent failed (0x%x)\n", eglGetError());
        return -1;
    }
    if (glGetString(GL_VERSION) == NULL) {
        gfx_error("GLES not ready yet: EGL %d.%d \"%s\", configs %d, current ctx %p\n",
            major, minor, eglQueryString(wl.egl.display, EGL_VENDOR), cnt, (void *)eglGetCurrentContext());
    }

    if (getenv("GFX_DEBUG")) {
        gfx_error("egl_init tid %ld ctx %p GL %s\n", (long)syscall(SYS_gettid), (void *)wl.egl.context, glGetString(GL_VERSION));
    }
    load_shader(wl.shader_name[0] ? wl.shader_name : NULL);

    glGenTextures(1, &wl.egl.tex);
    glBindTexture(GL_TEXTURE_2D, wl.egl.tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glViewport(0, 0, LCD_W, LCD_H);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glVertexAttribPointer(wl.egl.pos, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(GLfloat), bg_vertices);
    glVertexAttribPointer(wl.egl.coord, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(GLfloat), &bg_vertices[3]);
    glEnableVertexAttribArray(wl.egl.pos);
    glEnableVertexAttribArray(wl.egl.coord);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(wl.egl.sampler, 0);
    return 0;
}

static void egl_quit(void)
{
    glUseProgram(0);
    if (wl.egl.program) {
        glDeleteProgram(wl.egl.program);
        wl.egl.program = 0;
    }
    if (wl.egl.tex) {
        glDeleteTextures(1, &wl.egl.tex);
        wl.egl.tex = 0;
    }

    eglMakeCurrent(wl.egl.display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroySurface(wl.egl.display, wl.egl.surface);
    eglDestroyContext(wl.egl.display, wl.egl.context);
    eglTerminate(wl.egl.display);
}

// owns the EGL context: uploads the front buffer and swaps
static void *draw_handler(void *arg)
{
    int tex_w = 0;
    int tex_h = 0;
    GLenum tex_fmt = 0;
    GLenum tex_type = 0;
    char shader[sizeof(wl.shader_name)] = { 0 };
    GLfloat vert[20] = { 0 };

    if ((wl_init() < 0) || (egl_init() < 0)) {
        wl.thread.running = 0;
        wl.draw_ready = -1;
        return NULL;
    }
    eglSwapInterval(wl.egl.display, 1);
    wl.draw_ready = 1;

    while (1) {
        int idx = -1;
        int shader_changed = 0;
        int w = 0, h = 0, bpp = 0;
        unsigned int seq = 0;

        pthread_mutex_lock(&wl.lock);
        while (wl.thread.running && !wl.change_shader && !(wl.new_frame && wl.disp_ready)) {
            pthread_cond_wait(&wl.frame_cond, &wl.lock);
        }
        if (!wl.thread.running) {
            pthread_mutex_unlock(&wl.lock);
            break;
        }

        if (wl.change_shader) {
            wl.change_shader = 0;
            shader_changed = 1;
            memcpy(shader, wl.shader_name, sizeof(shader));
        }

        if (wl.new_frame && wl.disp_ready) {
            int t = wl.front;

            wl.front = wl.ready;
            wl.ready = t;
            wl.new_frame = 0;

            idx = wl.front;
            seq = wl.submit_seq;
            w = wl.info.w;
            h = wl.info.h;
            bpp = wl.info.bpp;
            memcpy(vert, wl.vertices, sizeof(vert));
        }
        pthread_mutex_unlock(&wl.lock);

        if (!wl.egl.program) {
            shader_changed = 1;     // the first load failed: retry
            pthread_mutex_lock(&wl.lock);
            memcpy(shader, wl.shader_name, sizeof(shader));
            pthread_mutex_unlock(&wl.lock);
        }

        if (shader_changed) {
            load_shader(shader[0] ? shader : NULL);
            glEnableVertexAttribArray(wl.egl.pos);
            glEnableVertexAttribArray(wl.egl.coord);
            glUniform1i(wl.egl.sampler, 0);
        }

        if (getenv("GFX_DEBUG")) {
            static unsigned int frames = 0;
            static int lost = 0;

            frames++;
            if (!lost && (glGetString(GL_VERSION) == NULL)) {
                lost = 1;
                gfx_error("GL context lost at draw %u (tid %ld)\n", frames, (long)syscall(SYS_gettid));
            }
            if ((frames % 300) == 0) {
                gfx_error("draw %u, GL %s\n", frames, glGetString(GL_VERSION) ? "ok" : "none");
            }
        }

        if (idx < 0) {
            continue;
        }

        if ((w > 0) && (h > 0) && (bpp > 0)) {
            const GLenum fmt = (bpp == 16) ? GL_RGB : GL_RGBA;
            const GLenum type = (bpp == 16) ? GL_UNSIGNED_SHORT_5_6_5 : GL_UNSIGNED_BYTE;

            glUniform4f(wl.egl.screen, w, h, 1.0 / w, 1.0 / h);
            glVertexAttribPointer(wl.egl.pos, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(GLfloat), vert);
            glVertexAttribPointer(wl.egl.coord, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(GLfloat), &vert[3]);

            if ((w != tex_w) || (h != tex_h) || (fmt != tex_fmt) || (type != tex_type)) {
                glTexImage2D(GL_TEXTURE_2D, 0, fmt, w, h, 0, fmt, type, NULL);
                tex_w = w;
                tex_h = h;
                tex_fmt = fmt;
                tex_type = type;
            }
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, fmt, type, wl.pixels[idx]);
            glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, indices);
        }

        pthread_mutex_lock(&wl.lock);
        wl.done_seq = seq;
        pthread_cond_broadcast(&wl.done_cond);
        pthread_mutex_unlock(&wl.lock);

        eglSwapBuffers(wl.egl.display, wl.egl.surface);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);
    }

    while (wl.disp_ready) {
        usleep(1000);
    }

    egl_quit();
    wl_quit();
    wl.draw_ready = 0;
    return NULL;
}

static void raise_priority(void)
{
    const char *var = getenv("SFOS_PRIORITY");
    pid_t tid = (pid_t)syscall(SYS_gettid);
    int want = -10;
    struct rlimit rl;

    if (var && (!strcmp(var, "0") || !strcmp(var, "off"))) {
        return;
    }

    if (var && !strcmp(var, "fifo")) {
        if ((getrlimit(RLIMIT_RTPRIO, &rl) == 0) && (rl.rlim_cur > 0)) {
            struct sched_param sp = { 0 };

            sp.sched_priority = (rl.rlim_cur < 5) ? (int)rl.rlim_cur : 5;
            if (sched_setscheduler(0, SCHED_FIFO, &sp) == 0) {
                return;
            }
        }
    }
    else if (var && var[0]) {
        want = atoi(var);
        if ((want < -20) || (want > 0)) {
            want = -10;
        }
    }

    if (getrlimit(RLIMIT_NICE, &rl) == 0) {
        long lim = ((rl.rlim_cur == RLIM_INFINITY) || (rl.rlim_cur > 40)) ? 40 : (long)rl.rlim_cur;

        if (want < (20 - (int)lim)) {
            want = 20 - (int)lim;
        }
    }
    setpriority(PRIO_PROCESS, tid, want);
}

int gfx_init(void)
{
    const char *var = NULL;
    int i = 0;

    memset(&wl, 0, sizeof(wl));
    raise_priority();

    var = getenv("SFOS_BLUR");
    wl.filter = (var && !strcmp(var, "1")) ? FILTER_BLUR : FILTER_PIXEL;
    var = getenv("SFOS_STRETCH");
    wl.aspect = (var && !strcmp(var, "1")) ? 1 : 0;
    var = getenv("SFOS_VSYNC");
    wl.wait_vsync = (var && !strcmp(var, "0")) ? 0 : 1;

    pthread_mutex_init(&wl.lock, NULL);
    pthread_cond_init(&wl.frame_cond, NULL);
    pthread_cond_init(&wl.done_cond, NULL);

    for (i = 0; i < 3; i++) {
        wl.pixels[i] = calloc(1, LCD_W * LCD_H * 4);
        if (wl.pixels[i] == NULL) {
            gfx_error("out of memory\n");
            return -1;
        }
    }
    wl.back = 0;
    wl.ready = 1;
    wl.front = 2;
    memcpy(wl.vertices, fb_vertices, sizeof(wl.vertices));

    if (FT_Init_FreeType(&ft_lib)) {
        gfx_error("failed to init freetype\n");
        ft_lib = NULL;
    }

    wl.thread.running = 1;
    pthread_create(&wl.thread.id[0], NULL, disp_handler, NULL);
    pthread_create(&wl.thread.id[1], NULL, draw_handler, NULL);
    while ((wl.draw_ready == 0) || ((wl.draw_ready > 0) && (wl.disp_ready == 0))) {
        usleep(15000);
    }
    if (wl.draw_ready < 0) {
        gfx_quit();
        return -1;
    }
    return 0;
}

void gfx_quit(void)
{
    int i = 0;

    if (wl.thread.id[0] || wl.thread.id[1]) {
        pthread_mutex_lock(&wl.lock);
        wl.thread.running = 0;
        pthread_cond_broadcast(&wl.frame_cond);
        pthread_cond_broadcast(&wl.done_cond);
        pthread_mutex_unlock(&wl.lock);

        pthread_join(wl.thread.id[0], NULL);
        pthread_join(wl.thread.id[1], NULL);
        wl.thread.id[0] = 0;
        wl.thread.id[1] = 0;
    }

    for (i = 0; i < 3; i++) {
        free(wl.pixels[i]);
        wl.pixels[i] = NULL;
    }

    if (ft_lib) {
        FT_Done_FreeType(ft_lib);
        ft_lib = NULL;
    }
}

gfx_surface_t *gfx_set_mode(int w, int h)
{
    float c0 = 0, c1 = 0, scale = 0, x0 = 0, y0 = 0;

    if ((w <= 0) || (h <= 0) || (w > LCD_H) || (h > LCD_W)) {
        gfx_error("invalid mode %dx%d\n", w, h);
        return NULL;
    }

    pthread_mutex_lock(&wl.lock);
    wl.info.w = w;
    wl.info.h = h;
    wl.info.bpp = 16;

    c0 = (float)LCD_H / w;
    c1 = (float)LCD_W / h;
    scale = (c0 > c1) ? c1 : c0;
    if (wl.aspect == 0) {
        scale = (int)scale;
    }
    if (scale <= 0) {
        scale = 1;
    }
    y0 = (float)(h * scale) / LCD_W;
    x0 = (float)(w * scale) / LCD_H;

    memcpy(wl.vertices, fb_vertices, sizeof(wl.vertices));
    wl.vertices[0] = -x0;
    wl.vertices[1] = y0;
    wl.vertices[5] = -x0;
    wl.vertices[6] = -y0;
    wl.vertices[10] = x0;
    wl.vertices[11] = -y0;
    wl.vertices[15] = x0;
    wl.vertices[16] = y0;
    wl.new_frame = 0;

    wl.screen.w = w;
    wl.screen.h = h;
    wl.screen.bpp = 16;
    wl.screen.pitch = w * 2;
    wl.screen.pixels = wl.pixels[wl.back];
    wl.screen.has_alpha = 0;
    wl.screen.alpha = 255;
    wl.screen.own_pixels = 0;
    memset(wl.screen.pixels, 0, wl.screen.pitch * h);
    pthread_mutex_unlock(&wl.lock);

    return &wl.screen;
}

// submit the back buffer; the new back buffer starts as a copy of it
void gfx_flip(gfx_surface_t *screen)
{
    int prev = -1;

    pthread_mutex_lock(&wl.lock);
    if (wl.thread.running && wl.disp_ready && (wl.draw_ready > 0) && wl.info.w) {
        unsigned int seq = 0;

        prev = wl.back;
        wl.back = wl.ready;
        wl.ready = prev;
        wl.new_frame = 1;
        seq = ++wl.submit_seq;
        screen->pixels = wl.pixels[wl.back];
        pthread_cond_signal(&wl.frame_cond);

        if (wl.wait_vsync) {
            while (wl.thread.running && ((int)(wl.done_seq - seq) < 0)) {
                pthread_cond_wait(&wl.done_cond, &wl.lock);
            }
        }
    }
    pthread_mutex_unlock(&wl.lock);

    if (prev >= 0) {
        memcpy(screen->pixels, wl.pixels[prev], screen->pitch * screen->h);
    }
}

int gfx_set_shader(const char *name)
{
    int r = -1;

    pthread_mutex_lock(&wl.lock);
    if (name == NULL) {
        if (wl.shader_name[0]) {
            r = 0;
            wl.shader_name[0] = 0;
            wl.change_shader = 1;
        }
    }
    else if (strcmp(name, wl.shader_name)) {
        r = 0;
        snprintf(wl.shader_name, sizeof(wl.shader_name), "%s", name);
        wl.change_shader = 1;
    }
    if (r == 0) {
        pthread_cond_signal(&wl.frame_cond);
    }
    pthread_mutex_unlock(&wl.lock);
    return r;
}

/* ------------------------------------------------------------------------ */
/* Software surfaces                                                        */
/* ------------------------------------------------------------------------ */

gfx_surface_t *gfx_create_surface(int w, int h, int bpp)
{
    gfx_surface_t *s = NULL;

    if ((w <= 0) || (h <= 0) || ((bpp != 16) && (bpp != 32))) {
        return NULL;
    }

    s = calloc(1, sizeof(*s));
    if (s == NULL) {
        return NULL;
    }
    s->w = w;
    s->h = h;
    s->bpp = bpp;
    s->pitch = w * (bpp / 8);
    s->alpha = 255;
    s->has_alpha = 0;
    s->own_pixels = 1;
    s->pixels = calloc(1, s->pitch * h);
    if (s->pixels == NULL) {
        free(s);
        return NULL;
    }
    return s;
}

void gfx_free_surface(gfx_surface_t *s)
{
    if (s) {
        if (s->own_pixels) {
            free(s->pixels);
        }
        free(s);
    }
}

uint32_t gfx_map_rgb(const gfx_surface_t *s, uint8_t r, uint8_t g, uint8_t b)
{
    if (s && (s->bpp == 32)) {
        return r | (g << 8) | (b << 16) | (0xffu << 24);
    }
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
}

// clip a rectangle of size w x h at (x, y) against 0..max_w x 0..max_h
static int clip(int *x, int *y, int *w, int *h, int *sx, int *sy, int max_w, int max_h)
{
    if (*x < 0) {
        *w += *x;
        *sx -= *x;
        *x = 0;
    }
    if (*y < 0) {
        *h += *y;
        *sy -= *y;
        *y = 0;
    }
    if (*x + *w > max_w) {
        *w = max_w - *x;
    }
    if (*y + *h > max_h) {
        *h = max_h - *y;
    }
    return (*w > 0) && (*h > 0);
}

void gfx_fill_rect(gfx_surface_t *dst, const gfx_rect_t *rt, uint32_t color)
{
    int x = 0, y = 0, w = dst->w, h = dst->h, sx = 0, sy = 0;
    int i = 0, j = 0;

    if (rt) {
        x = rt->x;
        y = rt->y;
        w = rt->w;
        h = rt->h;
    }
    if (!clip(&x, &y, &w, &h, &sx, &sy, dst->w, dst->h)) {
        return;
    }

    for (j = y; j < y + h; j++) {
        uint8_t *line = (uint8_t *)dst->pixels + j * dst->pitch;

        if (dst->bpp == 16) {
            uint16_t *p = (uint16_t *)line + x;

            for (i = 0; i < w; i++) {
                p[i] = (uint16_t)color;
            }
        }
        else {
            uint32_t *p = (uint32_t *)line + x;

            for (i = 0; i < w; i++) {
                p[i] = color;
            }
        }
    }
}

static inline void rgb565_to_888(uint16_t c, int *r, int *g, int *b)
{
    *r = ((c >> 11) & 0x1f) << 3;
    *g = ((c >> 5) & 0x3f) << 2;
    *b = (c & 0x1f) << 3;
    *r |= *r >> 5;
    *g |= *g >> 6;
    *b |= *b >> 5;
}

// only srt's size and drt's position are used, like SDL_BlitSurface
void gfx_blit(const gfx_surface_t *src, const gfx_rect_t *srt, gfx_surface_t *dst, const gfx_rect_t *drt)
{
    int sx = 0, sy = 0, w = 0, h = 0, x = 0, y = 0;
    int i = 0, j = 0;

    if (!src || !dst) {
        return;
    }
    w = src->w;
    h = src->h;
    if (srt) {
        sx = srt->x;
        sy = srt->y;
        w = srt->w;
        h = srt->h;
    }
    if (drt) {
        x = drt->x;
        y = drt->y;
    }
    if ((sx + w) > src->w) {
        w = src->w - sx;
    }
    if ((sy + h) > src->h) {
        h = src->h - sy;
    }
    if (!clip(&x, &y, &w, &h, &sx, &sy, dst->w, dst->h)) {
        return;
    }

    for (j = 0; j < h; j++) {
        const uint8_t *sl = (const uint8_t *)src->pixels + (sy + j) * src->pitch;
        uint8_t *dl = (uint8_t *)dst->pixels + (y + j) * dst->pitch;

        if ((src->bpp == 16) && (dst->bpp == 16)) {
            memcpy((uint16_t *)dl + x, (const uint16_t *)sl + sx, w * 2);
        }
        else if ((src->bpp == 16) && (dst->bpp == 32)) {
            const uint16_t *s = (const uint16_t *)sl + sx;
            uint8_t *d = dl + x * 4;

            for (i = 0; i < w; i++, d += 4) {
                int r, g, b;

                rgb565_to_888(s[i], &r, &g, &b);
                d[0] = r;
                d[1] = g;
                d[2] = b;
                d[3] = 255;
            }
        }
        else if ((src->bpp == 32) && (dst->bpp == 16)) {
            const uint8_t *s = sl + sx * 4;
            uint16_t *d = (uint16_t *)dl + x;

            for (i = 0; i < w; i++, s += 4) {
                int a = src->has_alpha ? (s[3] * src->alpha) / 255 : src->alpha;
                int r, g, b;

                if (a == 0) {
                    continue;
                }
                if (a == 255) {
                    d[i] = ((s[0] >> 3) << 11) | ((s[1] >> 2) << 5) | (s[2] >> 3);
                    continue;
                }
                rgb565_to_888(d[i], &r, &g, &b);
                r += ((s[0] - r) * a) / 255;
                g += ((s[1] - g) * a) / 255;
                b += ((s[2] - b) * a) / 255;
                d[i] = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
            }
        }
        else {
            const uint8_t *s = sl + sx * 4;
            uint8_t *d = dl + x * 4;

            for (i = 0; i < w; i++, s += 4, d += 4) {
                int a = src->has_alpha ? (s[3] * src->alpha) / 255 : src->alpha;

                d[0] += ((s[0] - d[0]) * a) / 255;
                d[1] += ((s[1] - d[1]) * a) / 255;
                d[2] += ((s[2] - d[2]) * a) / 255;
                d[3] = 255;
            }
        }
    }
}

// nearest-neighbour scale of the whole src into the whole dst (same bpp)
void gfx_stretch(const gfx_surface_t *src, gfx_surface_t *dst)
{
    int x = 0, y = 0;
    int bytes = src->bpp / 8;

    if (src->bpp != dst->bpp) {
        return;
    }

    for (y = 0; y < dst->h; y++) {
        const uint8_t *sl = (const uint8_t *)src->pixels + ((y * src->h) / dst->h) * src->pitch;
        uint8_t *dl = (uint8_t *)dst->pixels + y * dst->pitch;

        for (x = 0; x < dst->w; x++) {
            memcpy(dl + x * bytes, sl + ((x * src->w) / dst->w) * bytes, bytes);
        }
    }
}

gfx_surface_t *gfx_load_png(const char *path)
{
    png_image img;
    gfx_surface_t *s = NULL;

    memset(&img, 0, sizeof(img));
    img.version = PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_file(&img, path)) {
        return NULL;
    }

    img.format = PNG_FORMAT_RGBA;
    s = gfx_create_surface(img.width, img.height, 32);
    if (s == NULL) {
        png_image_free(&img);
        return NULL;
    }
    if (!png_image_finish_read(&img, NULL, s->pixels, s->pitch, NULL)) {
        gfx_error("failed to read %s (%s)\n", path, img.message);
        gfx_free_surface(s);
        return NULL;
    }
    s->has_alpha = 1;
    return s;
}

/* ------------------------------------------------------------------------ */
/* Text                                                                     */
/* ------------------------------------------------------------------------ */

gfx_font_t *gfx_open_font(const char *path, int size)
{
    gfx_font_t *f = NULL;

    if (ft_lib == NULL) {
        return NULL;
    }

    f = calloc(1, sizeof(*f));
    if (f == NULL) {
        return NULL;
    }
    if (FT_New_Face(ft_lib, path, 0, &f->face)) {
        gfx_error("failed to open font %s\n", path);
        free(f);
        return NULL;
    }
    FT_Set_Char_Size(f->face, 0, size * 64, 0, 0);
    return f;
}

void gfx_close_font(gfx_font_t *font)
{
    if (font) {
        FT_Done_Face(font->face);
        free(font);
    }
}

static uint32_t utf8_next(const char **p)
{
    const uint8_t *s = (const uint8_t *)*p;
    uint32_t c = s[0];
    int n = 0;

    if (c < 0x80) {
        n = 0;
    }
    else if ((c & 0xe0) == 0xc0) {
        c &= 0x1f;
        n = 1;
    }
    else if ((c & 0xf0) == 0xe0) {
        c &= 0x0f;
        n = 2;
    }
    else if ((c & 0xf8) == 0xf0) {
        c &= 0x07;
        n = 3;
    }
    else {
        *p += 1;
        return '?';
    }

    s++;
    while (n--) {
        if ((*s & 0xc0) != 0x80) {
            *p = (const char *)s;
            return '?';
        }
        c = (c << 6) | (*s++ & 0x3f);
    }
    *p = (const char *)s;
    return c;
}

// width and height (ascent - descent) of a line of text
int gfx_text_size(gfx_font_t *font, const char *utf8, int *w, int *h)
{
    const char *p = utf8;
    int pen = 0;
    int right = 0;

    if (!font || !utf8) {
        return -1;
    }

    while (*p) {
        uint32_t c = utf8_next(&p);

        if (FT_Load_Char(font->face, c, FT_LOAD_DEFAULT)) {
            continue;
        }
        if ((pen + (font->face->glyph->metrics.horiBearingX >> 6) + (int)(font->face->glyph->metrics.width >> 6)) > right) {
            right = pen + (font->face->glyph->metrics.horiBearingX >> 6) + (font->face->glyph->metrics.width >> 6);
        }
        pen += font->face->glyph->advance.x >> 6;
    }

    if (w) {
        *w = (pen > right) ? pen : right;
    }
    if (h) {
        *h = (font->face->size->metrics.ascender - font->face->size->metrics.descender) >> 6;
    }
    return 0;
}

// anti-aliased text on a transparent 32bpp surface
gfx_surface_t *gfx_render_text(gfx_font_t *font, const char *utf8, uint8_t r, uint8_t g, uint8_t b)
{
    int w = 0, h = 0, pen = 0;
    int ascent = 0;
    const char *p = utf8;
    gfx_surface_t *s = NULL;

    if (gfx_text_size(font, utf8, &w, &h) < 0 || (w <= 0) || (h <= 0)) {
        return NULL;
    }

    s = gfx_create_surface(w, h, 32);
    if (s == NULL) {
        return NULL;
    }
    s->has_alpha = 1;
    ascent = font->face->size->metrics.ascender >> 6;

    while (*p) {
        uint32_t c = utf8_next(&p);
        FT_GlyphSlot gl = NULL;
        int gx = 0, gy = 0;

        if (FT_Load_Char(font->face, c, FT_LOAD_RENDER)) {
            continue;
        }
        gl = font->face->glyph;

        for (gy = 0; gy < (int)gl->bitmap.rows; gy++) {
            int y = ascent - gl->bitmap_top + gy;

            if ((y < 0) || (y >= h)) {
                continue;
            }
            for (gx = 0; gx < (int)gl->bitmap.width; gx++) {
                int x = pen + gl->bitmap_left + gx;
                uint8_t a = 0;
                uint8_t *d = NULL;

                if ((x < 0) || (x >= w)) {
                    continue;
                }
                if (gl->bitmap.pixel_mode == FT_PIXEL_MODE_MONO) {
                    a = (gl->bitmap.buffer[gy * gl->bitmap.pitch + (gx >> 3)] & (0x80 >> (gx & 7))) ? 255 : 0;
                }
                else {
                    a = gl->bitmap.buffer[gy * gl->bitmap.pitch + gx];
                }

                d = (uint8_t *)s->pixels + y * s->pitch + x * 4;
                if (a > d[3]) {
                    d[0] = r;
                    d[1] = g;
                    d[2] = b;
                    d[3] = a;
                }
            }
        }
        pen += gl->advance.x >> 6;
    }
    return s;
}
