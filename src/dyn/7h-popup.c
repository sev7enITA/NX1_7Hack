/*
 * 7h-popup - Crash-free native softfp EFL 1.7.99 toast popup for NX1 (7Hack v1.0.1).
 * Replaces vendor/bin/popup_timeout:
 *   - softfp ABI matching NX1 libc.so.6 (no hard-float atof mismatch)
 *   - focus_skip_set(EINA_TRUE) so di-camera-app never loses focus
 *   - fixed 680x124 banner at bottom with word-wrap (never > 720 px X11 overflow)
 *   - main-loop ecore_timer_add (zero secondary pthread elm_exit races)
 */
#define _GNU_SOURCE
#include "nx7_ui.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef void Evas;
typedef void Evas_Object;
typedef void Ecore_Timer;
typedef void Ecore_Event_Handler;
typedef unsigned char Eina_Bool;
#define EINA_FALSE 0
#define EINA_TRUE  1
#define ELM_WIN_NOTIFICATION 11
#define EVAS_COLORSPACE_ARGB8888 0
#define EVAS_CALLBACK_MOUSE_DOWN 2

int          elm_init(int argc, char **argv);
void         elm_run(void);
void         elm_exit(void);
int          elm_shutdown(void);
Evas_Object *elm_win_add(Evas_Object *parent, const char *name, int type);
void         elm_win_alpha_set(Evas_Object *obj, Eina_Bool alpha);
void         elm_win_borderless_set(Evas_Object *obj, Eina_Bool borderless);
void         elm_win_prop_focus_skip_set(Evas_Object *obj, Eina_Bool skip);
void         elm_win_layer_set(Evas_Object *obj, int layer);
void         elm_win_title_set(Evas_Object *obj, const char *title);
void         elm_win_resize_object_add(Evas_Object *obj, Evas_Object *subobj);
Evas        *evas_object_evas_get(const Evas_Object *obj);
Evas_Object *evas_object_image_add(Evas *e);
void         evas_object_image_colorspace_set(Evas_Object *obj, int cspace);
void         evas_object_image_size_set(Evas_Object *obj, int w, int h);
void         evas_object_image_fill_set(Evas_Object *obj, int x, int y, int w, int h);
void         evas_object_image_alpha_set(Evas_Object *obj, Eina_Bool has_alpha);
void         evas_object_image_data_set(Evas_Object *obj, void *data);
void         evas_object_image_data_update_add(Evas_Object *obj, int x, int y, int w, int h);
Evas_Object *evas_object_rectangle_add(Evas *e);
void         evas_object_color_set(Evas_Object *obj, int r, int g, int b, int a);
void         evas_object_move(Evas_Object *obj, int x, int y);
void         evas_object_resize(Evas_Object *obj, int w, int h);
void         evas_object_show(Evas_Object *obj);
void         evas_object_event_callback_add(Evas_Object *obj, int type,
                                            void (*func)(void *d, Evas *e, Evas_Object *o, void *ev),
                                            const void *data);
Ecore_Timer         *ecore_timer_add(double in, Eina_Bool (*func)(void *data), const void *data);
Ecore_Event_Handler *ecore_event_handler_add(int type, Eina_Bool (*func)(void *d, int t, void *ev), const void *data);
extern int ECORE_EVENT_KEY_DOWN;

#define POP_W  680
#define POP_H  124
#define BUSY_H 42

static uint32_t g_fb[POP_W * POP_H];
static Evas_Object *g_busy_img = NULL;
static char g_busy_path[256] = "";
static char g_busy_last[192] = "";
static long g_busy_sleep_delta = -1;

static void render_busy_bar(const char *label, const char *stage, long elapsed_s)
{
    char text[160];
    ui_fill(g_fb, POP_W, BUSY_H, 0x00000000U);
    ui_pill_aa(g_fb, POP_W, BUSY_H, 0, 0, POP_W, BUSY_H, 8, 0xEE10141CU, UI_COL_AMBER);
    ui_rrect_fill(g_fb, POP_W, BUSY_H, 4, 5, 5, BUSY_H - 10, 2, UI_COL_SEL);
    ui_aa_text(g_fb, POP_W, BUSY_H, &nx7_font_md, 16, 12, "7HACK BUSY", UI_COL_AMBER);
    if (elapsed_s >= 0) {
        snprintf(text, sizeof text, "%s: %s (%lds)",
                 label && label[0] ? label : "Job",
                 stage && stage[0] ? stage : "Running...",
                 elapsed_s);
    } else {
        snprintf(text, sizeof text, "%s: %s",
                 label && label[0] ? label : "Job",
                 stage && stage[0] ? stage : "Running...");
    }
    ui_aa_text_clip(g_fb, POP_W, BUSY_H, &nx7_font_sm, 126, 13, text, POP_W - 290, UI_COL_TEXT);
    ui_aa_text_right(g_fb, POP_W, BUSY_H, &nx7_font_sm, POP_W - 14, 13, "TAP TO HIDE", UI_COL_CYAN);
}

