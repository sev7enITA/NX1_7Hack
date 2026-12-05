/*
 * 7h-menu - Sony Alpha style 3-column hierarchical EFL menu for Samsung NX1 (7Hack v1.0.2).
 * Dynamically linked against NX1 libc 2.13 + EFL 1.7.99 (softfp ABI, zero pthreads).
 *
 * Navigation & Scrolling:
 *   - Hardware evdev reader (/dev/event0, /dev/event1): D-Pad UP/DOWN/LEFT/RIGHT,
 *     Command Dials JOG1/JOG2/JOG3 CW/CCW, OK, MENU/S1/PB/DEL (non-blocking, zero EVIOCGRAB)
 *   - Touch drag-scroll (/dev/event2): vertical slide on Col 3 scrolls without false tap
 *   - X11 Ecore_Event_Key fallback: ELM_WIN_DIALOG_BASIC + focused window + NX1 KP/arrow keysyms
 *   - Bottom bar: UP / DN step buttons (always active) + CLOSE
 *
 * Layout (720 x 480):
 *   Top bar    (y=0..44)    : Category > Sub-group breadcrumb + item counter + version
 *   Col 1 rail (x=0..84)    : 8 color-coded Sony categories (24x24 icon + crisp label)
 *   Col 2 sub  (x=84..228)  : Up to 6 numbered sub-groups per category ([1]..[6])
 *   Col 3 rows (x=228..720) : 6 spacious rows with title, hint, live ON/OFF or >, + scrollbar
 *   Bottom bar (y=424..480) : UP / DN navigation, live toggle status, CLOSE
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
Evas_Object *evas_object_rectangle_add(Evas *e);
void         evas_object_color_set(Evas_Object *obj, int r, int g, int b, int a);
void         evas_object_move(Evas_Object *obj, int x, int y);
void         evas_object_resize(Evas_Object *obj, int w, int h);
void         evas_object_show(Evas_Object *obj);
void         evas_object_hide(Evas_Object *obj);
void         evas_object_focus_set(Evas_Object *obj, Eina_Bool focus);
void         evas_object_event_callback_add(Evas_Object *obj, int type,
                                            void (*func)(void *d, Evas *e, Evas_Object *o, void *ev),
                                            const void *data);
Ecore_Timer         *ecore_timer_add(double in, Eina_Bool (*func)(void *data), const void *data);
Ecore_Event_Handler *ecore_event_handler_add(int type, Eina_Bool (*func)(void *d, int t, void *ev), const void *data);
extern int ECORE_EVENT_KEY_DOWN;

#define SCR_W       720
#define SCR_H       480
#define TOP_H       44
#define BOT_Y       424
#define RAIL_W      84
#define SUB_X       84
#define SUB_W       144
#define ITEM_X      228
#define ITEM_W      (SCR_W - ITEM_X)
#define CAT_H       47
#define ROW_H       63
#define MAX_CATS    8
#define MAX_GRPS    6
#define MAX_ITEMS   16
#define VIS_ROWS    6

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

typedef struct {
    char label[40];
    char hint[48];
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

static struct {
    menu_cat_t cats[MAX_CATS];
    int ncats;
    int cur_cat;
    int cur_grp;
    int cur_item;
    int scroll_top;
    int active_col; /* 0=cat, 1=grp, 2=item */
    char scripts_dir[256];
    char status_msg[128];
    char busy_msg[128];
    long last_busy_chk_ms;
    uint32_t fb[SCR_W * SCR_H];
    Evas_Object *win;
    Evas_Object *img;
    int lock_fd;
    int ev_fds[4];
    int n_evfds;
    int touch_fd;
    int touch_ymax;
    int touch_down;
    int touch_in_col3;
    int touch_dragged;
    int touch_x;
    int touch_y;
    int touch_anchor_y;
    int down_row;
    long start_ms;
    long sleep_delta_ms;
    int last_act;
    int last_act_src;
    long last_act_ms;
    int headless;
    int exited;
    int nav_steps;
    int show_help;
} UI;

static const char *busy_file_path(void)
{
    const char *bf = getenv("SEVENH_BUSY_FILE");
    return (bf && *bf) ? bf : "/tmp/7h-busy";
}

