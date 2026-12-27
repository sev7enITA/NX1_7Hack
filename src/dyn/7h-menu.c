/*
 * 7Hack full-screen EFL menu and read-only status panel for Samsung NX1.
 * Persistent left category rail + Home quick-launch view + dual-path touch
 * arbiter (raw Melfas MT evdev + Evas pointer/multi-touch) + location/touch
 * telemetry for 7h-touch-session supervision.
 */
#define _GNU_SOURCE
#include "nx7_ui.h"
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef SYN_DROPPED
#define SYN_DROPPED 3
#endif
#ifndef ABS_MT_SLOT
#define ABS_MT_SLOT 0x2f
#endif
#ifndef EVIOCGMTSLOTS
#define EVIOCGMTSLOTS(len) _IOC(_IOC_READ, 'E', 0x0a, len)
#endif

typedef void Evas;
typedef void Evas_Object;
typedef void Ecore_Timer;
typedef void Ecore_Event_Handler;
typedef unsigned char Eina_Bool;
#define EINA_FALSE 0
#define EINA_TRUE  1
#define ELM_WIN_DIALOG_BASIC 1
#define EVAS_COLORSPACE_ARGB8888 0
#define EVAS_CALLBACK_MOUSE_DOWN 2
#define EVAS_CALLBACK_MOUSE_UP   3
#define EVAS_CALLBACK_MOUSE_MOVE 4
#define EVAS_CALLBACK_MULTI_DOWN 6
#define EVAS_CALLBACK_MULTI_UP   7
#define EVAS_CALLBACK_MULTI_MOVE 8

typedef struct {
    int device;
    double radius, radius_x, radius_y;
    double pressure, angle;
    struct { int x, y; } output;
    struct { int x, y; } canvas;
} nx7_evas_multi_t;

int          elm_init(int argc, char **argv);
void         elm_run(void);
void         elm_exit(void);
int          elm_shutdown(void);
Evas_Object *elm_win_add(Evas_Object *parent, const char *name, int type);
void         elm_win_title_set(Evas_Object *obj, const char *title);
void         elm_win_borderless_set(Evas_Object *obj, Eina_Bool borderless);
void         elm_win_activate(Evas_Object *obj);
void         elm_win_raise(Evas_Object *obj);
void         elm_win_resize_object_add(Evas_Object *obj, Evas_Object *subobj);
Evas        *evas_object_evas_get(const Evas_Object *obj);
Evas_Object *evas_object_image_add(Evas *e);
void         evas_object_image_colorspace_set(Evas_Object *obj, int cspace);
void         evas_object_image_size_set(Evas_Object *obj, int w, int h);
void         evas_object_image_fill_set(Evas_Object *obj, int x, int y, int w, int h);
void         evas_object_image_alpha_set(Evas_Object *obj, Eina_Bool has_alpha);
void         evas_object_image_data_set(Evas_Object *obj, void *data);
void         evas_object_image_data_update_add(Evas_Object *obj, int x, int y, int w, int h);
void         evas_object_move(Evas_Object *obj, int x, int y);
void         evas_object_resize(Evas_Object *obj, int w, int h);
void         evas_object_show(Evas_Object *obj);
void         evas_object_hide(Evas_Object *obj);
void         evas_object_focus_set(Evas_Object *obj, Eina_Bool focus);
void         evas_object_event_callback_add(Evas_Object *obj, int type,
                                            void (*func)(void *d, Evas *e, Evas_Object *o, void *ev),
                                            const void *data);
void         evas_pointer_canvas_xy_get(const Evas *e, int *x, int *y);
Ecore_Timer         *ecore_timer_add(double in, Eina_Bool (*func)(void *data), const void *data);
Ecore_Event_Handler *ecore_event_handler_add(int type, Eina_Bool (*func)(void *d, int t, void *ev), const void *data);
extern int ECORE_EVENT_KEY_DOWN;

#define SCR_W         720
#define SCR_H         480
#define TOP_H         54
#define BOT_Y         420
#define RAIL_X        8
#define RAIL_Y        59
#define RAIL_W        142
#define RAIL_SPAN     361
#define PANE_X        162
#define PANE_W        534
#define GRID_X        16
#define GRID_Y        65
#define GRID_W        338
#define GRID_H        78
#define GRID_DX       350
#define GRID_DY       88
#define ROW_H         88
#define STATUS_FIELDS 16
#define MAX_CATS      8
#define MAX_GRPS      8
#define MAX_ITEMS     16
#define VIS_ROWS      4
#define HOME_COUNT    4
#define MAX_SLOTS     32

enum {
    ACT_NONE = 0,
    ACT_UP,
    ACT_DOWN,
    ACT_LEFT,
    ACT_RIGHT,
    ACT_DIAL_UP,
    ACT_DIAL_DOWN,
    ACT_OK,
    ACT_HELP,
    ACT_EXIT
};

enum { NAV_TOUCH = 2, NAV_TOUCH_SCROLL = 3 };

enum {
    OWNER_PENDING = 0,
    OWNER_RAW     = 1,
    OWNER_EVAS    = 2,
    OWNER_MULTI   = 3
};

enum {
    HIT_NONE = 0,
    HIT_HELP_DISMISS,
    HIT_STATUS_OVERVIEW,
    HIT_STATUS_HARDWARE,
    HIT_FOOTER_BACK,
    HIT_FOOTER_UP,
    HIT_FOOTER_DOWN,
    HIT_FOOTER_CLOSE,
    HIT_FOOTER_OPEN_GUIDE,
    HIT_RAIL_BASE = 100,
    HIT_HOME_BASE = 200,
    HIT_GRP_BASE  = 300,
    HIT_ITEM_BASE = 400
};

typedef struct {
    char label[40];
    char hint[96];
    char script[96];
    int  is_chk;
    int  enabled;
} menu_item_t;

typedef struct {
    char name[28];
    menu_item_t items[MAX_ITEMS];
    int nitems;
} menu_grp_t;

typedef struct {
    char key[16];
    char short_label[12];
    char full_title[32];
    int  icon_id;
    uint32_t color;
    menu_grp_t grps[MAX_GRPS];
    int ngrps;
} menu_cat_t;

typedef struct {
    const char *title;
    const char *hint;
    const char *cat_key;
    const char *grp_name;
    const char *script;
} home_shortcut_t;

typedef struct {
    int down;
    int dragged;
    int moved_far;
    int in_pane;
    int start_x;
    int start_y;
    int anchor_y;
    int down_hit;
} touch_stream_t;

typedef struct {
    int x;
    int y;
    int have_x;
    int have_y;
} mt_slot_t;

static const home_shortcut_t HOME_CARDS[HOME_COUNT] = {
    { "Mods",          "Camera, display and power",          "MODS",  NULL,           NULL        },
    { "Video",         "Scopes, guides and recording tools", "VIDEO", NULL,           NULL        },
    { "JPEG Stack",    "Capture and merge frames",           "SHOOT", "JPEG Stack",   NULL        },
    { "Camera Status", "Battery, storage and hardware",      "SYS",   "Status & Log", "status.sh" }
};

static struct {
    menu_cat_t cats[MAX_CATS];
    int ncats;
    int cur_cat;
    int home_sel;
    int cur_grp;
    int grp_scroll;
    int cur_item;
    int scroll_top;
    int active_col; /* 0=Home, 1=Category groups, 2=Group actions */
    char scripts_dir[256];
    char status_msg[128];
    char busy_msg[128];
    char last_location[128];
    long last_busy_chk_ms;
    uint32_t fb[SCR_W * SCR_H];
    Evas_Object *win;
    Evas_Object *img;
    int lock_fd;
    int ev_fds[4];
    int n_evfds;
    int touch_fd;
    char touch_dev[64];
    int touch_owner;
    unsigned int raw_frames;
    unsigned int evas_down;
    unsigned int evas_up;
    unsigned int taps;
    unsigned int multi_down;
    unsigned int multi_up;
    int touch_dirty;
    int cur_slot;
    int tracked_slot;
    int raw_new_contact;
    uint32_t active_slots;
    uint32_t ignored_slots;
    int syn_dropped;
    mt_slot_t slots[MAX_SLOTS];
    int multi_fingers;
    int multi_dev;
    touch_stream_t streams[4];
    int touch_dragged;
    long start_ms;
    long sleep_delta_ms;
    int last_act;
    int last_act_src;
    long last_act_ms;
    int headless;
    int exited;
    int nav_steps;
    int show_help;
    int status_mode;
    int status_page;
    const char *status_values[STATUS_FIELDS];
} UI;

static void render_ui(void);
static void nav_action(int act, int src);
static void activate_current_item(void);

static const char *owner_name(int owner)
{
    switch (owner) {
    case OWNER_RAW:   return "raw";
    case OWNER_EVAS:  return "evas";
    case OWNER_MULTI: return "multi";
    default:          return "pending";
    }
}

static void write_location(const char *phase)
{
    char line[128];
    FILE *f;

    if (UI.headless || UI.lock_fd < 0 || !phase) return;

    if (UI.status_mode) {
        snprintf(line, sizeof line, "%s Status/none/none", phase);
    } else if (UI.active_col == 0 || UI.ncats <= 0) {
        snprintf(line, sizeof line, "%s Home/none/none", phase);
    } else {
        const menu_cat_t *c = &UI.cats[UI.cur_cat];
        const menu_grp_t *g = (c->ngrps > 0) ? &c->grps[UI.cur_grp] : NULL;
        const char *gname = g ? g->name : "none";
        const char *iname = "none";
        if (UI.active_col == 2 && g && g->nitems > 0) {
            iname = g->items[UI.cur_item].label;
        }
        snprintf(line, sizeof line, "%s %s/%s/%s", phase, c->key, gname, iname);
    }

    if (!strcmp(UI.last_location, line)) return;
    f = fopen("/tmp/7h-menu.location.new", "w");
    if (!f) return;
    fprintf(f, "%s\n", line);
    if (fclose(f) == 0 && rename("/tmp/7h-menu.location.new", "/tmp/7h-menu.location") == 0) {
        snprintf(UI.last_location, sizeof UI.last_location, "%s", line);
    }
}

static void flush_touch_telemetry(int force)
{
    FILE *f;
    if (UI.headless || UI.lock_fd < 0) return;
    if (!force && !UI.touch_dirty) return;

    f = fopen("/tmp/7h-menu.touch.new", "w");
    if (!f) return;
    fprintf(f, "pid=%d owner=%s raw_frames=%u evas_down=%u evas_up=%u taps=%u multi_down=%u multi_up=%u dev=%s\n",
            (int)getpid(), owner_name(UI.touch_owner),
            UI.raw_frames, UI.evas_down, UI.evas_up, UI.taps,
            UI.multi_down, UI.multi_up,
            UI.touch_dev[0] ? UI.touch_dev : "none");
    if (fclose(f) == 0 && rename("/tmp/7h-menu.touch.new", "/tmp/7h-menu.touch") == 0) {
        UI.touch_dirty = 0;
    }
}

static const char *busy_file_path(void)
{
    const char *bf = getenv("SEVENH_BUSY_FILE");
    return (bf && *bf) ? bf : "/tmp/7h-busy";
}

static int read_busy_pid(const char *path, long *start_out, char *lbl_out, size_t lblsz,
                         char *stg_out, size_t stgsz)
{
    FILE *f = fopen(path, "r");
    char line[256];
    int pid = 0;
    long start = 0;
    if (lbl_out && lblsz) lbl_out[0] = 0;
    if (stg_out && stgsz) stg_out[0] = 0;
    if (!f) return 0;
    while (fgets(line, sizeof line, f)) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
        if (!strncmp(line, "PID=", 4)) pid = atoi(line + 4);
        else if (!strncmp(line, "START=", 6)) start = atol(line + 6);
        else if (!strncmp(line, "LABEL=", 6) && lbl_out && lblsz) snprintf(lbl_out, lblsz, "%.63s", line + 6);
        else if (!strncmp(line, "STAGE=", 6) && stg_out && stgsz) snprintf(stg_out, stgsz, "%.63s", line + 6);
    }
    fclose(f);
    if (start_out) *start_out = start;
    return pid;
}

static int read_busy_banner(char *out, size_t outsz)
{
    const char *bf = busy_file_path();
    long start = 0;
    char lbl[64], stg[64];
    int pid = read_busy_pid(bf, &start, lbl, sizeof lbl, stg, sizeof stg);
    long el;
    out[0] = 0;
    if (pid <= 1) {
        unlink(bf);
        return 0;
    }
    if (kill((pid_t)pid, 0) != 0 && errno == ESRCH) {
        unlink(bf);
        return 0;
    }
    el = (start > 0 && (long)time(NULL) >= start) ? ((long)time(NULL) - start) : 0;
    snprintf(out, outsz, "BUSY: %s - %s (%lds)",
             lbl[0] ? lbl : "Job", stg[0] ? stg : "Running", el);
    return 1;
}

static long now_ms(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec * 1000L + tv.tv_usec / 1000L;
}

static uint32_t cat_color_for(const char *key, int idx)
{
    if (!strcasecmp(key, "MODS"))  return UI_CAT_MODS;
    if (!strcasecmp(key, "SHOOT")) return UI_CAT_SHOOT;
    if (!strcasecmp(key, "VIDEO")) return UI_CAT_VIDEO;
    if (!strcasecmp(key, "FOCUS")) return UI_CAT_FOCUS;
    if (!strcasecmp(key, "LOOK"))  return UI_CAT_LOOK;
    if (!strcasecmp(key, "DISP"))  return UI_CAT_DISP;
    if (!strcasecmp(key, "CONN"))  return UI_CAT_CONN;
    if (!strcasecmp(key, "SYS"))   return UI_CAT_SYS;
    static const uint32_t pal[8] = {
        UI_CAT_MODS, UI_CAT_SHOOT, UI_CAT_VIDEO, UI_CAT_FOCUS,
        UI_CAT_LOOK, UI_CAT_DISP,  UI_CAT_CONN,  UI_CAT_SYS
    };
    return pal[idx & 7];
}