static int read_busy_state(const char *path, int *pid_out, long *start_out,
                           char *lbl, size_t lblsz, char *stg, size_t stgsz)
{
    FILE *f = fopen(path, "r");
    char line[256];
    int pid = 0;
    long start = 0;
    lbl[0] = 0;
    stg[0] = 0;
    if (!f) return -1;
    while (fgets(line, sizeof line, f)) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
        if (!strncmp(line, "PID=", 4)) pid = atoi(line + 4);
        else if (!strncmp(line, "START=", 6)) start = atol(line + 6);
        else if (!strncmp(line, "LABEL=", 6)) snprintf(lbl, lblsz, "%.63s", line + 6);
        else if (!strncmp(line, "STAGE=", 6)) snprintf(stg, stgsz, "%.63s", line + 6);
    }
    fclose(f);
    *pid_out = pid;
    *start_out = start;
    return 0;
}

static Eina_Bool on_busy_timer(void *data)
{
    int pid = 0;
    long start = 0, el = 0;
    char lbl[64], stg[64], cur[192];
    (void)data;
    if (ui_woke_from_suspend(&g_busy_sleep_delta)) {
        elm_exit();
        return EINA_FALSE;
    }
    if (read_busy_state(g_busy_path, &pid, &start, lbl, sizeof lbl, stg, sizeof stg) < 0 ||
        pid <= 1 || (kill((pid_t)pid, 0) != 0 && errno == ESRCH)) {
        elm_exit();
        return EINA_FALSE;
    }
    el = (start > 0 && (long)time(NULL) >= start) ? ((long)time(NULL) - start) : 0;
    snprintf(cur, sizeof cur, "%s|%s|%ld", lbl, stg, el);
    if (strcmp(cur, g_busy_last) != 0) {
        snprintf(g_busy_last, sizeof g_busy_last, "%s", cur);
        render_busy_bar(lbl, stg, el);
        ui_premultiply_fb(g_fb, (size_t)POP_W * (size_t)BUSY_H);
        if (g_busy_img) evas_object_image_data_update_add(g_busy_img, 0, 0, POP_W, BUSY_H);
    }
    return EINA_TRUE;
}

static void render_toast(const char *msg)
{
    ui_fill(g_fb, POP_W, POP_H, 0x00000000U);
    ui_pill_aa(g_fb, POP_W, POP_H, 0, 0, POP_W, POP_H, 10, 0xEC10141CU, UI_COL_CYAN);
    ui_rrect_fill(g_fb, POP_W, POP_H, 4, 6, 5, POP_H - 12, 2, UI_COL_SEL);
    ui_aa_text(g_fb, POP_W, POP_H, &nx7_font_lg, 20, 12, "7HACK", UI_COL_AMBER);
    ui_aa_text_right(g_fb, POP_W, POP_H, &nx7_font_sm, POP_W - 18, 15, "TAP TO CLOSE", UI_COL_MUTED);
    ui_hline(g_fb, POP_W, POP_H, 20, 36, POP_W - 40, UI_COL_BORDER);
    ui_aa_text_wrap(g_fb, POP_W, POP_H, &nx7_font_md, 20, 44, msg ? msg : "", POP_W - 40, 22, 3, UI_COL_TEXT);
}

#define SPLASH_W 720
#define SPLASH_H 480
#define ART_W (SPLASH_W / 2)
#define ART_H (SPLASH_H / 2)

static uint32_t splash_fb[SPLASH_W * SPLASH_H];

static int render_splash(const char *art)
{
    FILE *f = fopen(art, "rb");
    if (!f) return -1;

    for (int y = 0; y < ART_H; y++) {
        unsigned char rgb[ART_W * 3];
        if (fread(rgb, 1, sizeof rgb, f) != sizeof rgb) {
            fclose(f);
            return -1;
        }
        uint32_t *top = splash_fb + 2 * y * SPLASH_W;
        uint32_t *bottom = top + SPLASH_W;
        for (int x = 0; x < ART_W; x++) {
            const unsigned char *pix = rgb + 3 * x;
            uint32_t argb = 0xFF000000U | (uint32_t)pix[0] << 16 | (uint32_t)pix[1] << 8 | pix[2];
            top[2 * x] = top[2 * x + 1] = bottom[2 * x] = bottom[2 * x + 1] = argb;
        }
    }

    int extra = fgetc(f);
    int read_error = ferror(f);
    fclose(f);
    if (extra != EOF || read_error) return -1;
    const char *ver = getenv("SEVENH_SPLASH_VERSION");
    char banner[68];
    snprintf(banner, sizeof banner, "Powered by 7Hack v%.48s",
             (ver && *ver) ? ver : NX7_VERSION);
    ui_aa_text_center(splash_fb, SPLASH_W, SPLASH_H, &nx7_font_lg, SPLASH_W / 2, 374,
                      banner, UI_COL_TEXT);
    return 0;
}

