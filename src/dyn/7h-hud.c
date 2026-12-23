/*
 * 7h-hud - Method A Translucent EFL HUD Pill & Click-Through Live Overlays (7Hack v1.0.0)
 * Dynamically linked against camera-native glibc 2.13 + EFL 1.7.99 via toolchain/crt0-dyn.S.
 * Hard-float VFP (d0..d7 ABI). Single process, zero pthreads.
 *
 * Usage:
 *   7h-hud [--menu-cmd "/opt/usr/7hack/scripts/TOUCH_SWIPE.sh"]
 *          [--scope none|waveform|parade|falsecolor|zebra|peaking|histogram|lut:<name|path>|ghost:<full|edge-r|edge-l|edge-b>]
 *          [--guide none|239|185|916|11|thirds|xpan|219]
 *          [--no-pill]
 *   7h-hud --test-render <waveform|parade|falsecolor|zebra|peaking|lut:<name>|ghost:<mode>|guide:<g>> <out.ppm>
 *   7h-hud --probe   (checks EFL elm_init linkage & display state safely)
 */
#define _GNU_SOURCE
#include "nx7.h"
#include "nx7_lv.h"
#include "nx7_pano.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

/* Hand-declared EFL 1.7.99 C symbols present in NX1 rootfs (build/sysroot/usr/lib/) */
typedef void Evas;
typedef void Evas_Object;
typedef void Ecore_Timer;
typedef unsigned char Eina_Bool;
typedef unsigned int Ecore_X_Window;
#define EINA_FALSE 0
#define EINA_TRUE  1
#define ELM_WIN_NOTIFICATION 11
#define EVAS_COLORSPACE_ARGB8888 0

int          elm_init(int argc, char **argv);
void         elm_run(void);
void         elm_exit(void);
int          elm_shutdown(void);
Evas_Object *elm_win_add(Evas_Object *parent, const char *name, int type);
void         elm_win_alpha_set(Evas_Object *obj, Eina_Bool alpha);
void         elm_win_borderless_set(Evas_Object *obj, Eina_Bool borderless);
void         elm_win_prop_focus_skip_set(Evas_Object *obj, Eina_Bool skip);
void         elm_win_layer_set(Evas_Object *obj, int layer);
void         elm_win_resize_object_add(Evas_Object *obj, Evas_Object *subobj);
Ecore_X_Window elm_win_xwindow_get(const Evas_Object *obj);
void         ecore_x_window_shape_input_rectangle_set(Ecore_X_Window win, int x, int y, int w, int h);
Evas_Object *elm_box_add(Evas_Object *parent);
Evas_Object *elm_button_add(Evas_Object *parent);
Eina_Bool    elm_object_style_set(Evas_Object *obj, const char *style);
void         elm_object_part_text_set(Evas_Object *obj, const char *part, const char *text);

Evas        *evas_object_evas_get(const Evas_Object *obj);
Evas_Object *evas_object_rectangle_add(Evas *e);
Evas_Object *evas_object_line_add(Evas *e);
void         evas_object_line_xy_set(Evas_Object *obj, int x1, int y1, int x2, int y2);
Evas_Object *evas_object_image_add(Evas *e);
void         evas_object_image_colorspace_set(Evas_Object *obj, int cspace);
void         evas_object_image_size_set(Evas_Object *obj, int w, int h);
void         evas_object_image_fill_set(Evas_Object *obj, int x, int y, int w, int h);
void         evas_object_image_alpha_set(Evas_Object *obj, Eina_Bool has_alpha);
void         evas_object_image_data_set(Evas_Object *obj, void *data);
void         evas_object_image_data_update_add(Evas_Object *obj, int x, int y, int w, int h);
void         evas_object_color_set(Evas_Object *obj, int r, int g, int b, int a);
void         evas_object_move(Evas_Object *obj, int x, int y);
void         evas_object_resize(Evas_Object *obj, int w, int h);
void         evas_object_size_hint_min_set(Evas_Object *obj, int w, int h);
void         evas_object_show(Evas_Object *obj);
void         evas_object_hide(Evas_Object *obj);
void         evas_object_pass_events_set(Evas_Object *obj, Eina_Bool pass);
void         evas_object_smart_callback_add(Evas_Object *obj, const char *event,
                                            void (*func)(void *data, Evas_Object *obj, void *ev), const void *data);

Ecore_Timer *ecore_timer_add(double in, Eina_Bool (*func)(void *data), const void *data);