static int icon_for_key(const char *key, int idx)
{
    if (!strcasecmp(key, "MODS"))  return 0;
    if (!strcasecmp(key, "SHOOT")) return 1;
    if (!strcasecmp(key, "VIDEO")) return 2;
    if (!strcasecmp(key, "FOCUS")) return 3;
    if (!strcasecmp(key, "LOOK"))  return 4;
    if (!strcasecmp(key, "DISP"))  return 5;
    if (!strcasecmp(key, "CONN"))  return 6;
    if (!strcasecmp(key, "SYS"))   return 7;
    return idx & 7;
}

static void trim_cr(char *s)
{
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '\t')) {
        s[--n] = 0;
    }
}

static void script_base_name(const char *cmd, char *out, size_t sz)
{
    size_t i = 0;
    while (cmd[i] && cmd[i] != ' ' && cmd[i] != '\t' && i + 1 < sz) {
        out[i] = cmd[i];
        i++;
    }
    out[i] = 0;
}

static int query_chk_enabled(const char *script)
{
    char base[64], p[512];
    script_base_name(script, base, sizeof base);
    snprintf(p, sizeof p, "%s/auto/%s", UI.scripts_dir, base);
    return access(p, X_OK) == 0 ? 1 : 0;
}

static void refresh_chk_states(void)
{
    int c, g, i;
    for (c = 0; c < UI.ncats; c++) {
        for (g = 0; g < UI.cats[c].ngrps; g++) {
            for (i = 0; i < UI.cats[c].grps[g].nitems; i++) {
                menu_item_t *it = &UI.cats[c].grps[g].items[i];
                if (it->is_chk) it->enabled = query_chk_enabled(it->script);
            }
        }
    }
}

static int parse_menu(const char *cfg_path)
{
    FILE *fp = fopen(cfg_path, "r");
    char line[320];
    if (!fp) return -1;
    UI.ncats = 0;
    while (fgets(line, sizeof line, fp)) {
        char *f1, *f2, *f3, *f4, *f5;
        trim_cr(line);
        if (!line[0] || line[0] == '#') continue;
        f1 = strtok(line, "|");
        f2 = strtok(NULL, "|");
        f3 = strtok(NULL, "|");
        f4 = strtok(NULL, "|");
        f5 = strtok(NULL, "|");
        if (!f1 || !f2) continue;

        if (!strcmp(f1, "cat")) {
            if (UI.ncats >= MAX_CATS) continue;
            menu_cat_t *c = &UI.cats[UI.ncats];
            memset(c, 0, sizeof *c);
            snprintf(c->key, sizeof c->key, "%s", f2);
            snprintf(c->short_label, sizeof c->short_label, "%s", f3 ? f3 : f2);
            snprintf(c->full_title, sizeof c->full_title, "%s", f4 ? f4 : (f3 ? f3 : f2));
            c->color = cat_color_for(c->key, UI.ncats);
            c->icon_id = icon_for_key(c->key, UI.ncats);
            UI.ncats++;
        } else if (!strcmp(f1, "grp")) {
            if (UI.ncats <= 0) continue;
            menu_cat_t *c = &UI.cats[UI.ncats - 1];
            if (c->ngrps >= MAX_GRPS) continue;
            menu_grp_t *g = &c->grps[c->ngrps++];
            memset(g, 0, sizeof *g);
            snprintf(g->name, sizeof g->name, "%s", f2);
        } else if (!strcmp(f1, "chk") || !strcmp(f1, "act")) {
            if (UI.ncats <= 0 || !f3) continue;
            menu_cat_t *c = &UI.cats[UI.ncats - 1];
            if (c->ngrps <= 0) continue;
            menu_grp_t *g = &c->grps[c->ngrps - 1];
            if (g->nitems >= MAX_ITEMS) continue;
            menu_item_t *it = &g->items[g->nitems++];
            memset(it, 0, sizeof *it);
            snprintf(it->label, sizeof it->label, "%s", f2);
            snprintf(it->script, sizeof it->script, "%s", f3);
            snprintf(it->hint, sizeof it->hint, "%s", f4 ? f4 : (f5 ? f5 : ""));
            it->is_chk = !strcmp(f1, "chk");
            if (it->is_chk) it->enabled = query_chk_enabled(it->script);
        }
    }
    fclose(fp);
    return UI.ncats > 0 ? 0 : -1;
}

static void clamp_nav(void)
{
    menu_cat_t *c;
    menu_grp_t *g;
    if (UI.home_sel < 0) UI.home_sel = 0;
    if (UI.home_sel >= HOME_COUNT) UI.home_sel = HOME_COUNT - 1;
    if (UI.ncats <= 0) return;
    if (UI.cur_cat < 0) UI.cur_cat = 0;
    if (UI.cur_cat >= UI.ncats) UI.cur_cat = UI.ncats - 1;
    c = &UI.cats[UI.cur_cat];
    if (c->ngrps <= 0) {
        UI.cur_grp = 0;
        UI.grp_scroll = 0;
        UI.cur_item = 0;
        UI.scroll_top = 0;
        return;
    }
    if (UI.cur_grp < 0) UI.cur_grp = 0;
    if (UI.cur_grp >= c->ngrps) UI.cur_grp = c->ngrps - 1;
    if (UI.cur_grp < UI.grp_scroll) UI.grp_scroll = UI.cur_grp;
    if (UI.cur_grp >= UI.grp_scroll + VIS_ROWS) UI.grp_scroll = UI.cur_grp - VIS_ROWS + 1;
    if (UI.grp_scroll > c->ngrps - VIS_ROWS) UI.grp_scroll = c->ngrps - VIS_ROWS;
    if (UI.grp_scroll < 0) UI.grp_scroll = 0;

    g = &c->grps[UI.cur_grp];
    if (g->nitems <= 0) { UI.cur_item = 0; UI.scroll_top = 0; return; }
    if (UI.cur_item < 0) UI.cur_item = 0;
    if (UI.cur_item >= g->nitems) UI.cur_item = g->nitems - 1;
    if (UI.cur_item < UI.scroll_top) UI.scroll_top = UI.cur_item;
    if (UI.cur_item >= UI.scroll_top + VIS_ROWS) UI.scroll_top = UI.cur_item - VIS_ROWS + 1;
    if (UI.scroll_top > g->nitems - VIS_ROWS) UI.scroll_top = g->nitems - VIS_ROWS;
    if (UI.scroll_top < 0) UI.scroll_top = 0;
}

typedef struct {
    const char *prefix;
    const char *text;
} help_entry_t;