static Eina_Bool on_timer(void *data)
{
    (void)data;
    elm_exit();
    return 0;
}

static void on_tap(void *data, Evas *e, Evas_Object *obj, void *ev)
{
    (void)data; (void)e; (void)obj; (void)ev;
    elm_exit();
}

static Eina_Bool on_key(void *data, int type, void *ev)
{
    const char *keyname = ev ? *((const char *const *)ev) : NULL;
    const char *key     = ev ? *(((const char *const *)ev) + 1) : NULL;
    (void)data; (void)type;
    if ((key && (!strcmp(key, "KP_Enter") || !strcmp(key, "Return") || !strcmp(key, "Menu") || !strcmp(key, "Escape"))) ||
        (keyname && (!strcmp(keyname, "KP_Enter") || !strcmp(keyname, "Menu")))) {
        elm_exit();
    }
    return 1;
}

static int show_splash(int argc, char **argv)
{
    if (render_splash(argv[2]) != 0) {
        fprintf(stderr, "7h-popup: could not read startup art\n");
        return 1;
    }
    elm_init(argc, argv);
    Evas_Object *win = elm_win_add(NULL, "7Hack Startup", ELM_WIN_NOTIFICATION);
    if (!win) {
        elm_shutdown();
        return 1;
    }
    elm_win_title_set(win, "7Hack Startup");
    elm_win_borderless_set(win, EINA_TRUE);
    elm_win_prop_focus_skip_set(win, EINA_TRUE);
    evas_object_move(win, 0, 0);
    evas_object_resize(win, SPLASH_W, SPLASH_H);

    Evas_Object *img = evas_object_image_add(evas_object_evas_get(win));
    evas_object_image_colorspace_set(img, EVAS_COLORSPACE_ARGB8888);
    evas_object_image_size_set(img, SPLASH_W, SPLASH_H);
    evas_object_image_fill_set(img, 0, 0, SPLASH_W, SPLASH_H);
    evas_object_image_data_set(img, splash_fb);
    evas_object_resize(img, SPLASH_W, SPLASH_H);
    evas_object_event_callback_add(img, EVAS_CALLBACK_MOUSE_DOWN, on_tap, NULL);
    evas_object_show(img);
    elm_win_resize_object_add(win, img);

    evas_object_show(win);
    ecore_timer_add(3.0, on_timer, NULL);
    elm_run();
    elm_shutdown();
    return 0;
}