static struct {
    int show_pill;
    char menu_cmd[256];
    char scope_str[128];
    char guide_str[32];
    int has_scope;
    int is_ghost;
    int ghost_mode;   /* 1=full, 2=edge-r, 3=edge-l, 4=edge-b */
    int ghost_alpha;  /* 0..255 */
    nx7_scope_mode_t scope_mode;
    int scope_param;
    nx7_lut3d_t lut;
    int scope_x, scope_y, scope_w, scope_h;
    uint32_t *scope_buf;
    Evas_Object *pill_win;
    Evas_Object *ovl_win;
    Evas_Object *scope_img;
    Evas_Object *pano_lines[4];
    int pano_w, pano_h, pano_portrait;
    long press_ms;
    long sleep_delta_ms;
} HUD;

#ifndef CLOCK_BOOTTIME
#define CLOCK_BOOTTIME 7
#endif

static long boottime_delta_ms(void)
{
    struct timespec bt, mt;
    if (syscall(SYS_clock_gettime, CLOCK_BOOTTIME, &bt) != 0 || syscall(SYS_clock_gettime, CLOCK_MONOTONIC, &mt) != 0)
        return 0;
    return (bt.tv_sec - mt.tv_sec) * 1000L + (bt.tv_nsec - mt.tv_nsec) / 1000000L;
}

static long now_ms(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec * 1000L + tv.tv_usec / 1000L;
}

static int monitor_is_lcd(void)
{
    char out[128] = "";
    if (nx7_st_read("cap capdtm getusr MONITOROUT", out, sizeof out) > 0) {
        if (strstr(out, "LCD") != NULL) return 1;
        return 0;
    }
    return 0; /* A failed query must not open or retain a window. */
}

static int parse_ghost_spec(const char *s, int *gmode, int *galpha)
{
    if (!s || strncmp(s, "ghost", 5) != 0) return 0;
    const char *sub = (s[5] == ':') ? s + 6 : "full";
    int def_pct = 38;
    int mode = 1;
    if (!strncmp(sub, "full", 4))        { mode = 1; def_pct = 38; sub += 4; }
    else if (!strncmp(sub, "edge-r", 6)) { mode = 2; def_pct = 45; sub += 6; }
    else if (!strncmp(sub, "edge-l", 6)) { mode = 3; def_pct = 45; sub += 6; }
    else if (!strncmp(sub, "edge-b", 6)) { mode = 4; def_pct = 45; sub += 6; }
    else return -1;

    int pct = def_pct;
    if (*sub == ':') {
        pct = atoi(sub + 1);
        if (pct < 15) pct = 15;
        if (pct > 75) pct = 75;
    } else if (*sub != '\0') {
        return -1;
    }
    *gmode = mode;
    *galpha = (pct * 255) / 100;
    return 1;
}