static void write_busy_file(const char *path, pid_t pid, pid_t pgid, long start_sec,
                            const char *label, const char *stage)
{
    char tmp[256];
    FILE *f;
    snprintf(tmp, sizeof tmp, "%s.tmp.%d", path, (int)getpid());
    f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "PID=%d\nPGID=%d\nSTART=%ld\nLABEL=%s\nSTAGE=%s\n",
            (int)pid, (int)pgid, start_sec,
            label && label[0] ? label : "7Hack Job",
            stage && stage[0] ? stage : "Running...");
    fclose(f);
    rename(tmp, path);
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
        else if (!strncmp(line, "LABEL=", 6) && lbl_out && lblsz) snprintf(lbl_out, lblsz, "%s", line + 6);
        else if (!strncmp(line, "STAGE=", 6) && stg_out && stgsz) snprintf(stg_out, stgsz, "%s", line + 6);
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
    if (UI.ncats <= 0) return;
    if (UI.cur_cat < 0) UI.cur_cat = 0;
    if (UI.cur_cat >= UI.ncats) UI.cur_cat = UI.ncats - 1;
    c = &UI.cats[UI.cur_cat];
    if (c->ngrps <= 0) { UI.cur_grp = 0; UI.cur_item = 0; UI.scroll_top = 0; return; }
    if (UI.cur_grp < 0) UI.cur_grp = 0;
    if (UI.cur_grp >= c->ngrps) UI.cur_grp = c->ngrps - 1;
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
      "HANDHELD SUPER-RESOLUTION (56MP / 112MP / 28MP)\n"
      "What it does: Arms and waits for your Shutter S2 press (or 5s countdown if chosen/unavailable), captures 4 frames, and fuses sub-pixel tremor into higher resolution.\n"
      "How to use: Select mode, focus with half-press S1, then press Shutter S2 when ready (MENU cancels). View results in 'Browse 7Hack Photos'!\n"
      "Output: Saved in DCIM/1017HACK/SR*.JPG using your JPEG Quality setting." },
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
      "PRECISION CDAF & PORTRAIT EYE-ZONE AF\n"
      "What it does: Overrides rough PDAF stops with a 2-stage Tenengrad + Laplacian lens-motor sweep + parabolic vertex lock on target.\n"
      "How to use: Switch lens/body to MF or AF, frame subject in Center (or Upper 1/3 portrait zone) and press OK. Lens locks sharpest plane automatically." },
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
    { "lut_develop.sh",
      "3D LUT FILM DEVELOP (LUMIX / FUJI / FILM)\n"
      "What it does: Applies a 17x17x17 .cube 3D LUT (Panasonic LUMIX Real Time, Fujifilm Sims, Portra, Tri-X) onto your latest DCIM JPEG (<4MB RAM).\n"
      "How to use: Shoot a JPEG first (Neutral/Standard recommended), then select any LUT preset. Graded copy saves to DCIM/1017HACK/LUT_*.JPG." },
    { "auto_lut.sh",
      "AUTO-LUT ON NEW SHOTS\n"
      "What it does: Keeps Live LUT active on LCD AND automatically bakes the selected LUT into a Playback-visible DCIM/1017HACK/LUT_*.JPG every time you take a new photo!\n"
      "How to use: Toggle ON, pick any Live LUT or .7hr recipe, then shoot normally." },
    { "lut_live.sh",
      "LIVE REAL-TIME LCD LUT PREVIEW\n"
      "What it does: Renders your chosen LUMIX or Fujifilm 3D LUT directly over the rear LCD Live View via DP PPU tap (non-destructive, zero baked files).\n"
      "How to use: Run on rear LCD (not EVF). Pick 'Live LUT: OFF' in the same group to return to normal Live View." },
    { "lut3d_probe.sh",
      "HARDWARE 3D-LUT PROBE (libudd5.so)\n"
      "What it does: Runs a read-only probe of DRIMe V libudd5.so and verifies all installed 17^3 .cube LUT files on the SD card." },
    { "scopes.sh",
      "REAL-TIME VIDEO & EXPOSURE SCOPES\n"
      "What it does: Overlays live DP PPU scopes over rear LCD: Waveform, RGB Parade, False Color IRE map, Clipping Zebras, Dual-Color Optical Peaking + Sharpness Bar, or Histogram.\n"
      "How to use: Requires rear LCD active. Pick 'Turn Scopes Off' / 'Turn Focus HUD Off' when finished." },
    { "ettr.sh",
      "ETTR HIGHLIGHT HEADROOM METER\n"
      "What it does: Samples live P99.5 highlight headroom from the DP PPU display processor and calculates exact 1/3-EV dial shift to maximize dynamic range under 95% IRE clipping.\n"
      "How to use: Frame your scene and press OK to read the recommended +/- EV dial adjustment." },
    { "motion_capture.sh",
      "MOTION-TRAP AUTO SHUTTER\n"
      "What it does: Builds an EMA background model of the center ROI and fires the shutter automatically whenever a moving subject enters.\n"
      "How to use: Put NX1 on tripod/surface, frame the zone (e.g. bird feeder or doorway) and press OK." },
    { "precapture.sh",
      "PRE-CAPTURE LIVE-VIEW RING BUFFER (10 FRAMES)\n"
      "What it does: Continuously buffers the last 10 Live View JPEG frames in RAM (/tmp/7h-ring) and flushes them chronologically when triggered.\n"
      "How to use: Enable toggle ON while shooting action, or turn OFF anytime to free RAM." },
    { "film_mode.sh",
      "ANALOG FILM-CAMERA MODE (36-EXP ROLL)\n"
      "What it does: Disables post-shot Quick Review (Q-View OFF, pref 0x210) and tracks a 36-frame roll journal so you shoot like an analog film body." },
    { "live_composite.sh",
      "LIVE COMPOSITE (LIGHT TRAILS / STAR TRAILS)\n"
      "What it does: Blends bright pixels across multiple JPEGs (per-pixel Lighten Max) without overexposing dark sky/buildings.\n"
      "How to use: Shoot a burst or series of shots in M mode on tripod, then run Live Composite to merge light trails into DCIM/1017HACK/COMP*.JPG." },
    { "live_nd.sh",
      "LIVE ND (COMPUTATIONAL LONG EXPOSURE)\n"
      "What it does: Averages multiple handheld or tripod JPEGs in DCIM to simulate a slow-shutter ND filter (silky water/clouds, lower noise).\n"
      "How to use: Shoot 4-8 quick frames, then press OK to generate the averaged result in DCIM/1017HACK/LVND*.JPG." },
    { "live_gnd.sh",
      "LIVE GND (DIGITAL GRADUATED ND BLEND)\n"
      "What it does: Blends a dark-sky shot and a bright-foreground shot across a smooth cubic-Hermite horizon transition.\n"
      "How to use: Shoot 2 frames (bright foreground, then dark sky), press OK; merged JPEG saves in DCIM/1017HACK/LGND*.JPG." },
    { "astro_stack.sh",
      "ASTRO STACK + DARK-FRAME SUBTRACTION\n"
      "What it does: Subtracts a dark master frame and runs outlier-clipped averaging across sky frames (saves to DCIM/1017HACK/ASTR*.JPG).\n"
      "How to use: Shoot 1 lens-cap dark frame -> 'Set Last as Dark Frame', then shoot sky frames and run Astro Stack!" },
    { "bulb.sh",
      "LONG-EXPOSURE BULB TIMER\n"
      "What it does: Holds timed exposures beyond Samsung's 30s limit.\n"
      "How to use: Set Mode Dial to M and shutter speed to BULB, then launch Bulb Timer and choose exposure seconds." },
    { "hdr.sh",
      "EXTENDED HDR BRACKET BURSTS\n"
      "What it does: Automates multi-step AE exposure bracketing bursts cleanly for high-contrast scenes." },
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
    { "splash.sh",
      "BOOT CONFIRMATION SPLASH (4s TOAST)\n"
      "What it does: Shows a clean 4-second bottom toast + SD LED blink confirming 7Hack is active at boot, then disappears automatically." },
    { "boot_blink.sh",
      "SD LED BOOT CONFIRMATION\n"
      "What it does: Blinks the card activity LED when 7Hack finishes starting in background." },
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
    { "webremote.sh",
      "WEB REMOTE v2 PWA (PHONE LIVE VIEW & CONTROL)\n"
      "What it does: Starts httpd (:8080) with live MJPEG viewfinder, Tap-AF, Auto-ETTR, recipe switcher, and browser GPS geotagging. Connect NX1 to phone/PC via Wi-Fi or USB RNDIS." },
    { "webremote_off.sh",
      "STOP WEB REMOTE SERVER\n"
      "What it does: Stops the busybox httpd Web Remote daemon to save power." },
    { "webremote_pw.sh",
      "SET WEB REMOTE PASSWORD\n"
      "What it does: Updates Basic-Auth credentials used to protect Web Remote v2 (:8080)." },
    { "usb_rndis.sh",
      "USB RNDIS ETHERNET TETHERING (192.168.77.1)\n"
      "What it does: Configures USB 3.0 gadget in RNDIS Ethernet mode without triggering Mass Storage unmount. Open http://192.168.77.1:8080 on laptop/tablet." },
    { "geotag_recent.sh",
      "GPS GEOTAG & VERTICAL EXIF TAGGER\n"
      "What it does: Writes lossless APP1 Exif GPS coordinates (captured from Web Remote phone GPS) or sets EXIF Orientation=6 on your latest DCIM JPEG without re-encoding." },
    { "upload.sh",
      "INCREMENTAL FTP PHOTO UPLOAD\n"
      "What it does: Uploads new DCIM photos via ftpput using credentials stored in SD/7hack-upload." },
    { "telnet_now.sh",
      "PASSWORD-GUARDED TELNET SHELL\n"
      "What it does: Starts telnetd (/bin/login with salted SHA-256) and shows current IP for developer access." },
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
      "What it does: Exports dmesg, 7h-keys, menu and HUD logs into SD/7hack/logs/ for review or support." },
    { "killswitch_toggle.sh",
      "ARM SD BOOT KILL SWITCH (7hack-off)\n"
      "What it does: Creates /sdcard/7hack-off so 7Hack pauses cleanly at next cold boot (no flash changes). To re-enable later, delete 7hack-off from SD on a PC/phone." },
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