static const help_entry_t HELP_TABLE[] = {
    { "superres.sh",
      "JPEG STACK AND UPSCALE (1X / 1.4X / 2X)\n"
      "Aligns and blends multiple JPEGs. Upscaled dimensions depend on the input. This mode does not move the sensor when taking photos.\n"
      "Use JPEG or RAW+JPEG. For Shoot & Stack, select a trigger and press S2 or wait for the countdown. Stop Active Job cancels a registered sequence.\n"
      "Outputs are separate JPEGs in DCIM/1017HACK. Compare detail against one source frame at the same output size." },
    { "panorama.sh",
      "SOCIAL JPEG & PANORAMA CROPS (DCIM/1017HACK)\n"
      "Crops the latest camera JPEG into Square 1:1, Portrait 4:5, Story 9:16, Wide 16:9, XPan 65:24, or 2.39:1 without modifying the original DCIM photo.\n"
      "Rotated full-resolution JPEGs automatically fall back to half-resolution DCT decode if full decode would exceed the 64 MiB camera budget." },
    { "cliprate.sh",
      "LAST MP4 BITRATE INSPECTOR (7h-cliprate)\n"
      "Reads the ISO BMFF moov/mvhd duration and file size of the newest .MP4 in DCIM and shows the whole-file average Mb/s and duration in seconds.\n"
      "Finish recording first so the camera has finalized the MP4 container." },
    { "viewer.sh",
      "NATIVE SD FILE BROWSER & MEDIA VIEWER (7h-viewer)\n"
      "What it does: Explores 7Hack outputs (DCIM/1017HACK), full DCIM, and entire SD storage including hidden files/folders (.*), sorted newest-first by default.\n"
      "Controls: UP/DN or Dials scroll | LEFT/RIGHT scope (7HACK/DCIM/ALL SD) | FN filter (ALL/IMG/SR/LUT/VID/TXT/HID) | OK open/2x zoom | DEL delete." },
    { "trigger_mode.sh",
      "SHOOTING TRIGGER MODE (SHUTTER S2 / 5s COUNTDOWN)\n"
      "What it does: Selects whether shooting tools wait for your physical Shutter S2 press (default, with automatic 5s countdown fallback) or run a 5..4..3..2..1 countdown." },
    { "ghost.sh off",
      "TURN GHOST OVERLAY OFF\n"
      "What it does: Stops the active semi-transparent Live View reference overlay (Ghost / Onion-Skin) and restores an unobstructed screen.\n"
      "How to use: Press OK to dismiss any Ghost Full or Panorama Edge overlay." },
    { "ghost.sh full",
      "GHOST OVERLAY - FULL FRAME (ONION-SKIN 38%)\n"
      "What it does: Freezes the current Live View frame at 38% opacity with corner brackets + crosshair to re-align shots accurately.\n"
      "How to use: 1) Frame Shot 1 & shoot normally. 2) Run Ghost Full while framed (1s delay), move subject/camera, align to the ghost & shoot Shot 2!\n"
      "Great for double exposures, stop-motion, before/after & macro alignment." },
    { "ghost.sh",
      "GHOST OVERLAY - PANORAMA / MOSAIC EDGE (45%)\n"
      "What it does: Copies 30% of your frame edge onto the opposite side of the LCD so you can stitch high-res 60-100+ MP optical panoramas.\n"
      "How to use: 1) Shoot Frame 1. 2) Pick Right / Left / Down guide. 3) Rotate camera until the live scene matches the 30% ghost edge, then shoot Frame 2.\n"
      "Press Ghost Overlay Off when your panorama sequence is done." },
    { "jpeg_comp.sh recompress",
      "RE-ENCODE LATEST DCIM JPEG\n"
      "What it does: Re-encodes your newest DCIM photo at the chosen JPEG compression level (Q100 4:4:4, Q96 4:4:4, Q88 4:2:2, or Q75 4:2:0).\n"
      "How to use: Press OK after shooting. Runs streaming (<12MB RAM) and saves a new copy to DCIM/1017HACK/JPGQ*.JPG without overwriting the original." },
    { "jpeg_comp.sh",
      "JPEG QUALITY & CHROMA SUBSAMPLING (4 MODES)\n"
      "What it does: Configures both Samsung capture quality and 7Hack's libjpeg.so.8 output encoder:\n"
      " - None: Q100 + 4:4:4 full chroma + RAW+SuperFine (zero chroma loss)\n"
      " - Low (default): Q96 + 4:4:4 + SuperFine\n"
      " - Med: Q88 + 4:2:2 + Fine   |   High: Q75 + 4:2:0 + Normal (smallest size)." },
    { "precision_af.sh",
      "EXPERIMENTAL CONTRAST AF\n"
      "Sweeps an electronically controlled lens and measures live-view contrast in a fixed center or upper region.\n"
      "Upper-zone mode uses geometry alone. Aim the region at the subject and confirm focus on the LCD." },
    { "focus_trap.sh",
      "FOCUS TRAP (AUTO CATCH-AF SHUTTER)\n"
      "What it does: Calibrates focus contrast threshold then watches the center zone, firing the shutter automatically the instant a moving subject enters focus.\n"
      "How to use: Pre-focus on the target spot (e.g. perch or finish line), start Focus Trap, wait hands-off. Camera shoots cleanly when sharpness spikes." },
    { "rack_ease.sh",
      "CINEMA S-CURVE RACK FOCUS (A -> B)\n"
      "What it does: Drives the lens motor between saved Point A and Point B with smooth cubic Hermite ease-in / ease-out acceleration (2.5s or 5.0s).\n"
      "How to use: Save Focus Point A and Point B first in A/B Memory, start video REC if desired, then trigger Cinema Rack Ease A->B." },
    { "rack.sh",
      "LINEAR RACK FOCUS (A -> B)\n"
      "What it does: Smoothly pulls lens focus at constant speed between Focus Point A and Point B.\n"
      "How to use: Save A & B under Focus & AF > A/B Memory first, then press OK here to pull focus between them." },
    { "focus_smart_stack.sh",
      "SMART A -> B AUTO FOCUS STACK\n"
      "What it does: Reads your saved Focus Points A and B, steps the lens evenly across 7 or 11 planes, shoots each plane, and merges them in-camera.\n"
      "How to use: 1) Focus nearest point -> Set Focus Point A. 2) Focus farthest point -> Set Focus Point B. 3) Keep camera steady and run Smart Stack!\n"
      "Output: Final deep-DOF JPEG saved to DCIM/1017HACK/FMRG*.JPG." },
    { "focus_bracket.sh",
      "FOCUS BRACKET AUTO CAPTURE\n"
      "What it does: Captures a sequence of shots while advancing lens focus step-by-step away from the starting position.\n"
      "How to use: Focus on the front edge of your subject (MF/SAF) and press OK; combine later with Focus Merge (JPEG) or desktop software." },
    { "focus_stack.sh",
      "FOCUS STACK CLASSIC GUI\n"
      "What it does: Launches the upstream step-based touch bracketing helper.\n"
      "Tip: For guided A-to-B span + automatic in-camera merging, prefer Smart A->B Auto-Stack in the same group." },
    { "focus_merge.sh",
      "IN-CAMERA FOCUS MERGE (3x3 LAPLACIAN)\n"
      "What it does: Reads your latest bracketed JPEGs from DCIM and blends the sharpest pixels per region (<1.5MB RAM).\n"
      "How to use: Shoot a focus bracket first, then press OK here. Merged output is written to DCIM/1017HACK/FMRG*.JPG." },
    { "focus_mem.sh",
      "FOCUS MEMORY PRESETS (INF / A / B)\n"
      "What it does: Stores or recalls exact lens encoder positions for Infinity (INF), Near Point A, and Far Point B.\n"
      "How to use: Focus manually or via AF, pick 'Set Focus Point A/B/INF', then use 'Go to Focus' or Rack / Smart Stack anytime." },
    { "focus_pos.sh",
      "READ CURRENT LENS FOCUS POSITION\n"
      "What it does: Queries the RTOS lens encoder (`st cap iq af pos`) and shows the numeric step count on screen." },
    { "focus_buttons.sh",
      "FLOATING A / B FOCUS TOUCH BUTTONS\n"
      "What it does: Opens compact on-screen A/B focus pull touch buttons for quick cinema shifts on LCD." },
    { "starry_af.sh",
      "STARRY-SKY ASTRO AUTOFOCUS\n"
      "What it does: Sweeps the lens around infinity measuring pinpoint star energy in Live View and locks the sharpest focus step.\n"
      "How to use: Point at bright stars with lens near infinity (MF), keep tripod steady, press OK and wait ~4 seconds." },
    { "lut_develop.sh preview",
      "PREVIEW LATEST JPEG WITH SELECTED LOOK\n"
      "What it does: Renders a 960px comparison preview and opens 7Hack Viewer in BEFORE/AFTER mode without modifying your original DCIM JPEG.\n"
      "Controls: Toggle BEFORE/AFTER on screen or press MENU / half-shutter to return." },
    { "lut_develop.sh develop",
      "DEVELOP FULL-SIZE JPEG COPY\n"
      "What it does: Applies the selected look to your latest DCIM JPEG via atomic temporary write and saves a separate copy in DCIM/1017HACK/." },
    { "lut_develop.sh select",
      "SELECT POST-CAPTURE JPEG LOOK\n"
      "What it does: Stores the active LUT preset for Preview Latest JPEG and Develop Latest JPEG Copy (leaves live view untouched)." },
    { "lut_develop.sh",
      "JPEG LOOKS\n"
      "1. Select a look. Shoot a JPEG or RAW+JPEG with the Samsung shutter.\n"
      "2. After the SD light clears, Preview Latest JPEG compares the original and the look. Tap the image or press OK. Close with MENU or a half-press.\n"
      "3. Develop Latest JPEG Copy saves the look to a new JPEG in DCIM/1017HACK. Browse LUT Copies opens it." },
    { "native_look.sh",
      "SAMSUNG PICTURE WIZARD\n"
      "In Samsung shooting mode use MENU > Shooting > Picture Wizard. Compare Standard and Classic with Smart Filter off.\n"
      "Log Samsung Look records the native style and AF lamp preference for diagnosis." },
    { "lut3d_probe.sh",
      "HARDWARE 3D-LUT PROBE (libudd5.so)\n"
      "What it does: Runs a read-only probe of DRIMe V libudd5.so and verifies all installed 17^3 .cube LUT files on the SD card." },
    { "scopes.sh",
      "REAL-TIME VIDEO & EXPOSURE SCOPES\n"
      "What it does: Overlays live DP PPU scopes over rear LCD: Waveform, RGB Parade, False Color IRE map, Clipping Zebras, Dual-Color Optical Peaking + Sharpness Bar, or Histogram.\n"
      "How to use: Requires rear LCD active. Pick 'Turn Scopes Off' / 'Turn Focus HUD Off' when finished." },
    { "ettr.sh",
      "ETTR EXPOSURE ESTIMATE\n"
      "Estimates highlight headroom from live view and suggests an adjustment in 1/3-EV clicks.\n"
      "Adjust the dial yourself and check clipping in the recorded image." },
    { "motion_capture.sh",
      "MOTION-TRAP AUTO SHUTTER\n"
      "What it does: Builds an EMA background model of the center ROI and fires the shutter automatically whenever a moving subject enters.\n"
      "How to use: Put NX1 on tripod/surface, frame the zone (e.g. bird feeder or doorway) and press OK." },
    { "precapture.sh",
      "LIVE-VIEW BUFFER WITH MANUAL SAVE\n"
      "Keeps up to 10 preview JPEGs in RAM. Choose Save Buffered Frames to copy them onto the SD.\n"
      "This buffer uses preview frames and is not tied to the shutter." },
    { "film_mode.sh",
      "DISABLE SAMSUNG QUICK VIEW\n"
      "Saves the original setting before requesting Quick View off. Choose Restore Samsung Quick View to restore it." },
    { "live_composite.sh",
      "JPEG LIGHTEN BLEND\n"
      "Combines the brightest pixels from recent JPEGs. Shoot the sequence first." },
    { "live_nd.sh",
      "JPEG FRAME AVERAGE\n"
      "Averages recent JPEGs to blend movement. Shoot a steady sequence first. The result is a separate JPEG in DCIM/1017HACK." },
    { "live_gnd.sh",
      "JPEG HORIZON BLEND\n"
      "Blends two recent JPEGs using a feathered horizon. Shoot the bright and dark frames first." },
    { "astro_stack.sh",
      "ASTRO STACK + DARK-FRAME SUBTRACTION\n"
      "What it does: Subtracts a dark master frame and runs outlier-clipped averaging across sky frames (saves to DCIM/1017HACK/ASTR*.JPG).\n"
      "How to use: Shoot 1 lens-cap dark frame -> 'Set Last as Dark Frame', then shoot sky frames and run Astro Stack!" },
    { "bulb.sh",
      "BULB TIMER\n"
      "Select M and BULB on the camera. The timer starts after a 5-second countdown.\n"
      "Stop Active Job requests release of the keys held by the job." },
    { "hdr.sh",
      "SAMSUNG AE BRACKET TRIGGER\n"
      "Select AE Bracket in the Samsung drive menu first. The timer issues shutter requests and keeps the selected drive mode.\n"
      "Use Stop Active Job to cancel the sequence." },
    { "intervalometer.sh",
      "SIMPLE INTERVALOMETER\n"
      "What it does: Captures N still frames at fixed intervals using the camera shutter command." },
    { "timelapse_adv.sh",
      "ADVANCED TIME-LAPSE / BATCH CLIPS (mod_lapse)\n"
      "What it does: Interactive touch intervalometer supporting smooth EV ramping and sequential video clip bursts." },
    { "holygrail.sh",
      "HOLY-GRAIL SUNSET / SUNRISE LV RAMP\n"
      "What it does: Continuously meters Live View brightness and ramps Tv shutter speed (0x310) smoothly with hysteresis during dusk/dawn.\n"
      "Logs full EV/Tv CSV telemetry on SD card." },
    { "bitrate.sh",
      "H.265 VIDEO BITRATE UNLOCKER & BENCHMARK\n"
      "What it does: Patches libmmutil_movie bitrate caps in RAM only (zero rootfs writes):\n"
      " - 4K Master 200M: 200 / 180 / 120 Mbps   |   FHD 120p: 160 / 180 / 110 Mbps\n"
      " - NX-KS2 Caps: 160 / 180 / 90 Mbps     |   Stock: 80 / 60 / 50 Mbps\n"
      "Run 'SD Write Benchmark' first to measure your card's real Mbps!" },
    { "norec.sh",
      "REMOVE 29:59 VIDEO RECORDING LIMIT\n"
      "What it does: Sets prefman 0x306d to remove Samsung's 29:59 continuous clip timer (respect SD filesystem/thermal limits)." },
    { "nolens.sh",
      "RELEASE WITHOUT ELECTRONIC LENS\n"
      "What it does: Sets prefman 0x3071 so shutter and video REC work with vintage manual lenses or dumb adapters." },
    { "bbaf.sh",
      "BACK-BUTTON AUTOFOCUS (AF-ON)\n"
      "What it does: Makes pressing AF-ON run autofocus and releasing it switch to MF so half-pressing Shutter no longer refocuses." },
    { "camcorder.sh",
      "CAMCORDER SHUTTER BUTTON\n"
      "What it does: Maps full shutter press to Video REC start/stop and half-press to OK while active." },
    { "nopoweroff.sh",
      "DISABLE AUTO POWER-OFF & DISPLAY SLEEP\n"
      "What it does: Runs st app set power_timer off, disp_timer off, and st app nx menu powersave off so long stacks or lapses never sleep." },
    { "stealth.sh",
      "STEALTH REC (SCREENS BLACK + REC)\n"
      "What it does: Blanks both LCD and EVF immediately while toggling video recording (also triggered via shortcut +/- + AEL)." },
    { "display.sh",
      "CLEAN VIDEO / OSD OUTPUT CONTROL\n"
      "What it does: Hides or restores Samsung icons on LCD/EVF (e.g. Video Only = clean feed; Normal Mode = restore OSD)." },
    { "angle.sh",
      "180-DEGREE SHUTTER-ANGLE CALCULATOR\n"
      "What it does: Computes recommended cinema shutter speeds (1/2x fps) for 24p, 25p, 30p, 60p and 120p." },
    { "hud.sh",
      "TRANSLUCENT HUD & ANAMORPHIC / SOCIAL GUIDES\n"
      "What it does: Toggles the click-through EFL overlay for 2.39:1 cinema, 9:16 vertical, rule-of-thirds guides, or live scopes." },
    { "off_onscreen.sh",
      "HIDE FLOATING 7HACK PILL (CLEAN SCREEN)\n"
      "What it does: Keeps the rear LCD completely clean after boot (only the 4s startup splash shows). Open menu anytime via +/- + OK or top swipe." },
    { "button_show.sh",
      "SHOW FLOATING 7HACK TOUCH BUTTON\n"
      "What it does: Re-enables the draggable top-right 7Hack touch button (v1.2+) if you prefer tap access to the menu." },
    { "onscreen.sh",
      "BOOT AUTO-SHOW 7HACK TOUCH BUTTON\n"
      "What it does: Keeps the small 7Hack button visible on LCD automatically on boot/wake (OFF by default for clean viewfinder)." },
    { "keysdebug.sh",
      "INPUT & TOUCH DEBUG LOGGER\n"
      "What it does: Logs raw keycodes and touch coordinates from /dev/event0-2 to /tmp/7h-keys.log for troubleshooting." },
    { "recipe_share.sh",
      "PORTABLE .7hr FILM RECIPES (APPLY / EXPORT)\n"
      "What it does: Applies curated color recipes (LUMIX Cine / Smoky / Bloom, Fuji Chrome / Neg / Velvia, Portra, Tri-X) or exports your own Picture Wizard settings to SD card." },
    { "recipe.sh",
      "BINARY CAMERA SETTING SLOTS (1..6)\n"
      "What it does: Saves or restores full NX1 preference state (exposure/color/custom settings) into 6 quick slots on SD." },
    { "recipe_start.sh",
      "AUTO-LOAD RECIPE SLOT 1 AT BOOT\n"
      "What it does: Automatically restores Recipe Slot 1 every cold boot/wake." },
    { "ssh_access.sh",
      "PRIVATE KEY-ONLY SSH (PORT 2222)\n"
      "What it does: Manages Dropbear SSH bound strictly to the camera's private RFC1918 Wi-Fi IP with ssh-ed25519 public-key authentication only.\n"
      "Setup: Place 7hack-ssh on SD root and your ssh-ed25519 key in 7hack/ssh/authorized_keys." },
    { "remote_diag.sh",
      "SAVE REMOTE, DISPLAY & LED DIAGNOSTICS\n"
      "What it does: Captures Wi-Fi routes, SSH listener state, MONITOROUT, power-save offsets, and Linux LED/backlight readings to SD/7hack/logs/." },
    { "ota.sh menu-status",
      "OTA UPDATE STATUS\n"
      "What it does: Displays active 7Hack version, OTA lifecycle stage (bootstrap, pending, trial, confirmed, rollback-pending), and monotonic sequence." },
    { "ota.sh menu-confirm",
      "CONFIRM TRIAL OTA RELEASE\n"
      "What it does: Marks an active trial OTA boot as confirmed so subsequent cold boots keep the new release instead of rolling back." },
    { "ota.sh menu-rollback",
      "SCHEDULE OTA ROLLBACK\n"
      "What it does: Queues a rollback to the previous verified OTA slot on the next cold boot (or via nx1-ota.py reboot)." },
    { "webremote.sh",
      "LOCAL WEB STUDIO (LOOPBACK SSH TUNNEL)\n"
      "What it does: Starts or stops busybox httpd strictly on 127.0.0.1:8080 with per-session CSRF nonce. Open via ssh -p 2222 -L 8080:127.0.0.1:8080 root@<IP>." },
    { "webremote_off.sh",
      "STOP WEB STUDIO SERVER\n"
      "What it does: Stops the local loopback httpd Web Studio daemon." },
    { "webremote_pw.sh",
      "SET WEB REMOTE PASSWORD\n"
      "What it does: Legacy Basic-Auth helper (Web Studio v1.5.3 uses SSH Ed25519 tunnel + loopback nonce)." },
    { "usb_rndis.sh",
      "USB RNDIS ETHERNET TETHERING (192.168.77.1)\n"
      "What it does: Configures USB 3.0 gadget in RNDIS Ethernet mode without triggering Mass Storage unmount." },
    { "geotag_recent.sh",
      "GPS GEOTAG & VERTICAL EXIF TAGGER\n"
      "What it does: Writes lossless APP1 Exif GPS coordinates or sets EXIF Orientation=6 on your latest DCIM JPEG without re-encoding." },
    { "upload.sh",
      "INCREMENTAL FTP PHOTO UPLOAD\n"
      "What it does: Uploads new DCIM photos via ftpput using credentials stored in SD/7hack-upload." },
    { "telnet_now.sh",
      "OPT-IN LAB TELNET FALLBACK (PORT 2323)\n"
      "What it does: Starts clear-text telnetd on private Wi-Fi :2323 only when SD/7hack-lab-telnet exists and SD/7hack/telnet_pass.txt has a unique 16+ char password." },
    { "telnet_off.sh",
      "STOP LAB TELNET LISTENER\n"
      "What it does: Stops the manual Lab Telnet listener on port 2323." },
    { "telnet_pw.sh",
      "SET TELNET PASSWORD\n"
      "What it does: Configures salted SHA-256 login password for 7Hack telnet access." },
    { "stop_job.sh",
      "STOP ACTIVE BACKGROUND JOB\n"
      "What it does: Terminates the currently running capture/stack/AF job cleanly, removes /tmp/7h-busy, and dismisses the live busy status pill." },
    { "selftest.sh",
      "HARDWARE SELF-TEST DIAGNOSTIC\n"
      "What it does: Verifies real NX1 MONITOROUT, DP PPU 0x20830000 Live-View tap, AF lens encoder, EFL HUD linkage, and 7h-stack on-camera.\n"
      "Output: Writes detailed telemetry to SD/7hack-logs/selftest.txt." },
    { "status.sh",
      "CAMERA TELEMETRY & HEALTH CHECK\n"
      "What it does: Shows 7Hack version, real battery % (st bat get_soc), free RAM, and free SD space." },
    { "mods_list.sh",
      "LIST ACTIVE BOOT MODS\n"
      "What it does: Displays all scripts currently enabled in auto/ to run on boot and wake." },
    { "save_logs.sh",
      "DUMP LOGS & DIAGNOSTICS TO SD\n"
      "What it does: Exports dmesg, 7h-keys, touch-s3, power-b4, menu and HUD logs into SD/7hack-logs/ for review or support." },
    { "killswitch_toggle.sh",
      "ARM SD BOOT KILL SWITCH (7hack-off)\n"
      "What it does: Creates /opt/storage/sdcard/7hack-off so 7Hack pauses cleanly at next cold boot (no flash changes). Delete 7hack-off on a PC/phone to re-enable." },
    { "uninstall_info.sh",
      "HOW TO RETURN CLEANLY TO STOCK\n"
      "What it does: Shows safe uninstall instructions (uses p14 safety rules so you never risk soft-bricking p10 on-camera)." },
    { "guide.sh",
      "QUICK FIELD GUIDE POPUP\n"
      "What it does: Opens a concise quick-reference popup explaining workflows and shortcuts on camera." },
    { "about.sh",
      "ABOUT 7HACK, VERSION & LICENSE\n"
      "What it does: Shows installed 7Hack version, AGPL-3.0 / GPLv3 compliance notice, and contributor credits." },
};

