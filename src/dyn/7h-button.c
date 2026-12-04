/*
 * 7h-button - Native softfp EFL floating menu trigger button for NX1 (7Hack v1.0.1).
 * Replaces vendor/bin/onscreen_key:
 *   - softfp ABI matching NX1 libc.so.6 / libelementary.so.1
 *   - executes menu script directly on tap via double-fork (never injects dummy "st key click")
 *   - placed cleanly below top swipe zone (default x=552 y=44 152x48)
 *   - long-press >= 4 s dismisses button; sleep/wake jump detected cleanly by ecore timer
 */
#define _GNU_SOURCE
#include "nx7_ui.h"
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

typedef void Evas;
typedef void Evas_Object;
typedef void Ecore_Timer;
typedef unsigned char Eina_Bool;
#define EINA_FALSE 0
#define EINA_TRUE  1
#define ELM_WIN_NOTIFICATION 11
#define EVAS_COLORSPACE_ARGB8888 0
#define EVAS_CALLBACK_MOUSE_DOWN 2
#define EVAS_CALLBACK_MOUSE_UP   3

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
Ecore_Timer *ecore_timer_add(double in, Eina_Bool (*func)(void *data), const void *data);

#define MAX_BTN_W 240
#define MAX_BTN_H 96

static uint32_t g_fb[MAX_BTN_W * MAX_BTN_H];
static int g_w = 152, g_h = 48;
static char g_label[32] = "7Hack";
static char g_script[256] = "/opt/usr/7hack/scripts/TOUCH_SWIPE.sh";
static Evas_Object *g_img = NULL;
static long g_press_ms = 0;
static long g_sleep_delta = -1;

static long now_ms(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec * 1000L + tv.tv_usec / 1000L;
}

static void render_button(int pressed)
{
    uint32_t bg = pressed ? 0xEA2D3B4EU : 0xD4101620U;
    uint32_t bd = pressed ? UI_COL_AMBER : UI_COL_CYAN;
    int ty = (g_h - (int)nx7_font_lg.ascent) / 2;
    ui_fill(g_fb, g_w, g_h, 0x00000000U);
    ui_pill_aa(g_fb, g_w, g_h, 0, 0, g_w, g_h, 10, bg, bd);
    ui_rrect_fill(g_fb, g_w, g_h, 6, 9, 4, g_h - 18, 2, UI_COL_SEL);
    ui_aa_text_center(g_fb, g_w, g_h, &nx7_font_lg, (g_w + 8) / 2, ty, g_label, UI_COL_TEXT);
    if (g_img) ui_premultiply_fb(g_fb, (size_t)g_w * (size_t)g_h);
}

static void spawn_menu_script(void)
{
    pid_t p = fork();
    if (p == 0) {
        pid_t p2 = fork();
        if (p2 == 0) {
            setsid();
            unsetenv("NX7_BOOT");
            execl("/bin/sh", "sh", g_script, (char *)NULL);
            _exit(127);
        }
        _exit(0);
    }
    if (p > 0) while (waitpid(p, NULL, 0) < 0) ;
}

static void on_mouse_down(void *d, Evas *e, Evas_Object *o, void *ev)
{
    (void)d; (void)e; (void)o; (void)ev;
    g_press_ms = now_ms();
    render_button(1);
    if (g_img) evas_object_image_data_update_add(g_img, 0, 0, g_w, g_h);
}

static void on_mouse_up(void *d, Evas *e, Evas_Object *o, void *ev)
{
    long held = now_ms() - g_press_ms;
    (void)d; (void)e; (void)o; (void)ev;
    render_button(0);
    if (g_img) evas_object_image_data_update_add(g_img, 0, 0, g_w, g_h);
    if (held >= 4000) {
        elm_exit();
        return;
    }
    if (g_press_ms > 0) spawn_menu_script();
    g_press_ms = 0;
}

static Eina_Bool on_tick(void *data)
{
    (void)data;
    if (ui_woke_from_suspend(&g_sleep_delta)) {
        /* Camera resumed from sleep: exit cleanly so 7h-keys wake runner restarts fresh */
        elm_exit();
        return 0;
    }
    return 1;
}

int main(int argc, char **argv)
{
    int x = 552, y = 44;
    Evas_Object *win, *hit;
    Evas *evas;

    if (argc > 1 && !strcmp(argv[1], "--probe")) {
        int rc = elm_init(argc, argv);
        printf("efl_probe=%d ver=%s\n", rc, NX7_VERSION);
        elm_shutdown();
        return 0;
    }
    if (argc >= 3 && !strcmp(argv[1], "--test-render")) {
        render_button(0);
        if (ui_write_ppm(argv[2], g_fb, g_w, g_h) < 0) return 1;
        printf("button_render_ok out=%s size=%dx%d\n", argv[2], g_w, g_h);
        return 0;
    }

    if (argc > 1 && argv[1][0]) snprintf(g_label, sizeof g_label, "%s", argv[1]);
    if (argc > 2 && argv[2][0]) snprintf(g_script, sizeof g_script, "%s", argv[2]);
    if (argc > 4) { x = atoi(argv[3]); y = atoi(argv[4]); }
    if (argc > 6) {
        int w = atoi(argv[5]), h = atoi(argv[6]);
        if (w >= 64 && w <= MAX_BTN_W) g_w = w;
        if (h >= 28 && h <= MAX_BTN_H) g_h = h;
    }

    ui_woke_from_suspend(&g_sleep_delta);

    elm_init(argc, argv);
    win = elm_win_add(NULL, "7HackBtn", ELM_WIN_NOTIFICATION);
    if (!win) return 1;
    elm_win_title_set(win, "7HackBtn");
    elm_win_borderless_set(win, EINA_TRUE);
    elm_win_prop_focus_skip_set(win, EINA_TRUE);
    elm_win_alpha_set(win, EINA_TRUE);
    evas_object_move(win, x, y);
    evas_object_resize(win, g_w, g_h);

    evas = evas_object_evas_get(win);
    render_button(0);
    ui_premultiply_fb(g_fb, (size_t)g_w * (size_t)g_h);

    g_img = evas_object_image_add(evas);
    evas_object_image_colorspace_set(g_img, EVAS_COLORSPACE_ARGB8888);
    evas_object_image_alpha_set(g_img, EINA_TRUE);
    evas_object_image_size_set(g_img, g_w, g_h);
    evas_object_image_fill_set(g_img, 0, 0, g_w, g_h);
    evas_object_image_data_set(g_img, g_fb);
    evas_object_resize(g_img, g_w, g_h);
    evas_object_show(g_img);
    elm_win_resize_object_add(win, g_img);

    hit = evas_object_rectangle_add(evas);
    evas_object_color_set(hit, 0, 0, 0, 0);
    evas_object_move(hit, 0, 0);
    evas_object_resize(hit, g_w, g_h);
    evas_object_show(hit);
    evas_object_event_callback_add(hit, EVAS_CALLBACK_MOUSE_DOWN, on_mouse_down, NULL);
    evas_object_event_callback_add(hit, EVAS_CALLBACK_MOUSE_UP, on_mouse_up, NULL);

    evas_object_show(win);
    ecore_timer_add(1.0, on_tick, NULL);
    elm_run();
    elm_shutdown();
    return 0;
}