static void render_ui(void)
{
    int i;
    menu_cat_t *cat;
    menu_grp_t *grp;
    char crumb[80], cnt_buf[40];
    int has_sb, row_w, pill_x;

    clamp_nav();
    cat = &UI.cats[UI.cur_cat];
    grp = &cat->grps[UI.cur_grp];
    has_sb = (grp->nitems > VIS_ROWS);
    row_w  = has_sb ? (ITEM_W - 10) : (ITEM_W - 4);
    pill_x = has_sb ? (SCR_W - 82) : (SCR_W - 78);

    /* 1. Backgrounds & layout dividers */
    ui_fill(UI.fb, SCR_W, SCR_H, UI_COL_BG);
    ui_rect_fill(UI.fb, SCR_W, SCR_H, 0, 0, SCR_W, TOP_H, UI_COL_TOPBAR);
    ui_rect_fill(UI.fb, SCR_W, SCR_H, 0, TOP_H, RAIL_W, BOT_Y - TOP_H, UI_COL_RAIL);
    ui_rect_fill(UI.fb, SCR_W, SCR_H, SUB_X, TOP_H, SUB_W, BOT_Y - TOP_H, UI_COL_SUBCOL);
    ui_rect_fill(UI.fb, SCR_W, SCR_H, ITEM_X, TOP_H, ITEM_W, BOT_Y - TOP_H, UI_COL_PANEL);
    ui_rect_fill(UI.fb, SCR_W, SCR_H, 0, BOT_Y, SCR_W, SCR_H - BOT_Y, UI_COL_TOPBAR);

    ui_rect_fill(UI.fb, SCR_W, SCR_H, 0, TOP_H - 2, SCR_W, 2, cat->color);
    ui_vline(UI.fb, SCR_W, SCR_H, RAIL_W - 1, TOP_H, BOT_Y - TOP_H, UI_COL_BORDER);
    ui_vline(UI.fb, SCR_W, SCR_H, ITEM_X - 1, TOP_H, BOT_Y - TOP_H, UI_COL_BORDER);
    ui_hline(UI.fb, SCR_W, SCR_H, 0, BOT_Y, SCR_W, UI_COL_BORDER);

    /* 2. Top breadcrumb & counter */
    snprintf(crumb, sizeof crumb, "%s > %s", cat->full_title, grp->nitems > 0 ? grp->name : "");
    ui_aa_text_clip(UI.fb, SCR_W, SCR_H, &nx7_font_lg, 14, 13, crumb, 470, UI_COL_TEXT);
    snprintf(cnt_buf, sizeof cnt_buf, "%d/%d   7H v%s",
             grp->nitems > 0 ? UI.cur_item + 1 : 0, grp->nitems, NX7_VERSION);
    ui_aa_text_right(UI.fb, SCR_W, SCR_H, &nx7_font_md, SCR_W - 14, 14, cnt_buf, UI_COL_AMBER);

    /* 3. Column 1: 8 Sony Category Tabs */
    for (i = 0; i < UI.ncats; i++) {
        int cy = TOP_H + i * CAT_H;
        int sel = (i == UI.cur_cat);
        uint32_t tab_bg = sel ? ((UI.active_col == 0) ? 0xFF3A2A20U : 0xFF282E38U) : UI_COL_RAIL;
        uint32_t ico_col = sel ? UI_COL_TEXT : UI.cats[i].color;
        if (sel) {
            ui_rrect_fill(UI.fb, SCR_W, SCR_H, 2, cy + 1, RAIL_W - 5, CAT_H - 3, 5, tab_bg);
            ui_rrect_fill(UI.fb, SCR_W, SCR_H, 2, cy + 3, 5, CAT_H - 7, 2, UI.cats[i].color);
            if (UI.active_col == 0)
                ui_rrect_stroke(UI.fb, SCR_W, SCR_H, 2, cy + 1, RAIL_W - 5, CAT_H - 3, 5, 2, UI_COL_SEL_BORDER);
        } else {
            ui_rect_fill(UI.fb, SCR_W, SCR_H, 0, cy, RAIL_W - 1, CAT_H - 1, tab_bg);
        }
        ui_draw_icon24_aa(UI.fb, SCR_W, SCR_H, 30, cy + 4, UI.cats[i].icon_id, ico_col);
        ui_aa_text_center(UI.fb, SCR_W, SCR_H, &nx7_font_sm, RAIL_W / 2, cy + 31,
                          UI.cats[i].short_label, sel ? UI_COL_TEXT : UI_COL_MUTED);
        ui_hline(UI.fb, SCR_W, SCR_H, 6, cy + CAT_H - 1, RAIL_W - 12, 0xFF1E222AU);
    }

    /* 4. Column 2: Numbered Sub-groups */
    for (i = 0; i < cat->ngrps; i++) {
        int gy = TOP_H + i * ROW_H;
        int sel = (i == UI.cur_grp);
        char num[16];
        if (sel) {
            ui_rrect_fill(UI.fb, SCR_W, SCR_H, SUB_X + 2, gy + 2, SUB_W - 5, ROW_H - 5, 5,
                          (UI.active_col == 1) ? 0xFF3A2A20U : 0xFF272E3AU);
            ui_rrect_fill(UI.fb, SCR_W, SCR_H, SUB_X + 2, gy + 4, 3, ROW_H - 9, 1, cat->color);
            if (UI.active_col == 1)
                ui_rrect_stroke(UI.fb, SCR_W, SCR_H, SUB_X + 2, gy + 2, SUB_W - 5, ROW_H - 5, 5, 2, UI_COL_SEL_BORDER);
        } else {
            ui_rect_fill(UI.fb, SCR_W, SCR_H, SUB_X, gy, SUB_W - 1, ROW_H - 1, UI_COL_SUBCOL);
        }
        snprintf(num, sizeof num, "%d", i + 1);
        ui_pill_aa(UI.fb, SCR_W, SCR_H, SUB_X + 8, gy + 19, 23, 24, 5,
                   sel ? cat->color : 0xFF2A313DU, sel ? cat->color : UI_COL_BORDER);
        ui_aa_text_center(UI.fb, SCR_W, SCR_H, &nx7_font_md, SUB_X + 19, gy + 24, num, UI_COL_TEXT);
        ui_aa_text_clip(UI.fb, SCR_W, SCR_H, &nx7_font_md, SUB_X + 36, gy + 23, cat->grps[i].name,
                        SUB_W - 41, sel ? UI_COL_TEXT : UI_COL_MUTED);
        ui_hline(UI.fb, SCR_W, SCR_H, SUB_X + 8, gy + ROW_H - 1, SUB_W - 16, 0xFF232933U);
    }

    /* 5. Column 3: Visible Items (6 rows max) */
    for (i = 0; i < VIS_ROWS; i++) {
        int idx = UI.scroll_top + i;
        int ry = TOP_H + i * ROW_H;
        if (idx >= grp->nitems) break;
        menu_item_t *it = &grp->items[idx];
        int sel = (idx == UI.cur_item);
        uint32_t row_bg = sel ? ((UI.active_col == 2) ? UI_COL_SEL : 0xFF3A281CU)
                              : ((i & 1) ? UI_COL_ROW_ALT : UI_COL_PANEL);

        if (sel && UI.active_col == 2) {
            ui_rrect_grad_v(UI.fb, SCR_W, SCR_H, ITEM_X + 4, ry + 3, row_w - 4, ROW_H - 6, 6, 0xFFE85C12U, 0xFFC43F08U);
            ui_rrect_stroke(UI.fb, SCR_W, SCR_H, ITEM_X + 4, ry + 3, row_w - 4, ROW_H - 6, 6, 2, UI_COL_SEL_BORDER);
        } else if (sel) {
            ui_rrect_fill(UI.fb, SCR_W, SCR_H, ITEM_X + 4, ry + 3, row_w - 4, ROW_H - 6, 6, row_bg);
            ui_rrect_stroke(UI.fb, SCR_W, SCR_H, ITEM_X + 4, ry + 3, row_w - 4, ROW_H - 6, 6, 2, UI_COL_AMBER);
        } else {
            ui_rrect_fill(UI.fb, SCR_W, SCR_H, ITEM_X + 4, ry + 2, row_w - 4, ROW_H - 4, 4, row_bg);
            ui_hline(UI.fb, SCR_W, SCR_H, ITEM_X + 10, ry + ROW_H - 1, row_w - 16, 0xFF282F3AU);
        }

        ui_aa_text_clip(UI.fb, SCR_W, SCR_H, &nx7_font_lg, ITEM_X + 16, ry + 11, it->label, row_w - 102, UI_COL_TEXT);
        if (it->hint[0]) {
            ui_aa_text_clip(UI.fb, SCR_W, SCR_H, &nx7_font_sm, ITEM_X + 17, ry + 39, it->hint, row_w - 104,
                            sel ? 0xFFFFE5D0U : UI_COL_MUTED);
        }

        if (it->is_chk) {
            uint32_t pbg = it->enabled ? UI_COL_ON_BG : UI_COL_OFF_BG;
            uint32_t pbd = it->enabled ? UI_COL_ON_FG : UI_COL_OFF_FG;
            const char *st = it->enabled ? "ON" : "OFF";
            ui_pill_aa(UI.fb, SCR_W, SCR_H, pill_x, ry + 17, 64, 28, 7, pbg, pbd);
            ui_aa_text_center(UI.fb, SCR_W, SCR_H, &nx7_font_sm, pill_x + 32, ry + 26, st, pbd);
        } else {
            ui_aa_text(UI.fb, SCR_W, SCR_H, &nx7_font_lg, ITEM_X + row_w - 24, ry + 22, ">",
                       sel ? UI_COL_TEXT : UI_COL_AMBER);
        }
    }

    /* 5b. Right-edge scrollbar when Col 3 has > VIS_ROWS items */
    if (has_sb) {
        int track_y = TOP_H + 4;
        int track_h = BOT_Y - TOP_H - 8;
        int thumb_h = (track_h * VIS_ROWS) / grp->nitems;
        int max_scroll = grp->nitems - VIS_ROWS;
        int thumb_y;
        if (thumb_h < 28) thumb_h = 28;
        thumb_y = track_y + ((max_scroll > 0) ? ((track_h - thumb_h) * UI.scroll_top) / max_scroll : 0);
        ui_rrect_fill(UI.fb, SCR_W, SCR_H, SCR_W - 6, track_y, 4, track_h, 2, 0xFF252C36U);
        ui_rrect_fill(UI.fb, SCR_W, SCR_H, SCR_W - 6, thumb_y, 4, thumb_h, 2, UI_COL_AMBER);
    }

    /* 6. Bottom Bar: UP/DN, Hint/Status, ? GUIDE, CLOSE */
    {
        ui_pill_aa(UI.fb, SCR_W, SCR_H, 8, BOT_Y + 7, 74, 42, 7, 0xFF253042U, UI_COL_CYAN);
        ui_aa_text_center(UI.fb, SCR_W, SCR_H, &nx7_font_md, 45, BOT_Y + 21, "UP", UI_COL_TEXT);

        ui_pill_aa(UI.fb, SCR_W, SCR_H, 88, BOT_Y + 7, 74, 42, 7, 0xFF253042U, UI_COL_CYAN);
        ui_aa_text_center(UI.fb, SCR_W, SCR_H, &nx7_font_md, 125, BOT_Y + 21, "DN", UI_COL_TEXT);

        if (UI.status_msg[0]) {
            ui_aa_text_clip(UI.fb, SCR_W, SCR_H, &nx7_font_sm, 172, BOT_Y + 22, UI.status_msg, 316, UI_COL_ON_FG);
        } else if (UI.busy_msg[0]) {
            ui_aa_text_clip(UI.fb, SCR_W, SCR_H, &nx7_font_sm, 172, BOT_Y + 22, UI.busy_msg, 316, UI_COL_AMBER);
        } else {
            char nav_info[80];
            int total_pg = (grp->nitems + VIS_ROWS - 1) / VIS_ROWS;
            int cur_pg = (UI.cur_item / VIS_ROWS) + 1;
            if (total_pg < 1) total_pg = 1;
            snprintf(nav_info, sizeof nav_info, "Pg %d/%d | Dial/Pad | OK:Run | DEL:Guide", cur_pg, total_pg);
            ui_aa_text_clip(UI.fb, SCR_W, SCR_H, &nx7_font_sm, 172, BOT_Y + 22, nav_info, 316, UI_COL_MUTED);
        }

        ui_pill_aa(UI.fb, SCR_W, SCR_H, SCR_W - 224, BOT_Y + 7, 96, 42, 7, 0xFF1A2838U, UI_COL_CYAN);
        ui_aa_text_center(UI.fb, SCR_W, SCR_H, &nx7_font_md, SCR_W - 176, BOT_Y + 21, "? GUIDE", UI_COL_AMBER);

        ui_pill_aa(UI.fb, SCR_W, SCR_H, SCR_W - 122, BOT_Y + 7, 114, 42, 8, 0xFF3A1B1BU, 0xFFE5534BU);
        ui_aa_text_center(UI.fb, SCR_W, SCR_H, &nx7_font_lg, SCR_W - 65, BOT_Y + 19, "CLOSE", UI_COL_TEXT);
    }

    /* 7. Optional Interactive Field Guide Modal */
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
                          "OK / MENU / Tap anywhere to close   |   DEL / FN / AEL: Help", UI_COL_AMBER);
    }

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
            int sync_p[2] = { -1, -1 };
            int track_busy = 0;
            const char *bf = busy_file_path();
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
            fprintf(stderr, "[7h-menu] run: %s\n", cmd_line);
            fflush(stderr);
            if (!boot_mode && strstr(cmd_line, "stop_job.sh") == NULL && strstr(cmd_line, "viewer.sh") == NULL) {
                track_busy = 1;
                setenv("SEVENH_BUSY_FILE", bf, 1);
                if (pipe(sync_p) != 0) { sync_p[0] = sync_p[1] = -1; }
            }
            p3 = fork();
            if (p3 == 0) {
                if (sync_p[1] >= 0) close(sync_p[1]);
                if (sync_p[0] >= 0) {
                    char ch;
                    if (read(sync_p[0], &ch, 1) < 0) {}
                    close(sync_p[0]);
                }
                if (!boot_mode) {
                    int afd = open(actfile, O_WRONLY | O_CREAT | O_TRUNC, 0644);
                    if (afd >= 0) { dup2(afd, 1); dup2(afd, 2); close(afd); }
                }
                execl("/bin/sh", "sh", "-c", cmd_line, (char *)NULL);
                _exit(127);
            }
            if (track_busy && sync_p[0] >= 0) close(sync_p[0]);
            if (p3 < 0) {
                if (track_busy && sync_p[1] >= 0) close(sync_p[1]);
                _exit(127);
            }
            if (track_busy) {
                write_busy_file(bf, p3, getpid(), (long)tv0.tv_sec, label, "Running...");
                if (sync_p[1] >= 0) {
                    if (write(sync_p[1], "1", 1) < 0) {}
                    close(sync_p[1]);
                }
            }
            while (waitpid(p3, &st, 0) < 0 && errno == EINTR) ;
            gettimeofday(&tv1, NULL);
            rc = WIFEXITED(st) ? WEXITSTATUS(st) : (WIFSIGNALED(st) ? 128 + WTERMSIG(st) : 1);
            if (track_busy) {
                int bpid = read_busy_pid(bf, NULL, NULL, 0, NULL, 0);
                if (bpid == (int)p3) unlink(bf);
            }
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
                        fflush(tf);
                        fsync(fileno(tf));
                        fclose(tf);
                    }
                    if (rc != 0) {
                        snprintf(sdlog, sizeof sdlog, "%s/actions.log", logdir);
                        sf = fopen(sdlog, "a");
                        if (sf) {
                            fprintf(sf, "exit=%d cmd=%s\n", rc, cmd_line);
                            fflush(sf);
                            fsync(fileno(sf));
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
        render_ui();
        return;
    }

    /* Action button: detach script silently with popups enabled, hide window, exit menu */
    snprintf(cmd, sizeof cmd, "\"%s\"/%s", UI.scripts_dir, it->script);
    if (UI.win) evas_object_hide(UI.win);
    unlink("/tmp/7h-menu.pid");
    spawn_detached_sh(cmd, it->label, 0);
    UI.exited = 1;
    elm_exit();
}