static void build_item_help(const menu_item_t *it, char *out, size_t outsz)
{
    size_t i, n = sizeof(HELP_TABLE) / sizeof(HELP_TABLE[0]);
    for (i = 0; i < n; i++) {
        size_t plen = strlen(HELP_TABLE[i].prefix);
        if (!strncmp(it->script, HELP_TABLE[i].prefix, plen)) {
            snprintf(out, outsz, "%s", HELP_TABLE[i].text);
            return;
        }
    }
    snprintf(out, outsz, "%s\n\n%s\n\nCommand: %s\nTip: Press OK to execute or toggle this function.",
             it->label,
             it->hint[0] ? it->hint : "Executes the selected 7Hack module cleanly from /opt/usr/7hack.",
             it->script);
}

static void grid_area(int index, int *x, int *y)
{
    *x = GRID_X + (index % 2) * GRID_DX;
    *y = GRID_Y + (index / 2) * GRID_DY;
}

static void draw_card(int index, const char *label, const char *detail, uint32_t accent,
                      int selected)
{
    int x, y;
    grid_area(index, &x, &y);
    ui_pill_aa(UI.fb, SCR_W, SCR_H, x, y, GRID_W, GRID_H, 10,
               selected ? 0xFF382A22U : UI_COL_PANEL, selected ? accent : UI_COL_BORDER);
    ui_rect_fill(UI.fb, SCR_W, SCR_H, x + 1, y + 15, 4, GRID_H - 30, accent);
    ui_aa_text_clip(UI.fb, SCR_W, SCR_H, &nx7_font_lg, x + 18, y + 13, label,
                    GRID_W - 36, UI_COL_TEXT);
    ui_aa_text_clip(UI.fb, SCR_W, SCR_H, &nx7_font_md, x + 18, y + 48, detail,
                    GRID_W - 36, UI_COL_MUTED);
}

static void draw_footer_button(int x, int w, const char *label, uint32_t color)
{
    ui_pill_aa(UI.fb, SCR_W, SCR_H, x, BOT_Y + 5, w, SCR_H - BOT_Y - 10, 8,
               UI_COL_PANEL, color);
    ui_aa_text_center(UI.fb, SCR_W, SCR_H, &nx7_font_md, x + w / 2, BOT_Y + 21,
                      label, UI_COL_TEXT);
}

static void draw_frame(const char *title, const char *detail, uint32_t accent)
{
    ui_fill(UI.fb, SCR_W, SCR_H, 0xFF101216U);
    ui_rect_fill(UI.fb, SCR_W, SCR_H, 0, 0, SCR_W, TOP_H, UI_COL_TOPBAR);
    ui_rect_fill(UI.fb, SCR_W, SCR_H, 0, TOP_H - 2, SCR_W, 2, accent);
    ui_rect_fill(UI.fb, SCR_W, SCR_H, 0, BOT_Y, SCR_W, SCR_H - BOT_Y, UI_COL_TOPBAR);
    ui_aa_text_clip(UI.fb, SCR_W, SCR_H, &nx7_font_lg, 17, 15, title, 465, UI_COL_TEXT);
    ui_aa_text_right(UI.fb, SCR_W, SCR_H, &nx7_font_md, SCR_W - 16, 19, detail, UI_COL_AMBER);
}

static void draw_rail(void)
{
    int count = UI.ncats + 1;
    int slot_dy, pill_h, i;
    if (count <= 1) return;
    slot_dy = RAIL_SPAN / count;
    pill_h = slot_dy - 4;
    if (pill_h < 28) pill_h = 28;

    for (i = 0; i < count; i++) {
        int py = RAIL_Y + i * slot_dy;
        int sel = (UI.active_col == 0) ? (i == 0) : (i == UI.cur_cat + 1);
        uint32_t col = (i == 0) ? UI_COL_AMBER : UI.cats[i - 1].color;
        const char *lbl = (i == 0) ? "Home" : UI.cats[i - 1].short_label;
        ui_pill_aa(UI.fb, SCR_W, SCR_H, RAIL_X, py, RAIL_W, pill_h, 8,
                   sel ? 0xFF382A22U : UI_COL_PANEL,
                   sel ? col : UI_COL_BORDER);
        ui_rect_fill(UI.fb, SCR_W, SCR_H, RAIL_X + 6, py + 9, 4, pill_h - 18, col);
        ui_aa_text_clip(UI.fb, SCR_W, SCR_H, &nx7_font_md, RAIL_X + 18,
                        py + (pill_h - 18) / 2, lbl, RAIL_W - 24, UI_COL_TEXT);
    }
}

static void draw_pane_row(int row, const char *label, const char *detail,
                          uint32_t accent, int selected, int show_bar)
{
    int y = GRID_Y + row * ROW_H;
    ui_pill_aa(UI.fb, SCR_W, SCR_H, PANE_X, y, PANE_W, GRID_H, 9,
               selected ? 0xFF382A22U : UI_COL_PANEL,
               selected ? accent : UI_COL_BORDER);
    if (show_bar) {
        ui_rect_fill(UI.fb, SCR_W, SCR_H, PANE_X + 1, y + 15, 4, GRID_H - 30, accent);
    }
    ui_aa_text_clip(UI.fb, SCR_W, SCR_H, &nx7_font_lg, PANE_X + 18, y + 13,
                    label, PANE_W - 72, UI_COL_TEXT);
    ui_aa_text_clip(UI.fb, SCR_W, SCR_H, &nx7_font_md, PANE_X + 18, y + 47,
                    detail, PANE_W - 72, UI_COL_MUTED);
    ui_aa_text_right(UI.fb, SCR_W, SCR_H, &nx7_font_lg, PANE_X + PANE_W - 22,
                     y + 26, ">", accent);
}

static void draw_scrollbar(int total, int scroll_top, uint32_t color)
{
    if (total > VIS_ROWS) {
        int track = VIS_ROWS * ROW_H - 10;
        int thumb = track * VIS_ROWS / total;
        int y = GRID_Y + (track - thumb) * scroll_top / (total - VIS_ROWS);
        ui_rrect_fill(UI.fb, SCR_W, SCR_H, 706, GRID_Y, 5, track, 2, UI_COL_BORDER);
        ui_rrect_fill(UI.fb, SCR_W, SCR_H, 706, y, 5, thumb, 2, color);
    }
}

static void draw_status(void)
{
    static const char *const labels[STATUS_FIELDS] = {
        "7Hack", "Samsung firmware", "Battery", "Display output",
        "SD free", "Internal space free", "Memory free", "Uptime",
        "CPU frequency", "CPU governor", "CPU temperature", "Load average (1 min)",
        "SD capacity", "Enabled startup actions", "7Hack job", "Camera model"
    };
    int offset = UI.status_page * (STATUS_FIELDS / 2);
    draw_frame("Camera Status", UI.status_page ? "Hardware  2/2" : "Overview  1/2", UI_COL_CYAN);
    for (int i = 0; i < STATUS_FIELDS / 2; i++) {
        const char *value = UI.status_values[offset + i];
        draw_card(i, labels[offset + i], value && *value ? value : "Unavailable", UI_COL_CYAN, 0);
    }
    draw_footer_button(8, 152, "Overview", UI.status_page ? UI_COL_BORDER : UI_COL_CYAN);
    draw_footer_button(168, 152, "Hardware", UI.status_page ? UI_COL_CYAN : UI_COL_BORDER);
    draw_footer_button(590, 122, "Close", UI_COL_AMBER);
}

static void render_ui(void)
{
    menu_cat_t *cat;
    menu_grp_t *grp;
    char title[80], detail[56];
    int visible;

    if (UI.status_mode) {
        draw_status();
        goto present;
    }

    clamp_nav();
    cat = &UI.cats[UI.cur_cat];
    grp = &cat->grps[UI.cur_grp];

    if (UI.active_col == 0) {
        snprintf(detail, sizeof detail, "v%s", NX7_VERSION);
        draw_frame("7Hack", detail, UI_COL_AMBER);
        draw_rail();
        for (int i = 0; i < HOME_COUNT; i++) {
            uint32_t col = UI_COL_AMBER;
            for (int c = 0; c < UI.ncats; c++) {
                if (!strcmp(UI.cats[c].key, HOME_CARDS[i].cat_key)) {
                    col = UI.cats[c].color;
                    break;
                }
            }
            draw_pane_row(i, HOME_CARDS[i].title, HOME_CARDS[i].hint,
                          col, i == UI.home_sel, 1);
        }
    } else if (UI.active_col == 1) {
        int gvis = cat->ngrps - UI.grp_scroll;
        if (gvis > VIS_ROWS) gvis = VIS_ROWS;
        snprintf(detail, sizeof detail, "%d / %d", cat->ngrps ? UI.cur_grp + 1 : 0, cat->ngrps);
        draw_frame(cat->full_title, detail, cat->color);
        draw_rail();
        for (int i = 0; i < gvis; i++) {
            int gidx = UI.grp_scroll + i;
            snprintf(detail, sizeof detail, "%d actions", cat->grps[gidx].nitems);
            draw_pane_row(i, cat->grps[gidx].name, detail,
                          cat->color, gidx == UI.cur_grp, 1);
        }
        draw_scrollbar(cat->ngrps, UI.grp_scroll, cat->color);
    } else {
        visible = grp->nitems - UI.scroll_top;
        if (visible > VIS_ROWS) visible = VIS_ROWS;
        snprintf(title, sizeof title, "%s / %s", cat->full_title, grp->name);
        snprintf(detail, sizeof detail, "%d / %d", grp->nitems ? UI.cur_item + 1 : 0, grp->nitems);
        draw_frame(title, detail, cat->color);
        draw_rail();
        for (int i = 0; i < visible; i++) {
            int index = UI.scroll_top + i;
            int y = GRID_Y + i * ROW_H;
            int selected = index == UI.cur_item;
            menu_item_t *it = &grp->items[index];
            ui_pill_aa(UI.fb, SCR_W, SCR_H, PANE_X, y, PANE_W, GRID_H, 9,
                       selected ? 0xFF382A22U : UI_COL_PANEL,
                       selected ? UI_COL_AMBER : UI_COL_BORDER);
            ui_aa_text_clip(UI.fb, SCR_W, SCR_H, &nx7_font_lg, PANE_X + 18, y + 13,
                            it->label, PANE_W - 116, UI_COL_TEXT);
            ui_aa_text_clip(UI.fb, SCR_W, SCR_H, &nx7_font_md, PANE_X + 18, y + 47,
                            it->hint, PANE_W - 116, UI_COL_MUTED);
            if (it->is_chk) {
                uint32_t color = it->enabled ? UI_COL_ON_FG : UI_COL_OFF_FG;
                ui_pill_aa(UI.fb, SCR_W, SCR_H, PANE_X + PANE_W - 91, y + 19, 70, 40, 8,
                           it->enabled ? UI_COL_ON_BG : UI_COL_OFF_BG, color);
                ui_aa_text_center(UI.fb, SCR_W, SCR_H, &nx7_font_md, PANE_X + PANE_W - 56,
                                  y + 32, it->enabled ? "ON" : "OFF", color);
            } else {
                ui_aa_text_right(UI.fb, SCR_W, SCR_H, &nx7_font_lg, PANE_X + PANE_W - 22,
                                 y + 26, ">", UI_COL_AMBER);
            }
        }
        draw_scrollbar(grp->nitems, UI.scroll_top, UI_COL_AMBER);
    }

    draw_footer_button(8, 84, UI.active_col ? "Back" : "Close", UI_COL_AMBER);
    draw_footer_button(100, 84, "Up", UI_COL_BORDER);
    draw_footer_button(192, 84, "Down", UI_COL_BORDER);
    ui_aa_text_clip(UI.fb, SCR_W, SCR_H, &nx7_font_sm, 288, BOT_Y + 23,
                    UI.status_msg[0] ? UI.status_msg : UI.busy_msg, 187, UI_COL_AMBER);
    if (UI.active_col) draw_footer_button(482, 100, "Close", UI_COL_AMBER);
    draw_footer_button(590, 122, UI.active_col == 2 ? "Guide" : "Open", UI_COL_CYAN);

    /* Optional Interactive Field Guide Modal */
    if (UI.show_help && grp->nitems > 0) {
        menu_item_t *it = &grp->items[UI.cur_item];
        char help_buf[640], h_crumb[96];
        size_t px_i;
        for (px_i = 0; px_i < (size_t)(SCR_W * SCR_H); px_i++) {
            uint32_t c = UI.fb[px_i];
            uint32_t r = ((c >> 16) & 0xFFU) >> 2;
            uint32_t g = ((c >> 8)  & 0xFFU) >> 2;
            uint32_t b = (c & 0xFFU) >> 2;
            UI.fb[px_i] = 0xFF000000U | (r << 16) | (g << 8) | b;
        }
        const int mx = 36, my = 46, mw = SCR_W - 72, mh = 368;
        ui_pill_aa(UI.fb, SCR_W, SCR_H, mx, my, mw, mh, 12, 0xF5121822U, UI_COL_CYAN);
        ui_rrect_fill(UI.fb, SCR_W, SCR_H, mx + 4, my + 8, 5, mh - 16, 2, UI_COL_AMBER);

        snprintf(h_crumb, sizeof h_crumb, "? FIELD GUIDE  |  %s > %s", cat->full_title, grp->name);
        ui_aa_text_clip(UI.fb, SCR_W, SCR_H, &nx7_font_sm, mx + 20, my + 14, h_crumb, mw - 38, UI_COL_CYAN);
        ui_aa_text_clip(UI.fb, SCR_W, SCR_H, &nx7_font_lg, mx + 20, my + 34, it->label, mw - 38, UI_COL_TEXT);
        ui_hline(UI.fb, SCR_W, SCR_H, mx + 20, my + 64, mw - 40, UI_COL_BORDER);

        build_item_help(it, help_buf, sizeof help_buf);
        ui_aa_text_wrap(UI.fb, SCR_W, SCR_H, &nx7_font_md, mx + 20, my + 76, help_buf, mw - 40, 23, 10, 0xFFE6EDF5U);

        ui_hline(UI.fb, SCR_W, SCR_H, mx + 20, my + mh - 42, mw - 40, UI_COL_BORDER);
        ui_aa_text_center(UI.fb, SCR_W, SCR_H, &nx7_font_sm, mx + mw / 2, my + mh - 28,
                          "OK / MENU / Back to close   |   DEL / FN / AEL: Help", UI_COL_AMBER);
    }

present:
    if (UI.img) {
        ui_premultiply_fb(UI.fb, (size_t)SCR_W * (size_t)SCR_H);
        evas_object_image_data_update_add(UI.img, 0, 0, SCR_W, SCR_H);
    }
}