static inline uint32_t ghost_px(uint8_t a, uint8_t r, uint8_t g, uint8_t b, int premul)
{
    if (premul) {
        r = (uint8_t)(((uint32_t)r * a) / 255U);
        g = (uint8_t)(((uint32_t)g * a) / 255U);
        b = (uint8_t)(((uint32_t)b * a) / 255U);
    }
    return ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static void draw_line_rgba(uint32_t *buf, int bw, int bh, int x1, int y1, int x2, int y2, uint32_t col);

static void render_ghost_argb(const nx7_lv_frame_t *f, int gmode, int alpha,
                              uint32_t *buf, int w, int h, int premul)
{
    int fw = f->width, fh = f->height;
    size_t npix = (size_t)fw * (size_t)fh;
    uint8_t *rgb = (uint8_t *)malloc(npix * 3);
    int y, x;
    memset(buf, 0, (size_t)w * (size_t)h * sizeof(uint32_t));
    if (!rgb) return;
    nx7_lv_to_rgb24(f, rgb);

    uint8_t a = (uint8_t)(alpha < 0 ? 0 : (alpha > 255 ? 255 : alpha));
    uint32_t cyan = ghost_px(225, 34, 211, 238, premul);
    uint32_t cross = ghost_px(175, 245, 158, 11, premul);

    if (gmode == 1) {
        for (y = 0; y < h; y++) {
            int sy = (y * fh) / h;
            for (x = 0; x < w; x++) {
                int sx = (x * fw) / w;
                const uint8_t *p = rgb + ((size_t)sy * fw + sx) * 3;
                buf[y * w + x] = ghost_px(a, p[0], p[1], p[2], premul);
            }
        }
        /* Corner alignment brackets & center crosshair */
        draw_line_rgba(buf, w, h, 24, 24, 52, 24, cyan);
        draw_line_rgba(buf, w, h, 24, 24, 24, 52, cyan);
        draw_line_rgba(buf, w, h, w - 53, 24, w - 25, 24, cyan);
        draw_line_rgba(buf, w, h, w - 25, 24, w - 25, 52, cyan);
        draw_line_rgba(buf, w, h, 24, h - 25, 52, h - 25, cyan);
        draw_line_rgba(buf, w, h, 24, h - 53, 24, h - 25, cyan);
        draw_line_rgba(buf, w, h, w - 53, h - 25, w - 25, h - 25, cyan);
        draw_line_rgba(buf, w, h, w - 25, h - 53, w - 25, h - 25, cyan);
        draw_line_rgba(buf, w, h, w / 2 - 14, h / 2, w / 2 + 14, h / 2, cross);
        draw_line_rgba(buf, w, h, w / 2, h / 2 - 14, w / 2, h / 2 + 14, cross);
    } else if (gmode == 2) {
        /* Pan Right: copy right 30% of reference into left 30% of LCD */
        int dw = (w * 30) / 100; /* 216 */
        int sw = (fw * 30) / 100;
        int sx0 = fw - sw;
        for (y = 0; y < h; y++) {
            int sy = (y * fh) / h;
            for (x = 0; x < dw; x++) {
                int sx = sx0 + (x * sw) / dw;
                if (sx >= fw) sx = fw - 1;
                const uint8_t *p = rgb + ((size_t)sy * fw + sx) * 3;
                buf[y * w + x] = ghost_px(a, p[0], p[1], p[2], premul);
            }
        }
        draw_line_rgba(buf, w, h, dw, 0, dw, h - 1, cyan);
        draw_line_rgba(buf, w, h, dw + 1, 0, dw + 1, h - 1, cyan);
        draw_line_rgba(buf, w, h, dw - 8, 120, dw + 8, 120, cross);
        draw_line_rgba(buf, w, h, dw - 8, 240, dw + 8, 240, cross);
        draw_line_rgba(buf, w, h, dw - 8, 360, dw + 8, 360, cross);
    } else if (gmode == 3) {
        /* Pan Left: copy left 30% of reference into right 30% of LCD */
        int dw = (w * 30) / 100; /* 216 */
        int dx0 = w - dw;        /* 504 */
        int sw = (fw * 30) / 100;
        for (y = 0; y < h; y++) {
            int sy = (y * fh) / h;
            for (x = 0; x < dw; x++) {
                int sx = (x * sw) / dw;
                if (sx >= fw) sx = fw - 1;
                const uint8_t *p = rgb + ((size_t)sy * fw + sx) * 3;
                buf[y * w + (dx0 + x)] = ghost_px(a, p[0], p[1], p[2], premul);
            }
        }
        draw_line_rgba(buf, w, h, dx0 - 2, 0, dx0 - 2, h - 1, cyan);
        draw_line_rgba(buf, w, h, dx0 - 1, 0, dx0 - 1, h - 1, cyan);
        draw_line_rgba(buf, w, h, dx0 - 9, 120, dx0 + 7, 120, cross);
        draw_line_rgba(buf, w, h, dx0 - 9, 240, dx0 + 7, 240, cross);
        draw_line_rgba(buf, w, h, dx0 - 9, 360, dx0 + 7, 360, cross);
    } else if (gmode == 4) {
        /* Pan Down: copy bottom 30% of reference into top 30% of LCD */
        int dh = (h * 30) / 100; /* 144 */
        int sh = (fh * 30) / 100;
        int sy0 = fh - sh;
        for (y = 0; y < dh; y++) {
            int sy = sy0 + (y * sh) / dh;
            if (sy >= fh) sy = fh - 1;
            for (x = 0; x < w; x++) {
                int sx = (x * fw) / w;
                const uint8_t *p = rgb + ((size_t)sy * fw + sx) * 3;
                buf[y * w + x] = ghost_px(a, p[0], p[1], p[2], premul);
            }
        }
        draw_line_rgba(buf, w, h, 0, dh, w - 1, dh, cyan);
        draw_line_rgba(buf, w, h, 0, dh + 1, w - 1, dh + 1, cyan);
        draw_line_rgba(buf, w, h, 180, dh - 8, 180, dh + 8, cross);
        draw_line_rgba(buf, w, h, 360, dh - 8, 360, dh + 8, cross);
        draw_line_rgba(buf, w, h, 540, dh - 8, 540, dh + 8, cross);
    }

    free(rgb);
}

static int parse_scope_spec(const char *s, nx7_scope_mode_t *mode, int *param,
                            int *ox, int *oy, int *ow, int *oh, nx7_lut3d_t *lut)
{
    *param = 0;
    *ox = 0; *oy = 0; *ow = 720; *oh = 480;
    if (!s || !*s || !strcmp(s, "none")) return 0;
    if (!strcmp(s, "waveform"))        { *mode = NX7_SCOPE_WAVEFORM;  *ox = 350; *oy = 300; *ow = 356; *oh = 166; return 1; }
    if (!strcmp(s, "parade"))          { *mode = NX7_SCOPE_PARADE;    *ox = 350; *oy = 300; *ow = 356; *oh = 166; return 1; }
    if (!strcmp(s, "histogram"))       { *mode = NX7_SCOPE_HISTOGRAM; *ox = 450; *oy = 340; *ow = 256; *oh = 126; return 1; }
    if (!strcmp(s, "falsecolor"))      { *mode = NX7_SCOPE_FALSECOLOR; return 1; }
    if (!strncmp(s, "zebra", 5))       { *mode = NX7_SCOPE_ZEBRA; *param = (s[5] == ':' ? atoi(s + 6) : 95); return 1; }
    if (!strncmp(s, "peaking", 7))     { *mode = NX7_SCOPE_PEAKING; *param = (s[7] == ':' ? atoi(s + 8) : 180); return 1; }
    if (!strncmp(s, "lut", 3)) {
        const char *arg = (s[3] == ':') ? s + 4 : "chrome";
        *mode = NX7_SCOPE_LUT;
        if (nx7_lut_load_cube(lut, arg) < 0 && nx7_lut_builtin(lut, arg) < 0) return -1;
        return 1;
    }
    return -1;
}

static void draw_line_rgba(uint32_t *buf, int bw, int bh, int x1, int y1, int x2, int y2, uint32_t col)
{
    if (x1 == x2) {
        int y, ya = y1 < y2 ? y1 : y2, yb = y1 < y2 ? y2 : y1;
        if (x1 < 0 || x1 >= bw) return;
        if (ya < 0) ya = 0;
        if (yb >= bh) yb = bh - 1;
        for (y = ya; y <= yb; y++) buf[y * bw + x1] = col;
    } else if (y1 == y2) {
        int x, xa = x1 < x2 ? x1 : x2, xb = x1 < x2 ? x2 : x1;
        if (y1 < 0 || y1 >= bh) return;
        if (xa < 0) xa = 0;
        if (xb >= bw) xb = bw - 1;
        for (x = xa; x <= xb; x++) buf[y1 * bw + x] = col;
    }
}

static void pano_segments(int w, int h, int photo_w, int photo_h, int rw, int rh, int portrait, int xy[4][4])
{
    nx7_rect image = nx7_center_rect(w, h, photo_w, photo_h);
    if (portrait) { int side = rw; rw = rh; rh = side; }
    nx7_rect crop = nx7_center_rect(image.w, image.h, rw, rh);
    const int left = image.x + crop.x, top = image.y + crop.y;
    const int right = left + crop.w - 1, bottom = top + crop.h - 1;
    const int lines[4][4] = {
        {left, top, right, top}, {right, top, right, bottom},
        {right, bottom, left, bottom}, {left, bottom, left, top}
    };
    memcpy(xy, lines, sizeof lines);
}

/* Preserve the legacy guide coordinates and use the live image surface for panorama guides. */
static void render_guide_argb(const char *g, uint32_t *buf, int w, int h)
{
    uint32_t cyan = 0xE622D3EEU;
    uint32_t soft = 0x99EEF2F7U;
    memset(buf, 0, (size_t)w * (size_t)h * sizeof(uint32_t));
    int rw, rh;
    if (nx7_pano_ratio(g, &rw, &rh)) {
        nx7_lv_frame_t f;
        if (nx7_lv_grab(&f, 0, 0) < 0) return;
        int xy[4][4];
        pano_segments(w, h, f.width, f.height, rw, rh, HUD.pano_portrait, xy);
        nx7_lv_free(&f);
        for (int i = 0; i < 4; i++)
            draw_line_rgba(buf, w, h, xy[i][0], xy[i][1], xy[i][2], xy[i][3], cyan);
    } else if (!strcmp(g, "239")) {
        int bh = (int)((double)w / 2.39);
        int y0 = (h - bh) / 2, y1 = y0 + bh;
        draw_line_rgba(buf, w, h, 0, y0, w - 1, y0, cyan);
        draw_line_rgba(buf, w, h, 0, y1, w - 1, y1, cyan);
    } else if (!strcmp(g, "185")) {
        int bh = (int)((double)w / 1.85);
        int y0 = (h - bh) / 2, y1 = y0 + bh;
        draw_line_rgba(buf, w, h, 0, y0, w - 1, y0, cyan);
        draw_line_rgba(buf, w, h, 0, y1, w - 1, y1, cyan);
    } else if (!strcmp(g, "916")) {
        int bw = (h * 9) / 16;
        int x0 = (w - bw) / 2, x1 = x0 + bw;
        draw_line_rgba(buf, w, h, x0, 0, x0, h - 1, cyan);
        draw_line_rgba(buf, w, h, x1, 0, x1, h - 1, cyan);
    } else if (!strcmp(g, "11")) {
        int bw = h;
        int x0 = (w - bw) / 2, x1 = x0 + bw;
        draw_line_rgba(buf, w, h, x0, 0, x0, h - 1, cyan);
        draw_line_rgba(buf, w, h, x1, 0, x1, h - 1, cyan);
    } else if (!strcmp(g, "thirds")) {
        draw_line_rgba(buf, w, h, w / 3, 0, w / 3, h - 1, soft);
        draw_line_rgba(buf, w, h, (2 * w) / 3, 0, (2 * w) / 3, h - 1, soft);
        draw_line_rgba(buf, w, h, 0, h / 3, w - 1, h / 3, soft);
        draw_line_rgba(buf, w, h, 0, (2 * h) / 3, w - 1, (2 * h) / 3, soft);
    }
}

static void add_efl_guide_line(Evas *e, int x1, int y1, int x2, int y2, int r, int g, int b, int a)
{
    Evas_Object *ln = evas_object_line_add(e);
    evas_object_line_xy_set(ln, x1, y1, x2, y2);
    /* Evas expects premultiplied ARGB color values */
    evas_object_color_set(ln, (r * a + 127) / 255, (g * a + 127) / 255, (b * a + 127) / 255, a);
    evas_object_pass_events_set(ln, EINA_TRUE);
    evas_object_show(ln);
}

static void build_efl_guides(Evas *e, const char *g)
{
    const int w = 720, h = 480;
    if (!g || !*g || !strcmp(g, "none")) return;
    int rw, rh;
    if (nx7_pano_ratio(g, &rw, &rh)) {
        for (int i = 0; i < 4; i++) {
            Evas_Object *line = evas_object_line_add(e);
            HUD.pano_lines[i] = line;
            evas_object_color_set(line, 29, 182, 205, 220);
            evas_object_pass_events_set(line, EINA_TRUE);
        }
    } else if (!strcmp(g, "239") || !strcmp(g, "185")) {
        double asp = !strcmp(g, "239") ? 2.39 : 1.85;
        int bh = (int)((double)w / asp);
        int y0 = (h - bh) / 2, y1 = y0 + bh;
        add_efl_guide_line(e, 0, y0, w, y0, 34, 211, 238, 220);
        add_efl_guide_line(e, 0, y1, w, y1, 34, 211, 238, 220);
    } else if (!strcmp(g, "916") || !strcmp(g, "11")) {
        int bw = !strcmp(g, "916") ? (h * 9) / 16 : h;
        int x0 = (w - bw) / 2, x1 = x0 + bw;
        add_efl_guide_line(e, x0, 0, x0, h, 34, 211, 238, 220);
        add_efl_guide_line(e, x1, 0, x1, h, 34, 211, 238, 220);
    } else if (!strcmp(g, "thirds")) {
        add_efl_guide_line(e, w / 3, 0, w / 3, h, 230, 235, 240, 150);
        add_efl_guide_line(e, (2 * w) / 3, 0, (2 * w) / 3, h, 230, 235, 240, 150);
        add_efl_guide_line(e, 0, h / 3, w, h / 3, 230, 235, 240, 150);
        add_efl_guide_line(e, 0, (2 * h) / 3, w, (2 * h) / 3, 230, 235, 240, 150);
    }
}

static void update_pano_guides(int w, int h)
{
    if (!HUD.pano_lines[0] || (w == HUD.pano_w && h == HUD.pano_h)) return;
    HUD.pano_w = w;
    HUD.pano_h = h;
    int rw, rh, xy[4][4];
    if (w > 0 && h > 0 && nx7_pano_ratio(HUD.guide_str, &rw, &rh)) {
        pano_segments(720, 480, w, h, rw, rh, HUD.pano_portrait, xy);
        for (int i = 0; i < 4; i++) {
            evas_object_line_xy_set(HUD.pano_lines[i], xy[i][0], xy[i][1], xy[i][2], xy[i][3]);
            evas_object_show(HUD.pano_lines[i]);
        }
    } else {
        for (int i = 0; i < 4; i++) evas_object_hide(HUD.pano_lines[i]);
    }
}

static Eina_Bool on_tick(void *data)
{
    static int lv_fail_streak = 0, lv_logged = 0, lcd_chk = 0;
    (void)data;
    long dms = boottime_delta_ms();
    if (HUD.sleep_delta_ms >= 0 && (dms - HUD.sleep_delta_ms) > 3000L) {
        elm_exit();
        return EINA_FALSE;
    }
    HUD.sleep_delta_ms = dms;

    if (access("/tmp/7h-hud.stop", F_OK) == 0) {
        elm_exit();
        return EINA_FALSE;
    }
    if (++lcd_chk >= 15) {
        lcd_chk = 0;
        if (!monitor_is_lcd()) {
            fprintf(stderr, "7h-hud: switched to EVF, closing LCD overlay safely\n");
            elm_exit();
            return EINA_FALSE;
        }
    }

    if (HUD.pano_lines[0] || (HUD.has_scope && HUD.scope_img && HUD.scope_buf)) {
        nx7_lv_frame_t f;
        if (nx7_lv_grab(&f, 0, 0) == 0) {
            lv_fail_streak = 0;
            lv_logged = 0;
            update_pano_guides(f.width, f.height);
            if (HUD.has_scope && HUD.scope_img && HUD.scope_buf) {
                nx7_render_scope(&f, HUD.scope_mode, HUD.scope_param,
                                 HUD.lut.data ? &HUD.lut : NULL,
                                 HUD.scope_buf, HUD.scope_w, HUD.scope_h);
                nx7_argb_premultiply(HUD.scope_buf, (size_t)HUD.scope_w * (size_t)HUD.scope_h);
                evas_object_image_data_set(HUD.scope_img, HUD.scope_buf);
                evas_object_image_data_update_add(HUD.scope_img, 0, 0, HUD.scope_w, HUD.scope_h);
            }
            nx7_lv_free(&f);
        } else {
            update_pano_guides(0, 0);
            lv_fail_streak++;
            if (lv_fail_streak == 5 && !lv_logged) {
                fprintf(stderr, "7h-hud: live-view tap failed 5 ticks in a row (scope=%s)\n", HUD.scope_str);
                fflush(stderr);
                lv_logged = 1;
            }
        }
    }
    return EINA_TRUE;
}

static void on_pill_clicked(void *data, Evas_Object *obj, void *ev)
{
    (void)data; (void)obj; (void)ev;
    char cmd[320];
    snprintf(cmd, sizeof cmd, "%s &", HUD.menu_cmd);
    int rc = system(cmd);
    (void)rc;
}

static void on_pill_press(void *data, Evas_Object *obj, void *ev)
{
    (void)obj; (void)ev;
    const char *act = (const char *)data;
    if (!strcmp(act, "down")) HUD.press_ms = now_ms();
    else if (!strcmp(act, "up") && HUD.press_ms > 0 && (now_ms() - HUD.press_ms) > 3000) {
        elm_exit();
    }
}

static void build_pill_window(void)
{
    const int pw = 104, ph = 36, px = 602, py = 6;
    Evas_Object *win = elm_win_add(NULL, "7HackPill", ELM_WIN_NOTIFICATION);
    if (!win) {
        fprintf(stderr, "7h-hud: elm_win_add pill failed\n");
        return;
    }
    elm_win_borderless_set(win, EINA_TRUE);
    elm_win_prop_focus_skip_set(win, EINA_TRUE);
    elm_win_alpha_set(win, EINA_TRUE);
    evas_object_move(win, px, py);
    evas_object_resize(win, pw, ph);

    Evas *e = evas_object_evas_get(win);
    Evas_Object *bg = evas_object_rectangle_add(e);
    evas_object_color_set(bg, 10, 15, 21, 175);
    evas_object_move(bg, 0, 0);
    evas_object_resize(bg, pw, ph);
    evas_object_show(bg);

    Evas_Object *accent = evas_object_rectangle_add(e);
    evas_object_color_set(accent, 30, 186, 210, 225);
    evas_object_move(accent, 0, 0);
    evas_object_resize(accent, pw, 2);
    evas_object_show(accent);

    Evas_Object *btn = elm_button_add(win);
    elm_object_style_set(btn, "transparent");
    elm_object_part_text_set(btn, NULL, "7Hack");
    evas_object_move(btn, 0, 2);
    evas_object_resize(btn, pw, ph - 2);
    evas_object_show(btn);
    evas_object_smart_callback_add(btn, "clicked", on_pill_clicked, NULL);
    evas_object_smart_callback_add(btn, "pressed", on_pill_press, "down");
    evas_object_smart_callback_add(btn, "unpressed", on_pill_press, "up");

    evas_object_show(win);
    HUD.pill_win = win;
}

static int build_overlay_window(void)
{
    Evas_Object *win = elm_win_add(NULL, "7HackOverlay", ELM_WIN_NOTIFICATION);
    if (!win) {
        fprintf(stderr, "7h-hud: elm_win_add failed\n");
        return -1;
    }
    elm_win_borderless_set(win, EINA_TRUE);
    elm_win_prop_focus_skip_set(win, EINA_TRUE);
    elm_win_alpha_set(win, EINA_TRUE);
    evas_object_pass_events_set(win, EINA_TRUE);
    evas_object_move(win, 0, 0);
    evas_object_resize(win, 720, 480);

    Evas *e = evas_object_evas_get(win);
    if (strcmp(HUD.guide_str, "none") != 0)
        build_efl_guides(e, HUD.guide_str);

    if (HUD.has_scope || HUD.is_ghost) {
        HUD.scope_buf = (uint32_t *)calloc((size_t)HUD.scope_w * (size_t)HUD.scope_h, sizeof(uint32_t));
        if (HUD.scope_buf) {
            int have_initial = 0;
            nx7_lv_frame_t f;
            if (HUD.is_ghost) {
                if (nx7_lv_grab(&f, 0, 0) == 0) {
                    render_ghost_argb(&f, HUD.ghost_mode, HUD.ghost_alpha,
                                      HUD.scope_buf, HUD.scope_w, HUD.scope_h, 1);
                    nx7_lv_free(&f);
                    have_initial = 1;
                } else {
                    fprintf(stderr, "7h-hud: ghost initial LV grab failed\n");
                }
            } else if (HUD.has_scope) {
                if (nx7_lv_grab(&f, 0, 0) == 0) {
                    nx7_render_scope(&f, HUD.scope_mode, HUD.scope_param,
                                     HUD.lut.data ? &HUD.lut : NULL,
                                     HUD.scope_buf, HUD.scope_w, HUD.scope_h);
                    nx7_argb_premultiply(HUD.scope_buf, (size_t)HUD.scope_w * (size_t)HUD.scope_h);
                    nx7_lv_free(&f);
                    have_initial = 1;
                } else {
                    fprintf(stderr, "7h-hud: scope initial LV grab failed (scope=%s)\n", HUD.scope_str);
                }
            }
            if (!have_initial) {
                return -1;
            }
            Evas_Object *img = evas_object_image_add(e);
            evas_object_image_colorspace_set(img, EVAS_COLORSPACE_ARGB8888);
            evas_object_image_size_set(img, HUD.scope_w, HUD.scope_h);
            evas_object_image_fill_set(img, 0, 0, HUD.scope_w, HUD.scope_h);
            evas_object_image_alpha_set(img, EINA_TRUE);
            if (have_initial) evas_object_image_data_set(img, HUD.scope_buf);
            evas_object_move(img, HUD.scope_x, HUD.scope_y);
            evas_object_resize(img, HUD.scope_w, HUD.scope_h);
            evas_object_pass_events_set(img, EINA_TRUE);
            evas_object_show(img);
            HUD.scope_img = img;
        }
    }
    evas_object_show(win);
    {
        Ecore_X_Window xwin = elm_win_xwindow_get(win);
        if (xwin) ecore_x_window_shape_input_rectangle_set(xwin, 0, 0, 0, 0);
    }
    HUD.ovl_win = win;
    return 0;
}

static int run_test_render(const char *spec, const char *outp)
{
    if (!strncmp(spec, "guide:", 6)) {
        uint32_t *buf = (uint32_t *)calloc(720U * 480U, sizeof(uint32_t));
        if (!buf) return 1;
        render_guide_argb(spec + 6, buf, 720, 480);
        int r = nx7_write_ppm_argb(outp, buf, 720, 480);
        free(buf);
        return r < 0 ? 1 : 0;
    }
    int gm = 0, ga = 0;
    int gr = parse_ghost_spec(spec, &gm, &ga);
    if (gr != 0) {
        if (gr < 0) {
            fprintf(stderr, "7h-hud: invalid ghost --test-render spec '%s'\n", spec);
            return 2;
        }
        nx7_lv_frame_t f;
        if (nx7_lv_grab(&f, 0, 0) < 0) return 1;
        uint32_t *buf = (uint32_t *)calloc(720U * 480U, sizeof(uint32_t));
        if (!buf) { nx7_lv_free(&f); return 1; }
        render_ghost_argb(&f, gm, ga, buf, 720, 480, 0);
        int r = nx7_write_ppm_argb(outp, buf, 720, 480);
        free(buf);
        nx7_lv_free(&f);
        return r < 0 ? 1 : 0;
    }
    nx7_scope_mode_t mode;
    int param = 0, ox = 0, oy = 0, ow = 720, oh = 480;
    nx7_lut3d_t lut = {0};
    if (parse_scope_spec(spec, &mode, &param, &ox, &oy, &ow, &oh, &lut) <= 0) {
        fprintf(stderr, "7h-hud: invalid --test-render spec '%s'\n", spec);
        return 2;
    }
    nx7_lv_frame_t f;
    if (nx7_lv_grab(&f, 0, 0) < 0) { nx7_lut_free(&lut); return 1; }
    uint32_t *buf = (uint32_t *)calloc((size_t)ow * (size_t)oh, sizeof(uint32_t));
    if (!buf) { nx7_lv_free(&f); nx7_lut_free(&lut); return 1; }
    nx7_render_scope(&f, mode, param, lut.data ? &lut : NULL, buf, ow, oh);
    int r = nx7_write_ppm_argb(outp, buf, ow, oh);
    free(buf);
    nx7_lv_free(&f);
    nx7_lut_free(&lut);
    return r < 0 ? 1 : 0;
}

int main(int argc, char **argv)
{
    int i, probe = 0;
    HUD.show_pill = 1;
    snprintf(HUD.menu_cmd, sizeof HUD.menu_cmd, "/opt/usr/7hack/scripts/TOUCH_SWIPE.sh");
    snprintf(HUD.scope_str, sizeof HUD.scope_str, "none");
    snprintf(HUD.guide_str, sizeof HUD.guide_str, "none");

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--version")) { printf("7h-hud %s\n", NX7_VERSION); return 0; }
        if (!strcmp(argv[i], "--probe")) probe = 1;
        else if (!strcmp(argv[i], "--no-pill")) HUD.show_pill = 0;
        else if (!strcmp(argv[i], "--menu-cmd") && i + 1 < argc) snprintf(HUD.menu_cmd, sizeof HUD.menu_cmd, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--scope") && i + 1 < argc) snprintf(HUD.scope_str, sizeof HUD.scope_str, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--guide") && i + 1 < argc) snprintf(HUD.guide_str, sizeof HUD.guide_str, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--portrait")) HUD.pano_portrait = 1;
        else if (!strcmp(argv[i], "--test-render") && i + 2 < argc) return run_test_render(argv[i + 1], argv[i + 2]);
    }

    int gr = parse_ghost_spec(HUD.scope_str, &HUD.ghost_mode, &HUD.ghost_alpha);
    if (gr < 0) {
        fprintf(stderr, "7h-hud: bad ghost --scope '%s'\n", HUD.scope_str);
        return 2;
    }
    if (gr == 1) {
        HUD.is_ghost = 1;
        HUD.has_scope = 0;
        HUD.scope_x = 0; HUD.scope_y = 0; HUD.scope_w = 720; HUD.scope_h = 480;
    } else {
        int sr = parse_scope_spec(HUD.scope_str, &HUD.scope_mode, &HUD.scope_param,
                                  &HUD.scope_x, &HUD.scope_y, &HUD.scope_w, &HUD.scope_h, &HUD.lut);
        if (sr < 0) {
            fprintf(stderr, "7h-hud: bad --scope '%s'\n", HUD.scope_str);
            return 2;
        }
        HUD.has_scope = (sr == 1);
    }

    if (probe) {
        int rc = elm_init(argc, argv);
        printf("7h-hud %s: elm_init=%d lcd=%d\n", NX7_VERSION, rc, monitor_is_lcd());
        fflush(stdout);
        if (rc > 0) elm_shutdown();
        nx7_lut_free(&HUD.lut);
        return 0;
    }

    if (!monitor_is_lcd()) {
        fprintf(stderr, "7h-hud: EVF active, refusing EFL window (safety guard)\n");
        nx7_lut_free(&HUD.lut);
        return 0;
    }

    int lockfd = open("/tmp/7h-hud.pid", O_CREAT | O_RDWR, 0644);
    if (lockfd < 0 || flock(lockfd, LOCK_EX | LOCK_NB) != 0) {
        fprintf(stderr, "7h-hud: already running\n");
        nx7_lut_free(&HUD.lut);
        return 2;
    }
    if (ftruncate(lockfd, 0) == 0) {
        char b[16];
        int l = snprintf(b, sizeof b, "%d\n", (int)getpid());
        if (write(lockfd, b, (size_t)l) < 0) {}
    }

    if (elm_init(argc, argv) <= 0) {
        fprintf(stderr, "7h-hud: elm_init failed (DISPLAY=%s)\n", getenv("DISPLAY") ? getenv("DISPLAY") : "(unset)");
        nx7_lut_free(&HUD.lut);
        return 1;
    }
    HUD.sleep_delta_ms = boottime_delta_ms();
    if (HUD.is_ghost || HUD.has_scope || strcmp(HUD.guide_str, "none") != 0) {
        if (build_overlay_window() < 0) {
            elm_shutdown();
            free(HUD.scope_buf);
            nx7_lut_free(&HUD.lut);
            return 1;
        }
    }
    if (HUD.show_pill) build_pill_window();
    ecore_timer_add(0.15, on_tick, NULL);
    elm_run();
    elm_shutdown();
    free(HUD.scope_buf);
    nx7_lut_free(&HUD.lut);
    return 0;
}