static void nav_action(int act, int src)
{
    long now;
    menu_cat_t *c;
    menu_grp_t *g;

    if (act == ACT_NONE || UI.ncats <= 0) return;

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
    UI.nav_steps++;

    if (UI.show_help) {
        UI.show_help = 0;
        if (!UI.headless) render_ui();
        return;
    }

    if (act == ACT_HELP) {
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
            UI.cur_cat = (UI.cur_cat > 0) ? (UI.cur_cat - 1) : (UI.ncats - 1);
            UI.cur_grp = 0; UI.cur_item = 0; UI.scroll_top = 0;
        } else if (UI.active_col == 1) {
            if (UI.cur_grp > 0) {
                UI.cur_grp--;
            } else {
                UI.cur_cat = (UI.cur_cat > 0) ? (UI.cur_cat - 1) : (UI.ncats - 1);
                UI.cur_grp = UI.cats[UI.cur_cat].ngrps > 0 ? UI.cats[UI.cur_cat].ngrps - 1 : 0;
            }
            UI.cur_item = 0; UI.scroll_top = 0;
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
                g = (c->ngrps > 0) ? &c->grps[UI.cur_grp] : NULL;
                UI.cur_item = (g && g->nitems > 0) ? (g->nitems - 1) : 0;
                UI.scroll_top = 0;
            }
        }
        break;
    case ACT_DOWN:
    case ACT_DIAL_DOWN:
        if (UI.active_col == 0) {
            UI.cur_cat = (UI.cur_cat + 1 < UI.ncats) ? (UI.cur_cat + 1) : 0;
            UI.cur_grp = 0; UI.cur_item = 0; UI.scroll_top = 0;
        } else if (UI.active_col == 1) {
            if (UI.cur_grp + 1 < c->ngrps) {
                UI.cur_grp++;
            } else {
                UI.cur_cat = (UI.cur_cat + 1 < UI.ncats) ? (UI.cur_cat + 1) : 0;
                UI.cur_grp = 0;
            }
            UI.cur_item = 0; UI.scroll_top = 0;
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
                UI.cur_item = 0;
                UI.scroll_top = 0;
            }
        }
        break;
    case ACT_OK:
        if (UI.active_col < 2) {
            UI.active_col++;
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
    case 127: /* NXKEY_MENU */
    case 1:   /* KEY_ESC */
    case 125: /* NXKEY_S1 */
    case 183: /* NXKEY_PB */
        if (can_ok_exit) act = ACT_EXIT;
        break;
    default:
        break;
    }
    if (act != ACT_NONE) nav_action(act, 1);
}