static int copy_exec_file(const char *src, const char *dst)
{
    FILE *in = fopen(src, "rb");
    FILE *out;
    char buf[4096];
    size_t n;
    if (!in) return -1;
    out = fopen(dst, "wb");
    if (!out) { fclose(in); return -1; }
    while ((n = fread(buf, 1, sizeof buf, in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) { fclose(in); fclose(out); return -1; }
    }
    fclose(in);
    fclose(out);
    chmod(dst, 0755);
    sync();
    return 0;
}

static void close_input_fds(void)
{
    int i;
    for (i = 0; i < UI.n_evfds; i++) {
        if (UI.ev_fds[i] >= 0) { close(UI.ev_fds[i]); UI.ev_fds[i] = -1; }
    }
    UI.n_evfds = 0;
    if (UI.touch_fd >= 0) { close(UI.touch_fd); UI.touch_fd = -1; }
}

static void ensure_sd_logdir(const char *sd, char *out, size_t outsz)
{
    char d1[256];
    snprintf(d1, sizeof d1, "%s/7hack", sd);
    mkdir(d1, 0755);
    snprintf(out, outsz, "%s/7hack/logs", sd);
    mkdir(out, 0755);
}

static void spawn_detached_sh(const char *cmd_line, const char *label, int boot_mode)
{
    pid_t p = fork();
    if (p == 0) {
        pid_t p2 = fork();
        if (p2 == 0) {
            int fd, logfd, st = 0, rc = 0;
            pid_t p3;
            struct timeval tv0, tv1;
            char actfile[64];
            setsid();
            prctl(PR_SET_NAME, "7h-run", 0, 0, 0);
            for (fd = 3; fd < 64; fd++) close(fd);
            UI.n_evfds = 0;
            UI.touch_fd = -1;
            UI.lock_fd = -1;
            if (boot_mode) setenv("NX7_BOOT", "1", 1);
            else unsetenv("NX7_BOOT");
            if (chdir(UI.scripts_dir) != 0) {}
            logfd = open("/tmp/7h-menu.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
            if (logfd >= 0) { dup2(logfd, 1); dup2(logfd, 2); close(logfd); }
            snprintf(actfile, sizeof actfile, "/tmp/7h-act-%d.log", (int)getpid());
            gettimeofday(&tv0, NULL);
            fprintf(stderr, "[7h-menu] run %s: %s\n", label, cmd_line);
            fflush(stderr);
            p3 = fork();
            if (p3 == 0) {
                if (setsid() < 0) _exit(126);
                /* Let the menu release its EFL window before the next dialog. */
                if (!boot_mode) setenv("SEVENH_MENU_ACTION", "1", 1);
                if (!boot_mode) {
                    int afd = open(actfile, O_WRONLY | O_CREAT | O_TRUNC, 0644);
                    if (afd >= 0) { dup2(afd, 1); dup2(afd, 2); close(afd); }
                }
                char command[680];
                snprintf(command, sizeof command, "exec %s", cmd_line);
                execl("/bin/sh", "sh", "-c", command, (char *)NULL);
                _exit(127);
            }
            if (p3 < 0) _exit(127);
            while (waitpid(p3, &st, 0) < 0 && errno == EINTR) ;
            gettimeofday(&tv1, NULL);
            rc = WIFEXITED(st) ? WEXITSTATUS(st) : (WIFSIGNALED(st) ? 128 + WTERMSIG(st) : 1);
            fprintf(stderr, "[7h-menu] exit=%d cmd=%s\n", rc, cmd_line);
            if (!boot_mode) {
                char outbuf[4097];
                size_t nread = 0;
                int afd = open(actfile, O_RDONLY);
                if (afd >= 0) {
                    ssize_t r = read(afd, outbuf, sizeof outbuf - 1);
                    if (r > 0) nread = (size_t)r;
                    close(afd);
                }
                outbuf[nread] = '\0';
                unlink(actfile);
                if (nread > 0) {
                    fwrite(outbuf, 1, nread, stderr);
                    if (outbuf[nread - 1] != '\n') fputc('\n', stderr);
                }
                {
                    const char *sd = getenv("SEVENH_SD");
                    const char *base = getenv("SEVENH_D");
                    char logdir[256], sdlog[280], trlog[280], popup[256], pmsg[96];
                    FILE *sf, *tf;
                    long ms = (tv1.tv_sec - tv0.tv_sec) * 1000L + (tv1.tv_usec - tv0.tv_usec) / 1000L;
                    if (!sd || !sd[0]) sd = "/opt/storage/sdcard";
                    if (!base || !base[0]) base = "/opt/usr/7hack";
                    ensure_sd_logdir(sd, logdir, sizeof logdir);
                    snprintf(trlog, sizeof trlog, "%s/trace.log", logdir);
                    tf = fopen(trlog, "a");
                    if (tf) {
                        fprintf(tf, "[%ld ms=%ld] exit=%d cmd=%s\n", (long)tv1.tv_sec, ms, rc, cmd_line);
                        if (nread > 0) {
                            fwrite(outbuf, 1, nread, tf);
                            if (outbuf[nread - 1] != '\n') fputc('\n', tf);
                        }
                        fclose(tf);
                    }
                    if (rc != 0) {
                        snprintf(sdlog, sizeof sdlog, "%s/actions.log", logdir);
                        sf = fopen(sdlog, "a");
                        if (sf) {
                            fprintf(sf, "exit=%d cmd=%s\n", rc, cmd_line);
                            fclose(sf);
                        }
                        if (rc == 126 || rc == 127) {
                            snprintf(popup, sizeof popup, "%s/bin/7h-popup", base);
                            snprintf(pmsg, sizeof pmsg, "Action exec failed (exit %d)", rc);
                            if (access(popup, X_OK) == 0) {
                                execl(popup, "7h-popup", pmsg, "4", (char *)NULL);
                            }
                        }
                    }
                }
            }
            fflush(stderr);
            _exit(rc);
        }
        _exit(0);
    }
    if (p > 0) while (waitpid(p, NULL, 0) < 0 && errno == EINTR) ;
}

static void activate_current_item(void)
{
    menu_cat_t *cat = &UI.cats[UI.cur_cat];
    menu_grp_t *grp = &cat->grps[UI.cur_grp];
    menu_item_t *it;
    char cmd[640];

    if (grp->nitems <= 0) return;
    it = &grp->items[UI.cur_item];

    if (it->is_chk) {
        char base[64], src[512], autod[512], autosc[512], offsc[512];
        script_base_name(it->script, base, sizeof base);
        snprintf(src, sizeof src, "%s/%s", UI.scripts_dir, base);
        snprintf(autod, sizeof autod, "%s/auto", UI.scripts_dir);
        snprintf(autosc, sizeof autosc, "%s/auto/%s", UI.scripts_dir, base);
        snprintf(offsc, sizeof offsc, "%s/off_%s", UI.scripts_dir, base);
        mkdir(autod, 0755);

        if (!it->enabled) {
            if (copy_exec_file(src, autosc) == 0) {
                snprintf(cmd, sizeof cmd, "\"%s/%s\"", UI.scripts_dir, it->script);
                spawn_detached_sh(cmd, it->label, 1);
                it->enabled = 1;
                snprintf(UI.status_msg, sizeof UI.status_msg, "ON: %s", it->label);
            } else {
                snprintf(UI.status_msg, sizeof UI.status_msg, "ERR: cannot enable %s", base);
            }
        } else {
            if (unlink(autosc) == 0 || errno == ENOENT) {
                sync();
                if (access(offsc, X_OK) == 0) {
                    snprintf(cmd, sizeof cmd, "\"%s\"", offsc);
                    spawn_detached_sh(cmd, it->label, 1);
                }
                it->enabled = 0;
                snprintf(UI.status_msg, sizeof UI.status_msg, "OFF: %s", it->label);
            }
        }
        refresh_chk_states();
        write_location("action");
        flush_touch_telemetry(0);
        render_ui();
        return;
    }

    /* Action button: detach script silently with popups enabled, hide window, exit menu */
    write_location("action");
    flush_touch_telemetry(1);
    snprintf(cmd, sizeof cmd, "\"%s\"/%s", UI.scripts_dir, it->script);
    if (UI.win) evas_object_hide(UI.win);
    unlink("/tmp/7h-menu.pid");
    spawn_detached_sh(cmd, it->label, 0);
    UI.exited = 1;
    elm_exit();
}

static void activate_home_card(int idx)
{
    const home_shortcut_t *sc;
    int c, g, it;

    if (idx < 0 || idx >= HOME_COUNT || UI.ncats <= 0) return;
    UI.home_sel = idx;
    sc = &HOME_CARDS[idx];

    for (c = 0; c < UI.ncats; c++) {
        if (!strcmp(UI.cats[c].key, sc->cat_key)) break;
    }
    if (c >= UI.ncats) return;

    UI.cur_cat = c;
    UI.cur_grp = 0;
    UI.grp_scroll = 0;
    UI.cur_item = 0;
    UI.scroll_top = 0;
    UI.active_col = 1;

    if (sc->grp_name) {
        menu_cat_t *cat = &UI.cats[c];
        for (g = 0; g < cat->ngrps; g++) {
            if (!strcmp(cat->grps[g].name, sc->grp_name)) {
                UI.cur_grp = g;
                UI.active_col = 2;
                if (sc->script) {
                    menu_grp_t *grp = &cat->grps[g];
                    for (it = 0; it < grp->nitems; it++) {
                        if (!strcmp(grp->items[it].script, sc->script)) {
                            UI.cur_item = it;
                            clamp_nav();
                            if (UI.headless == 2) {
                                printf("dispatch=%s\n", grp->items[it].script);
                                UI.exited = 1;
                                return;
                            }
                            if (!UI.headless) {
                                activate_current_item();
                                return;
                            }
                            break;
                        }
                    }
                }
                break;
            }
        }
    }

    UI.status_msg[0] = 0;
    clamp_nav();
    write_location("nav");
    if (!UI.headless) render_ui();
}

static void nav_action(int act, int src)
{
    long now;
    menu_cat_t *c;
    menu_grp_t *g;

    if (UI.exited || act == ACT_NONE || (!UI.status_mode && UI.ncats <= 0)) return;

    if (!UI.headless) {
        now = now_ms();
        if (src <= 1 && UI.last_act_src <= 1 && src != UI.last_act_src &&
            act == UI.last_act && (now - UI.last_act_ms) < 80) {
            return;
        }
        UI.last_act = act;
        UI.last_act_src = src;
        UI.last_act_ms = now;
    }

    if (src <= 1) {
        /* Key navigation cancels any in-flight touch gesture so a later lift cannot misfire. */
        if (UI.streams[1].down || UI.streams[2].down || UI.streams[3].down) {
            memset(UI.streams, 0, sizeof UI.streams);
            UI.ignored_slots |= UI.active_slots;
            UI.raw_new_contact = 1;
        }
    }

    UI.nav_steps++;

    if (UI.status_mode) {
        if (act == ACT_EXIT) {
            UI.exited = 1;
            if (!UI.headless) elm_exit();
        } else if (act == ACT_LEFT || act == ACT_UP || act == ACT_DIAL_UP) {
            UI.status_page = 0;
            if (!UI.headless) render_ui();
        } else if (act == ACT_RIGHT || act == ACT_DOWN || act == ACT_DIAL_DOWN) {
            UI.status_page = 1;
            if (!UI.headless) render_ui();
        }
        return;
    }

    if (UI.show_help) {
        UI.show_help = 0;
        if (!UI.headless) render_ui();
        return;
    }

    if (act == ACT_HELP) {
        if (UI.active_col != 2 || UI.cats[UI.cur_cat].grps[UI.cur_grp].nitems == 0) return;
        UI.show_help = 1;
        if (!UI.headless) render_ui();
        return;
    }

    if (act == ACT_EXIT) {
        UI.exited = 1;
        if (!UI.headless) elm_exit();
        return;
    }

    c = &UI.cats[UI.cur_cat];
    g = (c->ngrps > 0) ? &c->grps[UI.cur_grp] : NULL;
    if (src == NAV_TOUCH_SCROLL) {
        if (UI.active_col == 1) {
            if ((act == ACT_UP && UI.cur_grp == 0) ||
                (act == ACT_DOWN && UI.cur_grp + 1 >= c->ngrps))
                return;
        } else if (UI.active_col == 2) {
            if (!g || (act == ACT_UP && UI.cur_item == 0) ||
                (act == ACT_DOWN && UI.cur_item + 1 >= g->nitems))
                return;
        } else {
            return;
        }
    }

    switch (act) {
    case ACT_LEFT:
        if (UI.active_col > 0) UI.active_col--;
        break;
    case ACT_RIGHT:
        if (UI.active_col < 2) UI.active_col++;
        break;
    case ACT_UP:
    case ACT_DIAL_UP:
        if (UI.active_col == 0) {
            UI.home_sel = (UI.home_sel + HOME_COUNT - 1) % HOME_COUNT;
        } else if (UI.active_col == 1) {
            if (UI.cur_grp > 0) {
                UI.cur_grp--;
            } else {
                UI.cur_cat = (UI.cur_cat > 0) ? (UI.cur_cat - 1) : (UI.ncats - 1);
                UI.cur_grp = UI.cats[UI.cur_cat].ngrps > 0 ? UI.cats[UI.cur_cat].ngrps - 1 : 0;
                UI.grp_scroll = 0;
            }
            UI.cur_item = 0;
            UI.scroll_top = 0;
        } else {
            if (UI.cur_item > 0) {
                UI.cur_item--;
            } else if (UI.cur_grp > 0) {
                UI.cur_grp--;
                g = &c->grps[UI.cur_grp];
                UI.cur_item = (g->nitems > 0) ? (g->nitems - 1) : 0;
                UI.scroll_top = 0;
            } else {
                UI.cur_cat = (UI.cur_cat > 0) ? (UI.cur_cat - 1) : (UI.ncats - 1);
                c = &UI.cats[UI.cur_cat];
                UI.cur_grp = (c->ngrps > 0) ? (c->ngrps - 1) : 0;
                UI.grp_scroll = 0;
                g = (c->ngrps > 0) ? &c->grps[UI.cur_grp] : NULL;
                UI.cur_item = (g && g->nitems > 0) ? (g->nitems - 1) : 0;
                UI.scroll_top = 0;
            }
        }
        break;
    case ACT_DOWN:
    case ACT_DIAL_DOWN:
        if (UI.active_col == 0) {
            UI.home_sel = (UI.home_sel + 1) % HOME_COUNT;
        } else if (UI.active_col == 1) {
            if (UI.cur_grp + 1 < c->ngrps) {
                UI.cur_grp++;
            } else {
                UI.cur_cat = (UI.cur_cat + 1 < UI.ncats) ? (UI.cur_cat + 1) : 0;
                UI.cur_grp = 0;
                UI.grp_scroll = 0;
            }
            UI.cur_item = 0;
            UI.scroll_top = 0;
        } else {
            if (g && UI.cur_item + 1 < g->nitems) {
                UI.cur_item++;
            } else if (UI.cur_grp + 1 < c->ngrps) {
                UI.cur_grp++;
                UI.cur_item = 0;
                UI.scroll_top = 0;
            } else {
                UI.cur_cat = (UI.cur_cat + 1 < UI.ncats) ? (UI.cur_cat + 1) : 0;
                UI.cur_grp = 0;
                UI.grp_scroll = 0;
                UI.cur_item = 0;
                UI.scroll_top = 0;
            }
        }
        break;
    case ACT_OK:
        if (UI.active_col == 0) {
            activate_home_card(UI.home_sel);
            return;
        } else if (UI.active_col == 1) {
            UI.active_col = 2;
        } else if (UI.headless == 2) {
            if (g && g->nitems > 0) {
                printf("dispatch=%s\n", g->items[UI.cur_item].script);
                UI.exited = 1;
            }
        } else if (!UI.headless) {
            activate_current_item();
            return;
        }
        break;
    default:
        return;
    }

    UI.status_msg[0] = 0;
    clamp_nav();
    write_location("nav");
    if (!UI.headless) render_ui();
}

static void process_evdev_key(const struct input_event *ev)
{
    int act = ACT_NONE;
    int can_ok_exit;

    if (ev->type != EV_KEY || (ev->value != 1 && ev->value != 2)) return;
    can_ok_exit = (ev->value == 1) && (UI.headless || (now_ms() - UI.start_ms) >= 250);

    switch (ev->code) {
    case 72:  /* NXKEY_UP */
    case 103: /* KEY_UP */
        act = ACT_UP;
        break;
    case 80:  /* NXKEY_DOWN */
    case 108: /* KEY_DOWN */
        act = ACT_DOWN;
        break;
    case 75:  /* NXKEY_LEFT */
        act = ACT_LEFT;
        break;
    case 77:  /* NXKEY_RIGHT */
        act = ACT_RIGHT;
        break;
    case 177: /* NXKEY_JOG1_CW */
    case 163: /* NXKEY_JOG2_CW */
    case 105: /* NXKEY_JOG3_CW */
        act = ACT_DIAL_DOWN;
        break;
    case 178: /* NXKEY_JOG1_CCW */
    case 165: /* NXKEY_JOG2_CCW */
    case 106: /* NXKEY_JOG3_CCW */
        act = ACT_DIAL_UP;
        break;
    case 96:  /* NXKEY_OK */
    case 28:  /* KEY_ENTER */
        if (can_ok_exit) act = ACT_OK;
        break;
    case 83:  /* NXKEY_DEL (? Help button position) */
    case 172: /* NXKEY_FN */
    case 156: /* NXKEY_AEL */
    case 35:  /* KEY_H */
        if (can_ok_exit) act = ACT_HELP;
        break;
    case KEY_POWER:
    case 125: /* NXKEY_S1 */
    case 126: /* NXKEY_S2 */
        if (ev->value == 1) {
            UI.show_help = 0;
            UI.exited = 1;
            if (!UI.headless) elm_exit();
        }
        return;
    case 127: /* NXKEY_MENU */
    case 1:   /* KEY_ESC */
    case 183: /* NXKEY_PB */
        if (can_ok_exit) act = ACT_EXIT;
        break;
    default:
        break;
    }
    if (act != ACT_NONE) nav_action(act, 1);
}

static int hit_test(int x, int y)
{
    if (x < 0 || x >= SCR_W || y < 0 || y >= SCR_H) return HIT_NONE;

    if (UI.status_mode) {
        if (y >= BOT_Y + 5 && y < SCR_H - 5) {
            if (x >= 8 && x < 160)   return HIT_STATUS_OVERVIEW;
            if (x >= 168 && x < 320) return HIT_STATUS_HARDWARE;
            if (x >= 590 && x < 712) return HIT_FOOTER_CLOSE;
        }
        return HIT_NONE;
    }

    if (UI.show_help) return HIT_HELP_DISMISS;

    if (y >= BOT_Y + 5 && y < SCR_H - 5) {
        if (x >= 8 && x < 92)    return HIT_FOOTER_BACK;
        if (x >= 100 && x < 184) return HIT_FOOTER_UP;
        if (x >= 192 && x < 276) return HIT_FOOTER_DOWN;
        if (UI.active_col > 0 && x >= 482 && x < 582) return HIT_FOOTER_CLOSE;
        if (x >= 590 && x < 712) return HIT_FOOTER_OPEN_GUIDE;
        return HIT_NONE;
    }

    if (x >= RAIL_X && x < RAIL_X + RAIL_W && y >= RAIL_Y && y < BOT_Y && UI.ncats > 0) {
        int count = UI.ncats + 1;
        int slot_dy = RAIL_SPAN / count;
        int pill_h = slot_dy - 4;
        int idx = (y - RAIL_Y) / slot_dy;
        int py = RAIL_Y + idx * slot_dy;
        if (pill_h < 28) pill_h = 28;
        if (idx >= 0 && idx < count && y >= py && y < py + pill_h) {
            return HIT_RAIL_BASE + idx;
        }
        return HIT_NONE;
    }

    if (x >= PANE_X && x < PANE_X + PANE_W && y >= GRID_Y && y < BOT_Y && UI.ncats > 0) {
        int row = (y - GRID_Y) / ROW_H;
        int ry = GRID_Y + row * ROW_H;
        if (row < 0 || row >= VIS_ROWS || y < ry || y >= ry + GRID_H) return HIT_NONE;
        if (UI.active_col == 0) {
            return (row < HOME_COUNT) ? (HIT_HOME_BASE + row) : HIT_NONE;
        } else if (UI.active_col == 1) {
            int gidx = UI.grp_scroll + row;
            return (gidx < UI.cats[UI.cur_cat].ngrps) ? (HIT_GRP_BASE + gidx) : HIT_NONE;
        } else {
            int iidx = UI.scroll_top + row;
            menu_grp_t *g = &UI.cats[UI.cur_cat].grps[UI.cur_grp];
            return (iidx < g->nitems) ? (HIT_ITEM_BASE + iidx) : HIT_NONE;
        }
    }

    return HIT_NONE;
}

static void preview_hit_selection(int hit)
{
    if (UI.status_mode || UI.show_help || UI.exited) return;
    if (hit >= HIT_HOME_BASE && hit < HIT_HOME_BASE + HOME_COUNT && UI.active_col == 0) {
        UI.home_sel = hit - HIT_HOME_BASE;
        UI.status_msg[0] = 0;
        if (!UI.headless) render_ui();
    } else if (hit >= HIT_GRP_BASE && hit < HIT_GRP_BASE + MAX_GRPS && UI.active_col == 1) {
        int gidx = hit - HIT_GRP_BASE;
        if (gidx < UI.cats[UI.cur_cat].ngrps) {
            UI.cur_grp = gidx;
            UI.status_msg[0] = 0;
            if (!UI.headless) render_ui();
        }
    } else if (hit >= HIT_ITEM_BASE && hit < HIT_ITEM_BASE + MAX_ITEMS && UI.active_col == 2) {
        int iidx = hit - HIT_ITEM_BASE;
        if (iidx < UI.cats[UI.cur_cat].grps[UI.cur_grp].nitems) {
            UI.cur_item = iidx;
            UI.status_msg[0] = 0;
            if (!UI.headless) render_ui();
        }
    }
}

static void execute_hit(int hit)
{
    if (UI.exited || hit == HIT_NONE) return;

    if (hit == HIT_HELP_DISMISS) {
        UI.show_help = 0;
        if (!UI.headless) render_ui();
        return;
    }
    if (hit == HIT_STATUS_OVERVIEW) {
        UI.status_page = 0;
        if (!UI.headless) render_ui();
        return;
    }
    if (hit == HIT_STATUS_HARDWARE) {
        UI.status_page = 1;
        if (!UI.headless) render_ui();
        return;
    }
    if (hit == HIT_FOOTER_BACK) {
        nav_action(UI.active_col ? ACT_LEFT : ACT_EXIT, NAV_TOUCH);
        return;
    }
    if (hit == HIT_FOOTER_UP) {
        nav_action(ACT_UP, NAV_TOUCH);
        return;
    }
    if (hit == HIT_FOOTER_DOWN) {
        nav_action(ACT_DOWN, NAV_TOUCH);
        return;
    }
    if (hit == HIT_FOOTER_CLOSE) {
        nav_action(ACT_EXIT, NAV_TOUCH);
        return;
    }
    if (hit == HIT_FOOTER_OPEN_GUIDE) {
        nav_action(UI.active_col == 2 ? ACT_HELP : ACT_OK, NAV_TOUCH);
        return;
    }
    if (hit >= HIT_RAIL_BASE && hit <= HIT_RAIL_BASE + UI.ncats) {
        int idx = hit - HIT_RAIL_BASE;
        if (idx == 0) {
            UI.active_col = 0;
        } else {
            UI.cur_cat = idx - 1;
            UI.cur_grp = 0;
            UI.grp_scroll = 0;
            UI.cur_item = 0;
            UI.scroll_top = 0;
            UI.active_col = 1;
        }
        UI.status_msg[0] = 0;
        clamp_nav();
        write_location("nav");
        if (!UI.headless) render_ui();
        return;
    }
    if (hit >= HIT_HOME_BASE && hit < HIT_HOME_BASE + HOME_COUNT) {
        activate_home_card(hit - HIT_HOME_BASE);
        return;
    }
    if (hit >= HIT_GRP_BASE && hit < HIT_GRP_BASE + MAX_GRPS) {
        int gidx = hit - HIT_GRP_BASE;
        if (gidx >= 0 && gidx < UI.cats[UI.cur_cat].ngrps) {
            UI.cur_grp = gidx;
            UI.cur_item = 0;
            UI.scroll_top = 0;
            UI.active_col = 2;
            UI.status_msg[0] = 0;
            clamp_nav();
            write_location("nav");
            if (!UI.headless) render_ui();
        }
        return;
    }
    if (hit >= HIT_ITEM_BASE && hit < HIT_ITEM_BASE + MAX_ITEMS) {
        int iidx = hit - HIT_ITEM_BASE;
        menu_grp_t *g = &UI.cats[UI.cur_cat].grps[UI.cur_grp];
        if (iidx >= 0 && iidx < g->nitems) {
            UI.cur_item = iidx;
            UI.active_col = 2;
            nav_action(ACT_OK, NAV_TOUCH);
        }
    }
}

static void handle_pointer_stream(int src, int kind, int x, int y)
{
    touch_stream_t *st;
    if (src < 1 || src > 3 || UI.exited) return;
    if (UI.touch_owner != OWNER_PENDING && UI.touch_owner != src) return;

    st = &UI.streams[src];
    if (kind == EVAS_CALLBACK_MOUSE_DOWN) {
        st->down = 1;
        st->dragged = 0;
        st->moved_far = 0;
        UI.touch_dragged = 0;
        st->start_x = x;
        st->start_y = y;
        st->anchor_y = y;
        st->in_pane = (!UI.status_mode && !UI.show_help && UI.active_col >= 1 &&
                       x >= PANE_X && y >= TOP_H && y < BOT_Y);
        st->down_hit = hit_test(x, y);
        preview_hit_selection(st->down_hit);
    } else if (kind == EVAS_CALLBACK_MOUSE_MOVE) {
        if (!st->down) return;
        if (abs(x - st->start_x) > 31 || abs(y - st->start_y) > 31) {
            st->moved_far = 1;
        }
        if (!st->in_pane && !UI.status_mode && !UI.show_help && UI.active_col >= 1 &&
            x >= PANE_X && y >= TOP_H && y < BOT_Y) {
            st->in_pane = 1;
            st->anchor_y = y;
        }
        if (st->in_pane) {
            int dy = y - st->anchor_y;
            if (dy <= -48 || dy >= 48) {
                if (UI.touch_owner == OWNER_PENDING) {
                    UI.touch_owner = src;
                    UI.touch_dirty = 1;
                }
                st->dragged = 1;
                UI.touch_dragged = 1;
                st->anchor_y = y;
                nav_action(dy < 0 ? ACT_DOWN : ACT_UP, NAV_TOUCH_SCROLL);
            }
        }
    } else if (kind == EVAS_CALLBACK_MOUSE_UP) {
        int up_hit;
        if (!st->down) return;
        st->down = 0;
        if (!st->dragged && !st->moved_far) {
            up_hit = hit_test(x, y);
            if (up_hit != HIT_NONE && up_hit == st->down_hit) {
                if (UI.touch_owner == OWNER_PENDING) UI.touch_owner = src;
                UI.taps++;
                UI.touch_dirty = 1;
                execute_hit(up_hit);
            }
        }
    }
}

static void sync_mt_slots(void)
{
    struct input_absinfo ai;
    struct {
        uint32_t code;
        int32_t values[MAX_SLOTS];
    } req;
    static const uint32_t codes[3] = {
        ABS_MT_TRACKING_ID, ABS_MT_POSITION_X, ABS_MT_POSITION_Y
    };
    int max_slot, s;
    size_t k;

    if (UI.touch_fd < 0) return;
    if (ioctl(UI.touch_fd, EVIOCGABS(ABS_MT_SLOT), &ai) < 0) return;
    max_slot = ai.maximum;
    if (max_slot < 0 || max_slot >= MAX_SLOTS) return;
    UI.cur_slot = (ai.value >= 0 && ai.value <= max_slot) ? ai.value : 0;

    for (k = 0; k < 3; k++) {
        memset(&req, 0, sizeof req);
        req.code = codes[k];
        if (ioctl(UI.touch_fd, EVIOCGMTSLOTS(sizeof(uint32_t) + (size_t)(max_slot + 1) * sizeof(int32_t)), &req) < 0)
            continue;
        for (s = 0; s <= max_slot; s++) {
            int32_t v = req.values[s];
            if (codes[k] == ABS_MT_TRACKING_ID) {
                if (v >= 0) {
                    UI.active_slots |= (1U << s);
                    UI.ignored_slots |= (1U << s);
                }
            } else if (codes[k] == ABS_MT_POSITION_X) {
                UI.slots[s].x = v;
                UI.slots[s].have_x = 1;
            } else {
                UI.slots[s].y = v;
                UI.slots[s].have_y = 1;
            }
        }
    }
}

static void process_touch_ev(const struct input_event *ev)
{
    if (ev->type == EV_SYN && ev->code == SYN_DROPPED) {
        UI.streams[OWNER_RAW].down = 0;
        if (UI.touch_owner == OWNER_RAW) UI.touch_dragged = 0;
        UI.active_slots = 0;
        UI.ignored_slots = 0;
        memset(UI.slots, 0, sizeof UI.slots);
        UI.tracked_slot = -1;
        UI.raw_new_contact = 1;
        UI.syn_dropped = 1;
        return;
    }

    if (UI.syn_dropped) {
        if (ev->type == EV_SYN && ev->code == SYN_REPORT) {
            UI.syn_dropped = 0;
            sync_mt_slots();
        }
        return;
    }

    if (ev->type == EV_ABS) {
        if (ev->code == ABS_MT_SLOT) {
            if (ev->value >= 0 && ev->value < MAX_SLOTS) UI.cur_slot = ev->value;
        } else if (ev->code == ABS_MT_TRACKING_ID) {
            int s = UI.cur_slot;
            if (s < 0 || s >= MAX_SLOTS) return;
            if (ev->value < 0) {
                UI.active_slots &= ~(1U << s);
                UI.ignored_slots &= ~(1U << s);
            } else {
                uint32_t bit = 1U << s;
                if (UI.tracked_slot < 0 && UI.active_slots == 0 && !(UI.ignored_slots & bit)) {
                    UI.tracked_slot = s;
                    UI.raw_new_contact = 1;
                }
                UI.active_slots |= bit;
            }
        } else if (ev->code == ABS_MT_POSITION_X || ev->code == ABS_X) {
            int s = (UI.cur_slot >= 0 && UI.cur_slot < MAX_SLOTS) ? UI.cur_slot : 0;
            UI.slots[s].x = ev->value;
            UI.slots[s].have_x = 1;
        } else if (ev->code == ABS_MT_POSITION_Y || ev->code == ABS_Y) {
            int s = (UI.cur_slot >= 0 && UI.cur_slot < MAX_SLOTS) ? UI.cur_slot : 0;
            UI.slots[s].y = ev->value;
            UI.slots[s].have_y = 1;
        }
        return;
    }

    if (ev->type == EV_KEY && ev->code == BTN_TOUCH) {
        int s = (UI.cur_slot >= 0 && UI.cur_slot < MAX_SLOTS) ? UI.cur_slot : 0;
        if (ev->value == 0) {
            UI.active_slots &= ~(1U << s);
            UI.ignored_slots &= ~(1U << s);
        } else if (UI.active_slots == 0 && !(UI.ignored_slots & (1U << s))) {
            UI.tracked_slot = s;
            UI.raw_new_contact = 1;
            UI.active_slots |= (1U << s);
        }
        return;
    }

    if (ev->type == EV_SYN && ev->code == SYN_REPORT) {
        int s = UI.tracked_slot;
        int x, y;
        UI.raw_frames++;
        UI.touch_dirty = 1;
        if (s < 0 || s >= MAX_SLOTS) return;
        if (UI.ignored_slots & (1U << s)) {
            if (!(UI.active_slots & (1U << s))) UI.tracked_slot = -1;
            return;
        }
        if (!UI.slots[s].have_x || !UI.slots[s].have_y) {
            if (!(UI.active_slots & (1U << s))) {
                UI.streams[OWNER_RAW].down = 0;
                UI.tracked_slot = -1;
            }
            return;
        }
        x = UI.slots[s].x;
        y = UI.slots[s].y;
        /* Rescale HDMI virtual-screen coordinates (1280 x 1200) onto 720 x 480 LCD */
        if (y > SCR_H || (y == SCR_H && x > SCR_W)) {
            x = (x * SCR_W) / 1280;
            y = ((y - SCR_H) * SCR_H) / 720;
            if (x < 0) x = 0;
            if (x >= SCR_W) x = SCR_W - 1;
            if (y < 0) y = 0;
            if (y >= SCR_H) y = SCR_H - 1;
        }

        if (UI.active_slots & (1U << s)) {
            if (UI.raw_new_contact || !UI.streams[OWNER_RAW].down) {
                UI.raw_new_contact = 0;
                handle_pointer_stream(OWNER_RAW, EVAS_CALLBACK_MOUSE_DOWN, x, y);
            } else {
                handle_pointer_stream(OWNER_RAW, EVAS_CALLBACK_MOUSE_MOVE, x, y);
            }
        } else {
            UI.raw_new_contact = 0;
            handle_pointer_stream(OWNER_RAW, EVAS_CALLBACK_MOUSE_UP, x, y);
            if (UI.active_slots == 0) UI.tracked_slot = -1;
        }
    }
}

static void drain_touch_fd(void)
{
    struct input_event ev;
    if (UI.touch_fd < 0) return;
    for (;;) {
        ssize_t r = read(UI.touch_fd, &ev, sizeof ev);
        if (r == (ssize_t)sizeof ev) {
            process_touch_ev(&ev);
            if (UI.exited) return;
            continue;
        }
        if (r < 0 && errno == EINTR) continue;
        if (r < 0 && errno == EAGAIN) break;
        close(UI.touch_fd);
        UI.touch_fd = -1;
        UI.streams[OWNER_RAW].down = 0;
        if (UI.touch_owner == OWNER_RAW) UI.touch_owner = OWNER_PENDING;
        snprintf(UI.touch_dev, sizeof UI.touch_dev, "closed");
        UI.touch_dirty = 1;
        fprintf(stderr, "7h-menu: touch stream closed\n");
        break;
    }
}

static Eina_Bool on_poll_timer(void *data)
{
    int i;
    long now;
    struct input_event ev;
    (void)data;

    if (ui_woke_from_suspend(&UI.sleep_delta_ms)) {
        write_location("resume-close");
        flush_touch_telemetry(1);
        UI.exited = 1;
        unlink("/tmp/7h-menu.pid");
        elm_exit();
        return EINA_FALSE;
    }

    now = now_ms();
    if (now - UI.last_busy_chk_ms >= 1000) {
        char nb[128];
        UI.last_busy_chk_ms = now;
        flush_touch_telemetry(0);
        nb[0] = 0;
        read_busy_banner(nb, sizeof nb);
        if (strcmp(nb, UI.busy_msg) != 0) {
            snprintf(UI.busy_msg, sizeof UI.busy_msg, "%s", nb);
            if (!UI.headless && !UI.status_msg[0]) render_ui();
        }
    }

    for (i = 0; i < UI.n_evfds && !UI.exited; i++) {
        while (!UI.exited && read(UI.ev_fds[i], &ev, sizeof ev) == (ssize_t)sizeof ev) {
            process_evdev_key(&ev);
        }
    }
    if (!UI.exited) drain_touch_fd();
    return UI.exited ? EINA_FALSE : EINA_TRUE;
}

static int try_open_touch_candidate(const char *path, int require_melfas)
{
    char name[80];
    struct input_absinfo slot_ai;
    int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return -1;

    memset(name, 0, sizeof name);
    if (ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name) >= 0) {
        if (require_melfas && !strstr(name, "Melfas")) {
            close(fd);
            return -1;
        }
        if (ioctl(fd, EVIOCGABS(ABS_MT_SLOT), &slot_ai) == 0) {
            if (slot_ai.maximum >= MAX_SLOTS) {
                close(fd);
                return -1;
            }
            UI.cur_slot = (slot_ai.value >= 0 && slot_ai.value < MAX_SLOTS) ? slot_ai.value : 0;
        } else if (require_melfas) {
            close(fd);
            return -1;
        }
    } else if (require_melfas) {
        close(fd);
        return -1;
    }

    UI.touch_fd = fd;
    snprintf(UI.touch_dev, sizeof UI.touch_dev, "%s", path);
    sync_mt_slots();
    fprintf(stderr, "7h-menu: touch input %s (%s)\n", path, name[0] ? name : "custom");
    return 0;
}

static void open_evdevs(void)
{
    const char *env_devs = getenv("SEVENH_MENU_DEVS");
    const char *env_touch = getenv("SEVENH_MENU_TOUCH");
    const char *devs = (env_devs && *env_devs) ? env_devs : "/dev/event0 /dev/event1";
    char buf[256], cand[64], *tok, *save = NULL;
    int i;

    snprintf(buf, sizeof buf, "%s", devs);
    for (tok = strtok_r(buf, " ", &save); tok && UI.n_evfds < 4; tok = strtok_r(NULL, " ", &save)) {
        int fd = open(tok, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd >= 0) UI.ev_fds[UI.n_evfds++] = fd;
    }

    if (env_touch && *env_touch) {
        try_open_touch_candidate(env_touch, 0);
    } else {
        if (try_open_touch_candidate("/dev/event2", 1) < 0) {
            for (i = 0; i < 32; i++) {
                snprintf(cand, sizeof cand, "/dev/input/event%d", i);
                if (try_open_touch_candidate(cand, 1) == 0) break;
            }
        }
    }
    if (UI.touch_fd < 0) {
        fprintf(stderr, "7h-menu: using Evas pointer input\n");
    }
}

static void on_canvas_mouse(void *data, Evas *e, Evas_Object *obj, void *ev)
{
    int kind = (int)(intptr_t)data;
    int x = 0, y = 0;
    (void)obj; (void)ev;
    if (UI.exited) return;
    if (kind == EVAS_CALLBACK_MOUSE_DOWN) {
        UI.evas_down++;
        UI.touch_dirty = 1;
    } else if (kind == EVAS_CALLBACK_MOUSE_UP) {
        UI.evas_up++;
        UI.touch_dirty = 1;
    }
    evas_pointer_canvas_xy_get(e, &x, &y);
    handle_pointer_stream(OWNER_EVAS, kind, x, y);
}

static void on_canvas_multi(void *data, Evas *e, Evas_Object *obj, void *ev)
{
    int kind = (int)(intptr_t)data;
    nx7_evas_multi_t mev;
    (void)e; (void)obj;
    if (!ev || UI.exited) return;
    memcpy(&mev, ev, sizeof mev);

    if (kind == EVAS_CALLBACK_MULTI_DOWN) {
        UI.multi_down++;
        UI.touch_dirty = 1;
        UI.multi_fingers++;
        if (UI.multi_fingers == 1) {
            UI.multi_dev = mev.device;
            handle_pointer_stream(OWNER_MULTI, EVAS_CALLBACK_MOUSE_DOWN, mev.canvas.x, mev.canvas.y);
        } else {
            /* Multi-finger chord cancels single-finger tap */
            UI.streams[OWNER_MULTI].down = 0;
            if (UI.touch_owner == OWNER_MULTI) UI.touch_dragged = 0;
        }
    } else if (kind == EVAS_CALLBACK_MULTI_UP) {
        UI.multi_up++;
        UI.touch_dirty = 1;
        if (UI.multi_fingers == 1 && mev.device == UI.multi_dev) {
            handle_pointer_stream(OWNER_MULTI, EVAS_CALLBACK_MOUSE_UP, mev.canvas.x, mev.canvas.y);
        }
        if (UI.multi_fingers > 0) UI.multi_fingers--;
    } else if (kind == EVAS_CALLBACK_MULTI_MOVE) {
        if (UI.multi_fingers == 1 && mev.device == UI.multi_dev) {
            handle_pointer_stream(OWNER_MULTI, EVAS_CALLBACK_MOUSE_MOVE, mev.canvas.x, mev.canvas.y);
        }
    }
}

static int key_is(const char *k, const char *kn, const char *s)
{
    return (k && !strcmp(k, s)) || (kn && !strcmp(kn, s));
}

static Eina_Bool on_key_down(void *data, int type, void *ev)
{
    const char *kname = ev ? *((const char *const *)ev) : NULL;
    const char *key   = ev ? *(((const char *const *)ev) + 1) : NULL;
    (void)data; (void)type;

    if (key_is(key, kname, "XF86PowerOff")) {
        UI.exited = 1;
        elm_exit();
        return 1;
    }
    if (key_is(key, kname, "Menu") || key_is(key, kname, "Escape") ||
        key_is(key, kname, "BackSpace")) {
        nav_action(ACT_EXIT, 0);
    } else if (key_is(key, kname, "Up") || key_is(key, kname, "KP_Up") || key_is(key, kname, "KP_8")) {
        nav_action(ACT_UP, 0);
    } else if (key_is(key, kname, "Down") || key_is(key, kname, "KP_Down") || key_is(key, kname, "KP_2")) {
        nav_action(ACT_DOWN, 0);
    } else if (key_is(key, kname, "KP_Left") || key_is(key, kname, "KP_4") ||
               (UI.n_evfds == 0 && key_is(key, kname, "Left"))) {
        nav_action(ACT_LEFT, 0);
    } else if (key_is(key, kname, "KP_Right") || key_is(key, kname, "KP_6") ||
               (UI.n_evfds == 0 && key_is(key, kname, "Right"))) {
        nav_action(ACT_RIGHT, 0);
    } else if (key_is(key, kname, "KP_Enter") || key_is(key, kname, "Return")) {
        nav_action(ACT_OK, 0);
    } else if (key_is(key, kname, "Delete") || key_is(key, kname, "h") || key_is(key, kname, "question")) {
        nav_action(ACT_HELP, 0);
    }
    return 1;
}

static void sim_raw_gesture(int x, int y, int dy)
{
    struct input_event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = EV_ABS; ev.code = ABS_MT_TRACKING_ID; ev.value = 1;  process_touch_ev(&ev);
    ev.type = EV_ABS; ev.code = ABS_MT_POSITION_X;  ev.value = x;  process_touch_ev(&ev);
    ev.type = EV_ABS; ev.code = ABS_MT_POSITION_Y;  ev.value = y;  process_touch_ev(&ev);
    ev.type = EV_SYN; ev.code = SYN_REPORT;         ev.value = 0;  process_touch_ev(&ev);
    ev.type = EV_ABS; ev.code = ABS_MT_POSITION_Y;  ev.value = y + dy; process_touch_ev(&ev);
    ev.type = EV_SYN; ev.code = SYN_REPORT;         ev.value = 0;  process_touch_ev(&ev);
    ev.type = EV_ABS; ev.code = ABS_MT_TRACKING_ID; ev.value = -1; process_touch_ev(&ev);
    ev.type = EV_SYN; ev.code = SYN_REPORT;         ev.value = 0;  process_touch_ev(&ev);
}

int main(int argc, char **argv)
{
    const char *cfg_path = "/opt/usr/7hack/scripts/menu.7hm";
    Evas *evas;
    int i;

    memset(&UI, 0, sizeof UI);
    snprintf(UI.scripts_dir, sizeof UI.scripts_dir, "/opt/usr/7hack/scripts");
    UI.active_col = 0;
    UI.lock_fd = -1;
    for (i = 0; i < 4; i++) UI.ev_fds[i] = -1;
    UI.touch_fd = -1;
    UI.tracked_slot = -1;

    if (argc > 1 && !strcmp(argv[1], "--probe")) {
        int rc = elm_init(argc, argv);
        printf("efl_probe=%d ver=%s\n", rc, NX7_VERSION);
        elm_shutdown();
        return 0;
    }

    if (argc > 1 && (!strcmp(argv[1], "--status") || !strcmp(argv[1], "--test-render-status"))) {
        int test = !strcmp(argv[1], "--test-render-status");
        int first = test ? 4 : 2;
        if (test && argc < first) return 2;
        UI.status_mode = 1;
        for (i = 0; i < STATUS_FIELDS && first + i < argc; i++)
            UI.status_values[i] = argv[first + i];
        if (test) {
            UI.status_page = atoi(argv[3]) == 1;
            render_ui();
            return ui_write_ppm(argv[2], UI.fb, SCR_W, SCR_H) < 0;
        }
    }

    if (argc >= 4 && (!strcmp(argv[1], "--test-render") || !strcmp(argv[1], "--test-render-help"))) {
        cfg_path = argv[2];
        UI.active_col = argc > 7 ? atoi(argv[7]) : 2;
        if (UI.active_col < 0 || UI.active_col > 2) return 2;
        if (!strcmp(argv[1], "--test-render-help")) UI.show_help = 1;
        if (argc > 4) UI.cur_cat = atoi(argv[4]);
        if (argc > 5) UI.cur_grp = atoi(argv[5]);
        if (argc > 6) UI.cur_item = atoi(argv[6]);
        if (UI.active_col == 0 && argc > 4) UI.home_sel = atoi(argv[4]);
        if (parse_menu(cfg_path) < 0) {
            fprintf(stderr, "7h-menu: failed to parse %s\n", cfg_path);
            return 1;
        }
        render_ui();
        if (ui_write_ppm(argv[3], UI.fb, SCR_W, SCR_H) < 0) return 1;
        printf("menu_render_ok out=%s cats=%d help=%d size=%dx%d\n", argv[3], UI.ncats, UI.show_help, SCR_W, SCR_H);
        return 0;
    }

    /* Exercise the full rail -> group -> action touch pipeline and scroll threshold without launching. */
    if (argc == 7 && !strcmp(argv[1], "--test-tap")) {
        int c = atoi(argv[3]), g = atoi(argv[4]), item = atoi(argv[5]), dy = atoi(argv[6]);
        int slot_dy, grow, row, j;
        UI.headless = 2;
        if (parse_menu(argv[2]) < 0 || c < 0 || c >= UI.ncats ||
            g < 0 || g >= UI.cats[c].ngrps || item < 0 || item >= UI.cats[c].grps[g].nitems) return 2;
        slot_dy = RAIL_SPAN / (UI.ncats + 1);
        sim_raw_gesture(RAIL_X + 25, RAIL_Y + (c + 1) * slot_dy + 15, 0);
        if (UI.active_col != 1 || UI.cur_cat != c) return 3;
        for (j = 0; j < g; j++) sim_raw_gesture(220, 445, 0);
        grow = g - UI.grp_scroll;
        if (grow < 0 || grow >= VIS_ROWS) return 3;
        sim_raw_gesture(PANE_X + 25, GRID_Y + grow * ROW_H + 25, 0);
        if (UI.active_col != 2 || UI.cur_grp != g) return 3;
        for (j = 0; j < item; j++) sim_raw_gesture(220, 445, 0);
        row = item - UI.scroll_top;
        if (row < 0 || row >= VIS_ROWS) return 3;
        sim_raw_gesture(240, GRID_Y + row * ROW_H + 30, dy);
        return (abs(dy) >= 48) == !UI.exited ? 0 : 4;
    }

    if (argc >= 4 && !strcmp(argv[1], "--test-nav")) {
        int fd;
        struct input_event ev;
        UI.headless = 1;
        UI.active_col = 2;
        UI.start_ms = 0;
        if (parse_menu(argv[2]) < 0) {
            fprintf(stderr, "7h-menu: failed to parse %s\n", argv[2]);
            return 1;
        }
        fd = open(argv[3], O_RDONLY);
        if (fd < 0) {
            fprintf(stderr, "7h-menu: failed to open %s\n", argv[3]);
            return 1;
        }
        while (!UI.exited && read(fd, &ev, sizeof ev) == (ssize_t)sizeof ev) {
            process_evdev_key(&ev);
        }
        close(fd);
        clamp_nav();
        printf("menu_nav_ok cat=%d grp=%d item=%d scroll=%d col=%d exited=%d steps=%d help=%d\n",
               UI.cur_cat, UI.cur_grp, UI.cur_item, UI.scroll_top,
               UI.active_col, UI.exited, UI.nav_steps, UI.show_help);
        return 0;
    }

    if (!UI.status_mode && argc > 1 && argv[1][0]) cfg_path = argv[1];
    if (!UI.status_mode && argc > 2 && argv[2][0]) {
        snprintf(UI.scripts_dir, sizeof UI.scripts_dir, "%s", argv[2]);
    } else {
        const char *slash = strrchr(cfg_path, '/');
        if (slash && slash > cfg_path) {
            size_t len = (size_t)(slash - cfg_path);
            if (len >= sizeof UI.scripts_dir) len = sizeof UI.scripts_dir - 1;
            memcpy(UI.scripts_dir, cfg_path, len);
            UI.scripts_dir[len] = 0;
        }
    }

    UI.lock_fd = open("/tmp/7h-menu.lock", O_CREAT | O_RDWR | O_CLOEXEC, 0644);
    if (UI.lock_fd >= 0 && flock(UI.lock_fd, LOCK_EX | LOCK_NB) != 0) {
        close(UI.lock_fd);
        return 0;
    }
    {
        FILE *pf = fopen("/tmp/7h-menu.pid", "w");
        if (pf) {
            fprintf(pf, "%d\n", (int)getpid());
            fclose(pf);
        }
    }

    if (!UI.status_mode && parse_menu(cfg_path) < 0) {
        fprintf(stderr, "7h-menu: invalid menu %s\n", cfg_path);
        unlink("/tmp/7h-menu.pid");
        if (UI.lock_fd >= 0) close(UI.lock_fd);
        return 1;
    }

    UI.start_ms = now_ms();
    UI.last_busy_chk_ms = UI.start_ms;
    read_busy_banner(UI.busy_msg, sizeof UI.busy_msg);
    UI.sleep_delta_ms = -1;
    ui_woke_from_suspend(&UI.sleep_delta_ms);
    open_evdevs();
    write_location("open");
    flush_touch_telemetry(1);

    elm_init(argc, argv);
    UI.win = elm_win_add(NULL, "7Hack Menu", ELM_WIN_DIALOG_BASIC);
    if (!UI.win) {
        close_input_fds();
        unlink("/tmp/7h-menu.pid");
        if (UI.lock_fd >= 0) close(UI.lock_fd);
        return 1;
    }
    elm_win_title_set(UI.win, "7Hack Menu");
    elm_win_borderless_set(UI.win, EINA_TRUE);
    evas_object_move(UI.win, 0, 0);
    evas_object_resize(UI.win, SCR_W, SCR_H);

    evas = evas_object_evas_get(UI.win);
    UI.img = evas_object_image_add(evas);
    evas_object_image_colorspace_set(UI.img, EVAS_COLORSPACE_ARGB8888);
    evas_object_image_alpha_set(UI.img, EINA_TRUE);
    evas_object_image_size_set(UI.img, SCR_W, SCR_H);
    evas_object_image_fill_set(UI.img, 0, 0, SCR_W, SCR_H);
    evas_object_image_data_set(UI.img, UI.fb);
    evas_object_resize(UI.img, SCR_W, SCR_H);
    evas_object_show(UI.img);
    elm_win_resize_object_add(UI.win, UI.img);

    evas_object_event_callback_add(UI.img, EVAS_CALLBACK_MOUSE_DOWN, on_canvas_mouse, (void *)(intptr_t)EVAS_CALLBACK_MOUSE_DOWN);
    evas_object_event_callback_add(UI.img, EVAS_CALLBACK_MOUSE_UP,   on_canvas_mouse, (void *)(intptr_t)EVAS_CALLBACK_MOUSE_UP);
    evas_object_event_callback_add(UI.img, EVAS_CALLBACK_MOUSE_MOVE, on_canvas_mouse, (void *)(intptr_t)EVAS_CALLBACK_MOUSE_MOVE);
    evas_object_event_callback_add(UI.img, EVAS_CALLBACK_MULTI_DOWN, on_canvas_multi, (void *)(intptr_t)EVAS_CALLBACK_MULTI_DOWN);
    evas_object_event_callback_add(UI.img, EVAS_CALLBACK_MULTI_UP,   on_canvas_multi, (void *)(intptr_t)EVAS_CALLBACK_MULTI_UP);
    evas_object_event_callback_add(UI.img, EVAS_CALLBACK_MULTI_MOVE, on_canvas_multi, (void *)(intptr_t)EVAS_CALLBACK_MULTI_MOVE);

    render_ui();

    ecore_event_handler_add(ECORE_EVENT_KEY_DOWN, on_key_down, NULL);
    ecore_timer_add(0.03, on_poll_timer, NULL);

    evas_object_show(UI.win);
    elm_win_raise(UI.win);
    elm_win_activate(UI.win);
    evas_object_focus_set(UI.img, EINA_TRUE);

    elm_run();
    write_location("closed");
    flush_touch_telemetry(1);
    unlink("/tmp/7h-menu.pid");
    elm_shutdown();
    close_input_fds();
    if (UI.lock_fd >= 0) close(UI.lock_fd);
    return 0;
}