int main(int argc, char **argv)
{
    const char *msg = "7Hack";
    int secs = 4;
    Evas_Object *win, *img, *hit;
    Evas *evas;

    if (argc == 3 && !strcmp(argv[1], "--splash")) return show_splash(argc, argv);
    if (argc == 4 && !strcmp(argv[1], "--test-render-splash")) {
        if (render_splash(argv[2]) != 0) return 1;
        return ui_write_ppm(argv[3], splash_fb, SPLASH_W, SPLASH_H) != 0;
    }

    if (argc > 1 && !strcmp(argv[1], "--probe")) {
        int rc = elm_init(argc, argv);
        printf("efl_probe=%d ver=%s\n", rc, NX7_VERSION);
        elm_shutdown();
        return 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "--test-render")) {
        render_toast(argv[2]);
        if (ui_write_ppm(argv[3], g_fb, POP_W, POP_H) < 0) return 1;
        printf("popup_render_ok out=%s size=%dx%d\n", argv[3], POP_W, POP_H);
        return 0;
    }

    if (argc >= 5 && !strcmp(argv[1], "--test-render-busy")) {
        render_busy_bar(argv[2], argv[3], 4);
        if (ui_write_ppm(argv[4], g_fb, POP_W, BUSY_H) < 0) return 1;
        printf("popup_busy_render_ok out=%s size=%dx%d\n", argv[4], POP_W, BUSY_H);
        return 0;
    }
    if (argc >= 3 && !strcmp(argv[1], "--busy")) {
        int pid = 0;
        long start = 0, el = 0;
        char lbl[64], stg[64];
        snprintf(g_busy_path, sizeof g_busy_path, "%s", argv[2]);
        if (read_busy_state(g_busy_path, &pid, &start, lbl, sizeof lbl, stg, sizeof stg) < 0 ||
            pid <= 1 || (kill((pid_t)pid, 0) != 0 && errno == ESRCH)) {
            return 0;
        }
        el = (start > 0 && (long)time(NULL) >= start) ? ((long)time(NULL) - start) : 0;
        snprintf(g_busy_last, sizeof g_busy_last, "%s|%s|%ld", lbl, stg, el);
        g_busy_sleep_delta = -1;
        ui_woke_from_suspend(&g_busy_sleep_delta);

        elm_init(argc, argv);
        win = elm_win_add(NULL, "7Hack Busy", ELM_WIN_NOTIFICATION);
        if (!win) return 1;
        elm_win_title_set(win, "7Hack Busy");
        elm_win_borderless_set(win, EINA_TRUE);
        elm_win_prop_focus_skip_set(win, EINA_TRUE);
        elm_win_alpha_set(win, EINA_TRUE);
        evas_object_move(win, 20, 6);
        evas_object_resize(win, POP_W, BUSY_H);

        evas = evas_object_evas_get(win);
        render_busy_bar(lbl, stg, el);
        ui_premultiply_fb(g_fb, (size_t)POP_W * (size_t)BUSY_H);

        img = evas_object_image_add(evas);
        evas_object_image_colorspace_set(img, EVAS_COLORSPACE_ARGB8888);
        evas_object_image_alpha_set(img, EINA_TRUE);
        evas_object_image_size_set(img, POP_W, BUSY_H);
        evas_object_image_fill_set(img, 0, 0, POP_W, BUSY_H);
        evas_object_image_data_set(img, g_fb);
        evas_object_resize(img, POP_W, BUSY_H);
        evas_object_show(img);
        elm_win_resize_object_add(win, img);
        g_busy_img = img;

        hit = evas_object_rectangle_add(evas);
        evas_object_color_set(hit, 0, 0, 0, 0);
        evas_object_move(hit, 0, 0);
        evas_object_resize(hit, POP_W, BUSY_H);
        evas_object_show(hit);
        evas_object_event_callback_add(hit, EVAS_CALLBACK_MOUSE_DOWN, on_tap, NULL);

        evas_object_show(win);
        ecore_timer_add(0.5, on_busy_timer, NULL);
        elm_run();
        elm_shutdown();
        return 0;
    }

    if (argc > 1 && argv[1][0]) msg = argv[1];
    if (argc > 2) {
        int v = atoi(argv[2]);
        if (v >= 1 && v <= 30) secs = v;
    }

    elm_init(argc, argv);
    win = elm_win_add(NULL, "7Hack Info", ELM_WIN_NOTIFICATION);
    if (!win) return 1;
    elm_win_title_set(win, "7Hack Info");
    elm_win_borderless_set(win, EINA_TRUE);
    elm_win_prop_focus_skip_set(win, EINA_TRUE);
    elm_win_alpha_set(win, EINA_TRUE);
    evas_object_move(win, 20, 336);
    evas_object_resize(win, POP_W, POP_H);

    evas = evas_object_evas_get(win);
    render_toast(msg);
    ui_premultiply_fb(g_fb, (size_t)POP_W * (size_t)POP_H);

    img = evas_object_image_add(evas);
    evas_object_image_colorspace_set(img, EVAS_COLORSPACE_ARGB8888);
    evas_object_image_alpha_set(img, EINA_TRUE);
    evas_object_image_size_set(img, POP_W, POP_H);
    evas_object_image_fill_set(img, 0, 0, POP_W, POP_H);
    evas_object_image_data_set(img, g_fb);
    evas_object_resize(img, POP_W, POP_H);
    evas_object_show(img);
    elm_win_resize_object_add(win, img);

    hit = evas_object_rectangle_add(evas);
    evas_object_color_set(hit, 0, 0, 0, 0);
    evas_object_move(hit, 0, 0);
    evas_object_resize(hit, POP_W, POP_H);
    evas_object_show(hit);
    evas_object_event_callback_add(hit, EVAS_CALLBACK_MOUSE_DOWN, on_tap, NULL);

    evas_object_show(win);
    ecore_timer_add((double)secs, on_timer, NULL);
    ecore_event_handler_add(ECORE_EVENT_KEY_DOWN, on_key, NULL);
    elm_run();
    elm_shutdown();
    return 0;
}