static int norm_touch_y(int raw)
{
    /* Only rescale genuine HDMI virtual-screen coordinates (> SCR_H), never normal 0..479 LCD touches */
    if (UI.touch_ymax > 500 && raw >= SCR_H) {
        int y = (raw * SCR_H) / UI.touch_ymax;
        if (y < 0) y = 0;
        if (y >= SCR_H) y = SCR_H - 1;
        return y;
    }
    return raw;
}

static void process_touch_ev(const struct input_event *ev)
{
    if (ev->type == EV_ABS) {
        if (ev->code == ABS_MT_POSITION_X || ev->code == ABS_X) {
            UI.touch_x = ev->value;
        } else if (ev->code == ABS_MT_POSITION_Y || ev->code == ABS_Y) {
            UI.touch_y = norm_touch_y(ev->value);
        } else if (ev->code == ABS_MT_TRACKING_ID) {
            if (ev->value < 0) {
                UI.touch_down = 0;
                UI.touch_in_col3 = 0;
            } else {
                UI.touch_down = 1;
                UI.touch_dragged = 0;
                UI.touch_anchor_y = UI.touch_y;
            }
        }
    } else if (ev->type == EV_KEY && ev->code == BTN_TOUCH) {
        if (ev->value == 0) {
            UI.touch_down = 0;
            UI.touch_in_col3 = 0;
        } else {
            UI.touch_down = 1;
            UI.touch_dragged = 0;
            UI.touch_anchor_y = UI.touch_y;
        }
    } else if (ev->type == EV_SYN && ev->code == SYN_REPORT && UI.touch_down) {
        if (!UI.touch_in_col3 && UI.touch_x >= ITEM_X && UI.touch_y >= TOP_H && UI.touch_y < BOT_Y) {
            UI.touch_in_col3 = 1;
            UI.touch_anchor_y = UI.touch_y;
        }
        if (UI.touch_in_col3) {
            int dy = UI.touch_y - UI.touch_anchor_y;
            if (dy <= -48) {
                UI.touch_dragged = 1;
                UI.touch_anchor_y = UI.touch_y;
                nav_action(ACT_DOWN, 2);
            } else if (dy >= 48) {
                UI.touch_dragged = 1;
                UI.touch_anchor_y = UI.touch_y;
                nav_action(ACT_UP, 2);
            }
        }
    }
}

static void drain_touch_fd(void)
{
    struct input_event ev;
    if (UI.touch_fd < 0) return;
    while (read(UI.touch_fd, &ev, sizeof ev) == (ssize_t)sizeof ev) {
        process_touch_ev(&ev);
    }
}

static Eina_Bool on_poll_timer(void *data)
{
    int i;
    long now;
    struct input_event ev;
    (void)data;

    if (ui_woke_from_suspend(&UI.sleep_delta_ms)) {
        UI.exited = 1;
        unlink("/tmp/7h-menu.pid");
        elm_exit();
        return EINA_FALSE;
    }

    now = now_ms();
    if (now - UI.last_busy_chk_ms >= 1000) {
        char nb[128];
        UI.last_busy_chk_ms = now;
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

static void open_evdevs(void)
{
    const char *env_devs = getenv("SEVENH_MENU_DEVS");
    const char *env_touch = getenv("SEVENH_MENU_TOUCH");
    const char *devs = (env_devs && *env_devs) ? env_devs : "/dev/event0 /dev/event1";
    const char *tdev = (env_touch && *env_touch) ? env_touch : "/dev/event2";
    char buf[256], *tok, *save = NULL;

    snprintf(buf, sizeof buf, "%s", devs);
    for (tok = strtok_r(buf, " ", &save); tok && UI.n_evfds < 4; tok = strtok_r(NULL, " ", &save)) {
        int fd = open(tok, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd >= 0) UI.ev_fds[UI.n_evfds++] = fd;
    }

    UI.touch_fd = open(tdev, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (UI.touch_fd >= 0) {
        struct input_absinfo ai;
        if (ioctl(UI.touch_fd, EVIOCGABS(ABS_MT_POSITION_Y), &ai) == 0 && ai.maximum > ai.minimum) {
            UI.touch_ymax = ai.maximum;
        } else if (ioctl(UI.touch_fd, EVIOCGABS(ABS_Y), &ai) == 0 && ai.maximum > ai.minimum) {
            UI.touch_ymax = ai.maximum;
        }
    }
}

static void on_hit_cat(void *data, Evas *e, Evas_Object *obj, void *ev)
{
    int idx = (int)(intptr_t)data;
    (void)e; (void)obj; (void)ev;
    if (UI.show_help) { UI.show_help = 0; render_ui(); return; }
    if (idx >= 0 && idx < UI.ncats) {
        UI.cur_cat = idx;
        UI.cur_grp = 0;
        UI.cur_item = 0;
        UI.scroll_top = 0;
        UI.active_col = 1;
        UI.status_msg[0] = 0;
        render_ui();
    }
}

static void on_hit_grp(void *data, Evas *e, Evas_Object *obj, void *ev)
{
    int idx = (int)(intptr_t)data;
    menu_cat_t *c = &UI.cats[UI.cur_cat];
    (void)e; (void)obj; (void)ev;
    if (UI.show_help) { UI.show_help = 0; render_ui(); return; }
    if (idx >= 0 && idx < c->ngrps) {
        UI.cur_grp = idx;
        UI.cur_item = 0;
        UI.scroll_top = 0;
        UI.active_col = 2;
        UI.status_msg[0] = 0;
        render_ui();
    }
}

static void on_hit_row_down(void *data, Evas *e, Evas_Object *obj, void *ev)
{
    int row = (int)(intptr_t)data;
    int idx = UI.scroll_top + row;
    menu_grp_t *g = &UI.cats[UI.cur_cat].grps[UI.cur_grp];
    (void)e; (void)obj; (void)ev;
    if (UI.show_help) return;
    UI.down_row = -1;
    UI.touch_dragged = 0;
    UI.touch_in_col3 = 0;
    if (idx >= 0 && idx < g->nitems) {
        UI.down_row = row;
        UI.cur_item = idx;
        UI.active_col = 2;
        UI.status_msg[0] = 0;
        render_ui();
    }
}

static void on_hit_row_up(void *data, Evas *e, Evas_Object *obj, void *ev)
{
    int row = (int)(intptr_t)data;
    int idx = UI.scroll_top + row;
    menu_grp_t *g = &UI.cats[UI.cur_cat].grps[UI.cur_grp];
    (void)e; (void)obj; (void)ev;
    drain_touch_fd();
    if (UI.show_help) {
        UI.show_help = 0;
        UI.down_row = -1;
        UI.touch_dragged = 0;
        render_ui();
        return;
    }
    if (!UI.touch_dragged && UI.down_row == row && idx >= 0 && idx < g->nitems) {
        UI.cur_item = idx;
        UI.active_col = 2;
        activate_current_item();
    }
    UI.down_row = -1;
    UI.touch_dragged = 0;
}

static void on_hit_up(void *d, Evas *e, Evas_Object *o, void *ev)
{
    (void)d; (void)e; (void)o; (void)ev;
    nav_action(ACT_UP, 2);
}

static void on_hit_dn(void *d, Evas *e, Evas_Object *o, void *ev)
{
    (void)d; (void)e; (void)o; (void)ev;
    nav_action(ACT_DOWN, 2);
}

static void on_hit_help(void *d, Evas *e, Evas_Object *o, void *ev)
{
    (void)d; (void)e; (void)o; (void)ev;
    nav_action(ACT_HELP, 2);
}

static void on_hit_close(void *d, Evas *e, Evas_Object *o, void *ev)
{
    (void)d; (void)e; (void)o; (void)ev;
    nav_action(ACT_EXIT, 2);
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

    if (key_is(key, kname, "Menu") || key_is(key, kname, "Escape") ||
        key_is(key, kname, "XF86PowerOff") || key_is(key, kname, "BackSpace")) {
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

static Evas_Object *add_hit_zone(Evas *evas, int x, int y, int w, int h,
                                 void (*cb)(void *, Evas *, Evas_Object *, void *), int idx)
{
    Evas_Object *r = evas_object_rectangle_add(evas);
    evas_object_color_set(r, 0, 0, 0, 0);
    evas_object_move(r, x, y);
    evas_object_resize(r, w, h);
    evas_object_show(r);
    evas_object_event_callback_add(r, EVAS_CALLBACK_MOUSE_DOWN, cb, (void *)(intptr_t)idx);
    return r;
}

int main(int argc, char **argv)
{
    const char *cfg_path = "/opt/usr/7hack/scripts/menu.7hm";
    Evas *evas;
    int i;

    memset(&UI, 0, sizeof UI);
    snprintf(UI.scripts_dir, sizeof UI.scripts_dir, "/opt/usr/7hack/scripts");
    UI.active_col = 2;
    UI.lock_fd = -1;
    for (i = 0; i < 4; i++) UI.ev_fds[i] = -1;
    UI.touch_fd = -1;
    UI.down_row = -1;

    if (argc > 1 && !strcmp(argv[1], "--probe")) {
        int rc = elm_init(argc, argv);
        printf("efl_probe=%d ver=%s\n", rc, NX7_VERSION);
        elm_shutdown();
        return 0;
    }

    if (argc >= 4 && (!strcmp(argv[1], "--test-render") || !strcmp(argv[1], "--test-render-help"))) {
        cfg_path = argv[2];
        if (!strcmp(argv[1], "--test-render-help")) UI.show_help = 1;
        if (argc > 4) UI.cur_cat = atoi(argv[4]);
        if (argc > 5) UI.cur_grp = atoi(argv[5]);
        if (argc > 6) UI.cur_item = atoi(argv[6]);
        if (parse_menu(cfg_path) < 0) {
            fprintf(stderr, "7h-menu: failed to parse %s\n", cfg_path);
            return 1;
        }
        render_ui();
        if (ui_write_ppm(argv[3], UI.fb, SCR_W, SCR_H) < 0) return 1;
        printf("menu_render_ok out=%s cats=%d help=%d size=%dx%d\n", argv[3], UI.ncats, UI.show_help, SCR_W, SCR_H);
        return 0;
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

    if (argc > 1 && argv[1][0]) cfg_path = argv[1];
    if (argc > 2 && argv[2][0]) {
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

    UI.lock_fd = open("/tmp/7h-menu.lock", O_CREAT | O_RDWR, 0644);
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

    if (parse_menu(cfg_path) < 0) {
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

    render_ui();

    for (i = 0; i < MAX_CATS; i++)
        add_hit_zone(evas, 0, TOP_H + i * CAT_H, RAIL_W, CAT_H, on_hit_cat, i);
    for (i = 0; i < MAX_GRPS; i++)
        add_hit_zone(evas, SUB_X, TOP_H + i * ROW_H, SUB_W, ROW_H, on_hit_grp, i);
    for (i = 0; i < VIS_ROWS; i++) {
        Evas_Object *r = add_hit_zone(evas, ITEM_X, TOP_H + i * ROW_H, ITEM_W, ROW_H, on_hit_row_down, i);
        evas_object_event_callback_add(r, EVAS_CALLBACK_MOUSE_UP, on_hit_row_up, (void *)(intptr_t)i);
    }

    add_hit_zone(evas, 8, BOT_Y + 7, 74, 42, on_hit_up, 0);
    add_hit_zone(evas, 88, BOT_Y + 7, 74, 42, on_hit_dn, 0);
    add_hit_zone(evas, SCR_W - 224, BOT_Y + 7, 96, 42, on_hit_help, 0);
    add_hit_zone(evas, SCR_W - 122, BOT_Y + 7, 114, 42, on_hit_close, 0);

    ecore_event_handler_add(ECORE_EVENT_KEY_DOWN, on_key_down, NULL);
    ecore_timer_add(0.03, on_poll_timer, NULL);

    evas_object_show(UI.win);
    elm_win_raise(UI.win);
    elm_win_activate(UI.win);
    evas_object_focus_set(UI.img, EINA_TRUE);

    elm_run();
    unlink("/tmp/7h-menu.pid");
    elm_shutdown();
    close_input_fds();
    if (UI.lock_fd >= 0) close(UI.lock_fd);
    return 0;
}
