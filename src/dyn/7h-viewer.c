/*
 * 7h-viewer - Native EFL File Browser & Fullscreen Media/Log Viewer for Samsung NX1 (7Hack v1.4.0)
 * Dynamically linked against NX1 EFL 1.7.99 + libjpeg.so.8 + glibc 2.13 via crt0-dyn.S.
 *
 * Features:
 *   - Explores 7Hack outputs (DCIM/1017HACK, 7HACK, logs), full DCIM, and entire SD card including hidden (.*) entries
 *   - Multi-criteria filtering: ALL, IMG, SR (Super-Res/Stacks), LUT, VID, TXT, HIDDEN
 *   - Default sort: Newest first (mtime DESC); also Oldest, Name, Size
 *   - Fast JPEG viewer using libjpeg.so.8 DCT 1/8..1/1 downscaling (< 3 MB RAM even on 56MP/112MP) + 2x center zoom
 *   - Embedded JPEG preview extractor for Samsung .SRW RAW files + scrollable Text/Log viewer + Delete confirmation
 *   - Full NX1 hardware controls (D-Pad, 3 rotary dials, touch rows/pills, S1/MENU back) + QEMU --test-render/--test-view
 */
#define _GNU_SOURCE
#include "nx7_ui.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <setjmp.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/file.h>
#include <sys/stat.h>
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

/* libjpeg.so.8.0.2 ABI verified by objdump on NX1 sysroot */
#define J_LIB_VER  80
#define J_DEC_SIZE 504
#define JCS_RGB    2

typedef struct { uint8_t raw[256]; } j_err_t;

typedef struct {
    union {
        uint8_t raw[J_DEC_SIZE];
        struct {
            void *err;                    /* +0x00 = 0 */
            void *mem;                    /* +0x04 = 4 */
            void *progress;               /* +0x08 = 8 */
            void *client_data;            /* +0x0c = 12 */
            int is_decompressor;          /* +0x10 = 16 */
            int global_state;             /* +0x14 = 20 */
            void *src;                    /* +0x18 = 24 */
            unsigned int image_width;     /* +0x1c = 28 */
            unsigned int image_height;    /* +0x20 = 32 */
            int num_components;           /* +0x24 = 36 */
            int jpeg_color_space;         /* +0x28 = 40 */
            int out_color_space;          /* +0x2c = 44 */
            unsigned int scale_num;       /* +0x30 = 48 */
            unsigned int scale_denom;     /* +0x34 = 52 */
            uint8_t pad1[128 - 56];
            unsigned int output_width;    /* +0x80 = 128 */
            unsigned int output_height;   /* +0x84 = 132 */
            int out_color_components;     /* +0x88 = 136 */
            int output_components;        /* +0x8c = 140 */
            uint8_t pad2[156 - 144];
            unsigned int output_scanline; /* +0x9c = 156 */
        } f;
    } u;
} j_dec_t;

_Static_assert(sizeof(j_dec_t) == J_DEC_SIZE, "j_dec_t size mismatch");
_Static_assert(offsetof(j_dec_t, u.f.scale_num) == 48, "scale_num offset mismatch");
_Static_assert(offsetof(j_dec_t, u.f.scale_denom) == 52, "scale_denom offset mismatch");
_Static_assert(offsetof(j_dec_t, u.f.output_width) == 128, "output_width offset mismatch");
_Static_assert(offsetof(j_dec_t, u.f.output_scanline) == 156, "output_scanline offset mismatch");

void        *jpeg_std_error(j_err_t *err);
void         jpeg_CreateDecompress(j_dec_t *cinfo, int version, size_t structsize);
void         jpeg_stdio_src(j_dec_t *cinfo, FILE *infile);
void         jpeg_mem_src(j_dec_t *cinfo, const unsigned char *inbuffer, unsigned long insize);
int          jpeg_read_header(j_dec_t *cinfo, int require_image);
int          jpeg_start_decompress(j_dec_t *cinfo);
unsigned int jpeg_read_scanlines(j_dec_t *cinfo, uint8_t **scanlines, unsigned int max_lines);
int          jpeg_finish_decompress(j_dec_t *cinfo);
void         jpeg_destroy_decompress(j_dec_t *cinfo);

typedef struct {
    j_err_t pub;
    jmp_buf jb;
} viewer_jerr_t;

static void viewer_jpeg_error_exit(j_dec_t *cinfo)
{
    viewer_jerr_t *j = (viewer_jerr_t *)cinfo->u.f.err;
    longjmp(j->jb, 1);
}

#define SCR_W       720
#define SCR_H       480
#define TOP_H       44
#define FLT_Y       44
#define FLT_H       36
#define PATH_Y      80
#define PATH_H      24
#define LIST_Y      104
#define ROW_H       45
#define VIS_ROWS    7
#define BOT_Y       424

#define MAX_ENTRIES   6144
#define MAX_TXT_LINES 1024
#define MAX_TXT_BYTES 65536

enum {
    SCOPE_7HACK = 0,
    SCOPE_DCIM  = 1,
    SCOPE_ALL   = 2,
    SCOPE_COUNT = 3
};

enum {
    FLT_ALL    = 0,
    FLT_IMG    = 1,
    FLT_SR     = 2,
    FLT_LUT    = 3,
    FLT_VID    = 4,
    FLT_TXT    = 5,
    FLT_HIDDEN = 6,
    FLT_COUNT  = 7
};

enum {
    SORT_NEWEST = 0,
    SORT_OLDEST = 1,
    SORT_NAME   = 2,
    SORT_SIZE   = 3,
    SORT_COUNT  = 4
};

enum {
    KIND_PARENT = 0,
    KIND_DIR    = 1,
    KIND_JPG    = 2,
    KIND_SRW    = 3,
    KIND_VID    = 4,
    KIND_TXT    = 5,
    KIND_OTHER  = 6
};

enum {
    MODE_LIST = 0,
    MODE_VIEW = 1
};

enum {
    ACT_NONE = 0,
    ACT_UP,
    ACT_DOWN,
    ACT_LEFT,
    ACT_RIGHT,
    ACT_DIAL_UP,
    ACT_DIAL_DOWN,
    ACT_OK,
    ACT_FILTER,
    ACT_SORT,
    ACT_DEL,
    ACT_EXIT
};

typedef struct {
    char path[256];
    char name[64];
    char folder[48];
    off_t size;
    time_t mtime;
    int kind;
    int is_dir;
    int is_hidden;
    int is_sr;
    int is_lut;
} v_entry_t;

typedef struct {
    Evas_Object *list_zones[40];
    int n_list_zones;
    Evas_Object *view_zones[16];
    int n_view_zones;
    Evas_Object *del_zones[4];
    int n_del_zones;
} v_zones_t;

static struct {
    char sd_root[256];
    char cur_dir[384];
    int scope;
    int filter;
    int sort_mode;
    int mode;
    int confirm_del;
    int del_from_view;
    int show_hud;
    const char *look_label;  /* Set only for the read-only, two-image LUT comparison. */
    int zoom;

    v_entry_t *entries;
    int cap_entries;
    int nentries;
    int sel;
    int scroll_top;

    /* Loaded view state */
    int view_kind;
    int view_err;
    int view_orig_w;
    int view_orig_h;
    int view_dec_w;
    int view_dec_h;
    char view_status[128];
    uint32_t *view_fb;
    char txt_buf[MAX_TXT_BYTES + 1];
    const char *txt_lines[MAX_TXT_LINES];
    int txt_nlines;
    int txt_scroll;
    uint8_t magic_bytes[16];
    int magic_len;

    uint32_t fb[SCR_W * SCR_H];
    char status_msg[128];

    Evas_Object *win;
    Evas_Object *img;
    v_zones_t zones;
    int lock_fd;
    int ev_fds[4];
    int n_evfds;
    int touch_fd;
    int touch_x;
    int touch_y;
    int touch_down;
    int touch_dragged;
    int touch_anchor_y;
    int touch_ymax;
    char touch_dev[64];
    int touch_owner; /* 0=pending, 1=raw, 2=evas */
    unsigned int raw_frames;
    unsigned int evas_down;
    unsigned int evas_up;
    unsigned int taps;
    int raw_has_x;
    int raw_has_y;
    int down_row;
    int exited;
    int headless;
    long start_ms;
    long last_act_ms;
    int last_act;
    int last_act_src;
    long sleep_delta_ms;
} V;

static const char *SCOPE_LABELS[SCOPE_COUNT] = { "7HACK", "DCIM", "ALL SD" };
static const char *FLT_LABELS[FLT_COUNT]     = { "ALL", "IMG", "SR", "LUT", "VID", "TXT", "HID" };
static const char *SORT_LABELS[SORT_COUNT]   = { "NEW", "OLD", "A-Z", "SIZ" };

static const char *kind_label(int k)
{
    switch (k) {
    case KIND_PARENT: return "parent";
    case KIND_DIR:    return "dir";
    case KIND_JPG:    return "jpg";
    case KIND_SRW:    return "srw";
    case KIND_VID:    return "vid";
    case KIND_TXT:    return "txt";
    default:          return "other";
    }
}

extern int __lxstat(int ver, const char *path, struct stat *buf);
static int viewer_lstat(const char *path, struct stat *st)
{
    return __lxstat(3, path, st);
}

static long now_ms(void)
{
    struct timespec ts;
    if (syscall(SYS_clock_gettime, CLOCK_MONOTONIC, &ts) != 0) return 0;
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

static int parse_scope(const char *s, int def)
{
    if (!s || !*s) return def;
    if (!strcasecmp(s, "7hack")) return SCOPE_7HACK;
    if (!strcasecmp(s, "dcim"))  return SCOPE_DCIM;
    if (!strcasecmp(s, "all") || !strcasecmp(s, "sd")) return SCOPE_ALL;
    return def;
}

static int parse_filter(const char *s, int def)
{
    if (!s || !*s) return def;
    if (!strcasecmp(s, "all")) return FLT_ALL;
    if (!strcasecmp(s, "img") || !strcasecmp(s, "images")) return FLT_IMG;
    if (!strcasecmp(s, "sr")  || !strcasecmp(s, "superres")) return FLT_SR;
    if (!strcasecmp(s, "lut")) return FLT_LUT;
    if (!strcasecmp(s, "vid") || !strcasecmp(s, "video")) return FLT_VID;
    if (!strcasecmp(s, "txt") || !strcasecmp(s, "log") || !strcasecmp(s, "logs")) return FLT_TXT;
    if (!strcasecmp(s, "hid") || !strcasecmp(s, "hidden")) return FLT_HIDDEN;
    return def;
}

static int parse_sort(const char *s, int def)
{
    if (!s || !*s) return def;
    if (!strcasecmp(s, "newest") || !strcasecmp(s, "new")) return SORT_NEWEST;
    if (!strcasecmp(s, "oldest") || !strcasecmp(s, "old")) return SORT_OLDEST;
    if (!strcasecmp(s, "name")   || !strcasecmp(s, "az"))  return SORT_NAME;
    if (!strcasecmp(s, "size")   || !strcasecmp(s, "largest")) return SORT_SIZE;
    return def;
}

static int has_ext_ci(const char *name, const char *ext)
{
    size_t nl = strlen(name), el = strlen(ext);
    return (nl >= el && strcasecmp(name + nl - el, ext) == 0);
}

static int starts_ci(const char *s, const char *pfx)
{
    return strncasecmp(s, pfx, strlen(pfx)) == 0;
}

static int classify_kind(const char *name, int is_dir)
{
    if (is_dir) return KIND_DIR;
    if (has_ext_ci(name, ".jpg") || has_ext_ci(name, ".jpeg")) return KIND_JPG;
    if (has_ext_ci(name, ".srw")) return KIND_SRW;
    if (has_ext_ci(name, ".mp4") || has_ext_ci(name, ".mov") || has_ext_ci(name, ".avi")) return KIND_VID;
    if (has_ext_ci(name, ".txt") || has_ext_ci(name, ".log") || has_ext_ci(name, ".7hr") ||
        has_ext_ci(name, ".cfg") || has_ext_ci(name, ".sh")  || has_ext_ci(name, ".cube") ||
        has_ext_ci(name, ".json")|| has_ext_ci(name, ".md")  || has_ext_ci(name, ".conf") ||
        has_ext_ci(name, ".7hm") || has_ext_ci(name, ".sha256"))
        return KIND_TXT;
    return KIND_OTHER;
}

static int gallery_media_ready(const char *path, int kind, off_t size, time_t mtime, time_t now)
{
    if (kind != KIND_JPG && kind != KIND_SRW) return 1;
    if (size < (kind == KIND_JPG ? 4 : 1024) || (mtime <= now && now - mtime < 2)) return 0;
    FILE *fp = fopen(path, "rb");
    if (!fp) return 0;
    unsigned char head[4];
    int ready = 0;
    if (fread(head, 1, sizeof head, fp) == sizeof head) {
        if (kind == KIND_SRW)
            ready = !memcmp(head, "II\052\000", 4) || !memcmp(head, "MM\000\052", 4);
        else if (head[0] == 0xff && head[1] == 0xd8 && head[2] == 0xff && !fseek(fp, -2, SEEK_END))
            ready = fgetc(fp) == 0xff && fgetc(fp) == 0xd9;
    }
    fclose(fp);
    return ready;
}

static int gallery_pair_ready(const v_entry_t *entry, time_t now)
{
    static const char *const jpeg_ext[] = {".JPG", ".jpg", ".JPEG", ".jpeg"};
    static const char *const raw_ext[] = {".SRW", ".srw"};
    const char *dot = strrchr(entry->path, '.');
    char other[sizeof entry->path + 5];
    if (!dot || (entry->kind != KIND_JPG && entry->kind != KIND_SRW)) return 0;
    const char *const *extensions = entry->kind == KIND_JPG ? raw_ext : jpeg_ext;
    int count = entry->kind == KIND_JPG ? 2 : 4;
    int kind = entry->kind == KIND_JPG ? KIND_SRW : KIND_JPG;
    for (int i = 0; i < count; i++) {
        struct stat st;
        snprintf(other, sizeof other, "%.*s%s", (int)(dot - entry->path), entry->path, extensions[i]);
        if (!viewer_lstat(other, &st) && S_ISREG(st.st_mode) &&
            gallery_media_ready(other, kind, st.st_size, st.st_mtime, now)) return 1;
    }
    return 0;
}

static void rel_folder(const char *full_dir, char *out, size_t outsz)
{
    size_t rl = strlen(V.sd_root);
    const char *rel = full_dir;
    if (strncmp(full_dir, V.sd_root, rl) == 0) {
        rel = full_dir + rl;
        while (*rel == '/') rel++;
    }
    snprintf(out, outsz, "%s", *rel ? rel : "/");
}

static int path_has_hidden_part(const char *full_path)
{
    size_t rl = strlen(V.sd_root);
    const char *p = full_path;
    if (strncmp(full_path, V.sd_root, rl) == 0) p = full_path + rl;
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        if (p[0] == '.' && !(p[1] == '\0' || p[1] == '/')) return 1;
        while (*p && *p != '/') p++;
    }
    return 0;
}

static int entry_matches_filter(const v_entry_t *e)
{
    if (e->kind == KIND_PARENT) return 1;
    switch (V.filter) {
    case FLT_ALL:
        return 1;
    case FLT_IMG:
        return (e->kind == KIND_JPG || e->kind == KIND_SRW);
    case FLT_SR:
        return e->is_sr;
    case FLT_LUT:
        return e->is_lut;
    case FLT_VID:
        return (e->kind == KIND_VID);
    case FLT_TXT:
        return (e->kind == KIND_TXT);
    case FLT_HIDDEN:
        return e->is_hidden;
    default:
        return 1;
    }
}

static int ensure_entries(int need)
{
    if (V.entries && V.cap_entries >= need) return 0;
    free(V.entries);
    V.entries = (v_entry_t *)calloc((size_t)need, sizeof(v_entry_t));
    if (!V.entries && need > 1024) {
        need = 1024;
        V.entries = (v_entry_t *)calloc((size_t)need, sizeof(v_entry_t));
    }
    V.cap_entries = V.entries ? need : 0;
    return V.entries ? 0 : -1;
}

static int ensure_view_fb(void)
{
    if (V.view_fb) return 0;
    V.view_fb = (uint32_t *)calloc((size_t)SCR_W * (size_t)SCR_H, sizeof(uint32_t));
    return V.view_fb ? 0 : -1;
}

static void add_entry(const char *full_path, const char *parent_dir, const char *name, const struct stat *st)
{
    v_entry_t e;
    int is_dir;
    if (!V.entries || strstr(name, ".JPG.7h-part.") || strstr(name, ".jpg.7h-part.")) return;
    if (V.nentries >= V.cap_entries && V.sort_mode != SORT_NEWEST) return;
    memset(&e, 0, sizeof e);
    is_dir = S_ISDIR(st->st_mode);
    snprintf(e.path, sizeof e.path, "%s", full_path);
    snprintf(e.name, sizeof e.name, "%s", name);
    rel_folder(parent_dir, e.folder, sizeof e.folder);
    e.size = st->st_size;
    e.mtime = st->st_mtime;
    e.is_dir = is_dir;
    e.kind = classify_kind(name, is_dir);
    e.is_hidden = (name[0] == '.' || path_has_hidden_part(full_path)) ? 1 : 0;
    if (e.kind == KIND_JPG) {
        if (starts_ci(name, "SR") || starts_ci(name, "COMP") || starts_ci(name, "LVND") ||
            starts_ci(name, "LGND") || starts_ci(name, "ASTR") || starts_ci(name, "FMRG")) {
            e.is_sr = 1;
        }
        if (starts_ci(name, "LUT_") || starts_ci(name, "JPGQ")) {
            e.is_lut = 1;
        }
    }
    if (!entry_matches_filter(&e)) return;
    if (V.nentries < V.cap_entries) {
        V.entries[V.nentries++] = e;
    } else if (V.sort_mode == SORT_NEWEST) {
        int i, oldest = -1;
        for (i = 0; i < V.nentries; i++) {
            if (V.entries[i].kind == KIND_PARENT) continue;
            if (oldest < 0 || V.entries[i].mtime < V.entries[oldest].mtime) oldest = i;
        }
        if (oldest >= 0 && e.mtime > V.entries[oldest].mtime) {
            V.entries[oldest] = e;
        }
    }
}

static void scan_dir_flat(const char *dir, int depth, int max_depth, int include_dirs)
{
    DIR *dp;
    struct dirent *de;
    if (depth > max_depth) return;
    if (V.nentries >= MAX_ENTRIES && V.sort_mode != SORT_NEWEST) return;
    dp = opendir(dir);
    if (!dp) return;
    while ((de = readdir(dp)) != NULL) {
        char child[640];
        struct stat st;
        if (V.nentries >= MAX_ENTRIES && V.sort_mode != SORT_NEWEST) break;
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        if ((size_t)snprintf(child, sizeof child, "%s/%s", dir, de->d_name) >= sizeof child) continue;
        if (viewer_lstat(child, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (include_dirs) add_entry(child, dir, de->d_name, &st);
            if (depth < max_depth) scan_dir_flat(child, depth + 1, max_depth, include_dirs);
        } else if (S_ISREG(st.st_mode)) {
            add_entry(child, dir, de->d_name, &st);
        }
    }
    closedir(dp);
}

static void scan_dir_one_level(const char *dir)
{
    DIR *dp;
    struct dirent *de;
    dp = opendir(dir);
    if (!dp) return;
    while ((de = readdir(dp)) != NULL && V.nentries < MAX_ENTRIES) {
        char child[640];
        struct stat st;
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        if ((size_t)snprintf(child, sizeof child, "%s/%s", dir, de->d_name) >= sizeof child) continue;
        if (viewer_lstat(child, &st) != 0) continue;
        if (S_ISDIR(st.st_mode) || S_ISREG(st.st_mode)) {
            add_entry(child, dir, de->d_name, &st);
        }
    }
    closedir(dp);
}

static int cmp_entries(const void *pa, const void *pb)
{
    const v_entry_t *a = (const v_entry_t *)pa;
    const v_entry_t *b = (const v_entry_t *)pb;
    if (a->kind == KIND_PARENT && b->kind != KIND_PARENT) return -1;
    if (b->kind == KIND_PARENT && a->kind != KIND_PARENT) return 1;
    if (V.scope == SCOPE_ALL && V.filter == FLT_ALL) {
        if (a->is_dir != b->is_dir) return a->is_dir ? -1 : 1;
    }
    switch (V.sort_mode) {
    case SORT_NEWEST:
        if (a->mtime != b->mtime) return (a->mtime > b->mtime) ? -1 : 1;
        return strcasecmp(b->name, a->name);
    case SORT_OLDEST:
        if (a->mtime != b->mtime) return (a->mtime < b->mtime) ? -1 : 1;
        return strcasecmp(a->name, b->name);
    case SORT_NAME:
        return strcasecmp(a->name, b->name);
    case SORT_SIZE:
        if (a->size != b->size) return (a->size > b->size) ? -1 : 1;
        if (a->mtime != b->mtime) return (a->mtime > b->mtime) ? -1 : 1;
        return strcasecmp(a->name, b->name);
    default:
        return 0;
    }
}

static void clamp_list(void)
{
    if (V.nentries <= 0) {
        V.sel = 0;
        V.scroll_top = 0;
        return;
    }
    if (V.sel < 0) V.sel = 0;
    if (V.sel >= V.nentries) V.sel = V.nentries - 1;
    if (V.scroll_top > V.sel) V.scroll_top = V.sel;
    if (V.sel >= V.scroll_top + VIS_ROWS) V.scroll_top = V.sel - VIS_ROWS + 1;
    if (V.scroll_top < 0) V.scroll_top = 0;
}

static void rescan_entries(const char *preserve_path)
{
    int i;
    V.nentries = 0;
    if (ensure_entries(MAX_ENTRIES) != 0) return;

    if (V.scope == SCOPE_7HACK) {
        static const char *const subdirs[] = {
            "DCIM/1017HACK", "DCIM/7HACK", "DCIM/7H_PRECAP",
            "7hack/logs", "7hack-logs", "7hack/recipes"
        };
        for (i = 0; i < (int)(sizeof subdirs / sizeof subdirs[0]); i++) {
            char d[384];
            snprintf(d, sizeof d, "%s/%s", V.sd_root, subdirs[i]);
            scan_dir_flat(d, 0, 1, 0);
        }
    } else if (V.scope == SCOPE_DCIM) {
        char d[384];
        snprintf(d, sizeof d, "%s/DCIM", V.sd_root);
        scan_dir_flat(d, 0, 3, 0);
    } else {
        if (!V.cur_dir[0]) snprintf(V.cur_dir, sizeof V.cur_dir, "%s", V.sd_root);
        if (V.filter == FLT_ALL) {
            if (strcmp(V.cur_dir, V.sd_root) != 0) {
                v_entry_t up;
                char *sl;
                memset(&up, 0, sizeof up);
                snprintf(up.path, sizeof up.path, "%.*s", (int)(sizeof up.path - 1), V.cur_dir);
                sl = strrchr(up.path, '/');
                if (sl && sl > up.path) *sl = 0;
                if (strlen(up.path) < strlen(V.sd_root))
                    snprintf(up.path, sizeof up.path, "%s", V.sd_root);
                snprintf(up.name, sizeof up.name, ".. (Parent Folder)");
                snprintf(up.folder, sizeof up.folder, "/");
                up.kind = KIND_PARENT;
                up.is_dir = 1;
                V.entries[V.nentries++] = up;
            }
            scan_dir_one_level(V.cur_dir);
        } else {
            scan_dir_flat(V.cur_dir, 0, 4, 0);
        }
    }

    if (V.nentries > 1) {
        qsort(V.entries, (size_t)V.nentries, sizeof V.entries[0], cmp_entries);
    }

    V.sel = 0;
    V.scroll_top = 0;
    if (preserve_path && preserve_path[0]) {
        for (i = 0; i < V.nentries; i++) {
            if (strcmp(V.entries[i].path, preserve_path) == 0) {
                V.sel = i;
                break;
            }
        }
    }
    clamp_list();
}

static unsigned int choose_denom(unsigned int w, unsigned int h, int zoom)
{
    static const unsigned int denoms[4] = { 8, 4, 2, 1 };
    int i;
    unsigned int base = 1;
    for (i = 0; i < 4; i++) {
        unsigned int d = denoms[i];
        if ((w / d) >= (unsigned int)SCR_W || (h / d) >= (unsigned int)SCR_H) {
            base = d;
            break;
        }
    }
    if (zoom > 1 && base > 1) base /= 2U;
    return base;
}

static int decode_jpeg_stream(FILE *fp, const uint8_t *mem, unsigned long mem_sz, int zoom)
{
    j_dec_t dec;
    viewer_jerr_t jerr;
    volatile uint8_t *tmp_buf = NULL;
    uint8_t *row_buf = NULL;
    unsigned int ow, oh, denom, y, x;
    int dst_x0 = 0, dst_y0 = 0, dst_w = SCR_W, dst_h = SCR_H;
    int src_x0 = 0, src_y0 = 0, src_w = 0, src_h = 0;

    memset(&dec, 0, sizeof dec);
    memset(&jerr, 0, sizeof jerr);
    dec.u.f.err = jpeg_std_error(&jerr.pub);
    *(void (**)(j_dec_t *))&jerr.pub = viewer_jpeg_error_exit;

    if (setjmp(jerr.jb) != 0) {
        jpeg_destroy_decompress(&dec);
        free((void *)tmp_buf);
        V.view_err = 1;
        snprintf(V.view_status, sizeof V.view_status, "Corrupt or unsupported JPEG");
        return -1;
    }

    jpeg_CreateDecompress(&dec, J_LIB_VER, J_DEC_SIZE);
    if (fp) {
        jpeg_stdio_src(&dec, fp);
    } else {
        jpeg_mem_src(&dec, mem, mem_sz);
    }
    jpeg_read_header(&dec, 1);

    V.view_orig_w = (int)dec.u.f.image_width;
    V.view_orig_h = (int)dec.u.f.image_height;
    if (V.view_orig_w <= 0 || V.view_orig_h <= 0) longjmp(jerr.jb, 1);

    denom = choose_denom(dec.u.f.image_width, dec.u.f.image_height, zoom);
    dec.u.f.out_color_space = JCS_RGB;
    dec.u.f.scale_num = 1;
    dec.u.f.scale_denom = denom;
    jpeg_start_decompress(&dec);

    ow = dec.u.f.output_width;
    oh = dec.u.f.output_height;
    V.view_dec_w = (int)ow;
    V.view_dec_h = (int)oh;
    if (ow == 0 || oh == 0) longjmp(jerr.jb, 1);

    row_buf = (uint8_t *)malloc((size_t)ow * 3U);
    if (!row_buf) longjmp(jerr.jb, 1);
    tmp_buf = row_buf;

    ui_fill(V.view_fb, SCR_W, SCR_H, 0xFF000000U);
    if (zoom <= 1) {
        int next_dy = 0;
        if ((int64_t)ow * SCR_H >= (int64_t)oh * SCR_W) {
            dst_w = SCR_W;
            dst_h = (int)(((int64_t)oh * SCR_W) / ow);
            if (dst_h < 1) dst_h = 1;
            dst_x0 = 0;
            dst_y0 = (SCR_H - dst_h) / 2;
        } else {
            dst_h = SCR_H;
            dst_w = (int)(((int64_t)ow * SCR_H) / oh);
            if (dst_w < 1) dst_w = 1;
            dst_y0 = 0;
            dst_x0 = (SCR_W - dst_w) / 2;
        }
        for (y = 0; y < oh; y++) {
            uint8_t *line = row_buf;
            jpeg_read_scanlines(&dec, &line, 1);
            while (next_dy < dst_h && ((unsigned int)next_dy * oh) / (unsigned int)dst_h == y) {
                uint32_t *outp = V.view_fb + (dst_y0 + next_dy) * SCR_W + dst_x0;
                for (x = 0; x < (unsigned int)dst_w; x++) {
                    unsigned int sx = (x * ow) / (unsigned int)dst_w;
                    const uint8_t *p = row_buf + (size_t)sx * 3U;
                    outp[x] = 0xFF000000U | ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
                }
                next_dy++;
            }
        }
    } else {
        int next_dy = 0;
        /* 2x center crop around middle of decoded frame */
        if ((int)ow <= SCR_W && (int)oh <= SCR_H) {
            src_w = (int)ow / 2;
            src_h = (int)oh / 2;
        } else {
            src_w = SCR_W;
            src_h = SCR_H;
            if (src_w > (int)ow) src_w = (int)ow;
            if (src_h > (int)oh) src_h = (int)oh;
        }
        if (src_w < 1) src_w = 1;
        if (src_h < 1) src_h = 1;
        src_x0 = ((int)ow - src_w) / 2;
        src_y0 = ((int)oh - src_h) / 2;
        for (y = 0; y < oh; y++) {
            uint8_t *line = row_buf;
            jpeg_read_scanlines(&dec, &line, 1);
            while (next_dy < SCR_H && (src_y0 + (int)(((unsigned int)next_dy * (unsigned int)src_h) / SCR_H)) == (int)y) {
                uint32_t *outp = V.view_fb + next_dy * SCR_W;
                for (x = 0; x < SCR_W; x++) {
                    int sx = src_x0 + (int)((x * (unsigned int)src_w) / SCR_W);
                    const uint8_t *p = row_buf + (size_t)sx * 3U;
                    outp[x] = 0xFF000000U | ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
                }
                next_dy++;
            }
        }
    }

    jpeg_finish_decompress(&dec);
    jpeg_destroy_decompress(&dec);
    free(row_buf);
    V.view_err = 0;
    return 0;
}

static int load_srw_preview(const char *path, int zoom)
{
    FILE *fp = fopen(path, "rb");
    size_t max_read = 4U * 1024U * 1024U, nread, i;
    uint8_t *buf;
    size_t best_off = 0, best_len = 0;

    if (!fp) {
        V.view_err = 1;
        snprintf(V.view_status, sizeof V.view_status, "Cannot open SRW");
        return -1;
    }
    buf = (uint8_t *)malloc(max_read);
    if (!buf) {
        fclose(fp);
        V.view_err = 1;
        snprintf(V.view_status, sizeof V.view_status, "Low RAM for SRW preview");
        return -1;
    }
    nread = fread(buf, 1, max_read, fp);
    fclose(fp);

    for (i = 0; i + 4 < nread; i++) {
        if (buf[i] == 0xFF && buf[i + 1] == 0xD8 && buf[i + 2] == 0xFF) {
            size_t j;
            for (j = i + 4; j + 1 < nread; j++) {
                if (buf[j] == 0xFF && buf[j + 1] == 0xD9) {
                    size_t len = j + 2 - i;
                    if (len > best_len) {
                        best_off = i;
                        best_len = len;
                    }
                    i = j + 1;
                    break;
                }
            }
        }
    }

    if (best_len >= 8192) {
        int rc = decode_jpeg_stream(NULL, buf + best_off, (unsigned long)best_len, zoom);
        free(buf);
        return rc;
    }

    free(buf);
    V.view_err = 1;
    snprintf(V.view_status, sizeof V.view_status, "No embedded JPEG preview in SRW");
    return -1;
}

static void load_text_file(const char *path)
{
    FILE *fp = fopen(path, "rb");
    size_t nread, i;
    ui_fill(V.view_fb, SCR_W, SCR_H, 0xFF0E1116U);
    V.txt_nlines = 0;
    V.txt_scroll = 0;
    if (!fp) {
        V.view_err = 1;
        snprintf(V.view_status, sizeof V.view_status, "Cannot read text file");
        return;
    }
    nread = fread(V.txt_buf, 1, MAX_TXT_BYTES, fp);
    fclose(fp);
    V.txt_buf[nread] = '\0';
    for (i = 0; i < nread; i++) {
        if (V.txt_buf[i] == '\0') V.txt_buf[i] = ' ';
        if (V.txt_buf[i] == '\r') V.txt_buf[i] = ' ';
        if (V.txt_buf[i] == '\t') V.txt_buf[i] = ' ';
    }
    if (nread == 0) {
        V.txt_lines[0] = "(empty file)";
        V.txt_nlines = 1;
    } else {
        char *p = V.txt_buf;
        while (*p && V.txt_nlines < MAX_TXT_LINES) {
            char *nl = strchr(p, '\n');
            V.txt_lines[V.txt_nlines++] = p;
            if (!nl) break;
            *nl = '\0';
            p = nl + 1;
        }
    }
    V.view_err = 0;
}

static void load_other_meta(const char *path)
{
    FILE *fp = fopen(path, "rb");
    ui_fill(V.view_fb, SCR_W, SCR_H, 0xFF0E1116U);
    V.magic_len = 0;
    if (fp) {
        V.magic_len = (int)fread(V.magic_bytes, 1, sizeof V.magic_bytes, fp);
        fclose(fp);
    }
    V.view_err = 0;
}

static void load_current_view(void)
{
    v_entry_t *e;
    if (ensure_view_fb() != 0) return;
    if (V.nentries <= 0 || V.sel < 0 || V.sel >= V.nentries) return;
    e = &V.entries[V.sel];
    V.view_kind = e->kind;
    V.view_err = 0;
    V.view_orig_w = 0;
    V.view_orig_h = 0;
    V.view_dec_w = 0;
    V.view_dec_h = 0;
    V.view_status[0] = '\0';

    if (e->kind == KIND_JPG) {
        FILE *fp = fopen(e->path, "rb");
        if (!fp) {
            ui_fill(V.view_fb, SCR_W, SCR_H, 0xFF0E1116U);
            V.view_err = 1;
            snprintf(V.view_status, sizeof V.view_status, "Cannot open file");
        } else {
            if (decode_jpeg_stream(fp, NULL, 0, V.zoom) != 0) {
                ui_fill(V.view_fb, SCR_W, SCR_H, 0xFF0E1116U);
            }
            fclose(fp);
        }
    } else if (e->kind == KIND_SRW) {
        if (load_srw_preview(e->path, V.zoom) != 0) {
            ui_fill(V.view_fb, SCR_W, SCR_H, 0xFF0E1116U);
        }
    } else if (e->kind == KIND_TXT) {
        load_text_file(e->path);
    } else {
        load_other_meta(e->path);
    }
}

static void fmt_size(off_t sz, char *out, size_t outsz)
{
    if (sz >= 1048576L) {
        snprintf(out, outsz, "%.1f MB", (double)sz / 1048576.0);
    } else if (sz >= 1024L) {
        snprintf(out, outsz, "%ld KB", (long)((sz + 512L) / 1024L));
    } else {
        snprintf(out, outsz, "%ld B", (long)sz);
    }
}

static void fmt_date(time_t t, char *out, size_t outsz)
{
    struct tm tm_v;
    if (t <= 0 || !localtime_r(&t, &tm_v)) {
        snprintf(out, outsz, "--");
        return;
    }
    snprintf(out, outsz, "%02d/%02d %02d:%02d",
             tm_v.tm_mon + 1, tm_v.tm_mday, tm_v.tm_hour, tm_v.tm_min);
}

static uint32_t badge_color(const v_entry_t *e, char *txt, size_t txtsz)
{
    if (e->kind == KIND_PARENT) { snprintf(txt, txtsz, "UP"); return 0xFF3E4A59U; }
    if (e->is_hidden && e->is_dir) { snprintf(txt, txtsz, "HID"); return 0xFF7B3FA0U; }
    if (e->is_dir) { snprintf(txt, txtsz, "DIR"); return 0xFF285E8EU; }
    if (e->is_sr)  { snprintf(txt, txtsz, "SR");  return 0xFFC74618U; }
    if (e->is_lut) { snprintf(txt, txtsz, "LUT"); return 0xFFB87914U; }
    switch (e->kind) {
    case KIND_JPG: snprintf(txt, txtsz, "JPG"); return 0xFF1F7A54U;
    case KIND_SRW: snprintf(txt, txtsz, "SRW"); return 0xFF59499EU;
    case KIND_VID: snprintf(txt, txtsz, "VID"); return 0xFFB03050U;
    case KIND_TXT: snprintf(txt, txtsz, e->is_hidden ? "HID" : "TXT"); return 0xFF2B6F8EU;
    default:       snprintf(txt, txtsz, e->is_hidden ? "HID" : "BIN"); return 0xFF454E5CU;
    }
}

static void sync_zone_visibility(void)
{
    int i;
    if (!V.win) return;
    for (i = 0; i < V.zones.n_list_zones; i++) {
        if (!V.confirm_del && V.mode == MODE_LIST) evas_object_show(V.zones.list_zones[i]);
        else evas_object_hide(V.zones.list_zones[i]);
    }
    for (i = 0; i < V.zones.n_view_zones; i++) {
        if (!V.confirm_del && V.mode == MODE_VIEW) evas_object_show(V.zones.view_zones[i]);
        else evas_object_hide(V.zones.view_zones[i]);
    }
    for (i = 0; i < V.zones.n_del_zones; i++) {
        if (V.confirm_del) evas_object_show(V.zones.del_zones[i]);
        else evas_object_hide(V.zones.del_zones[i]);
    }
}

static void render_list_ui(void)
{
    int i;
    char cnt_buf[32], path_lbl[120];
    clamp_list();

    ui_fill(V.fb, SCR_W, SCR_H, UI_COL_BG);
    ui_rect_fill(V.fb, SCR_W, SCR_H, 0, 0, SCR_W, TOP_H, UI_COL_TOPBAR);
    ui_rect_fill(V.fb, SCR_W, SCR_H, 0, FLT_Y, SCR_W, FLT_H, UI_COL_SUBCOL);
    ui_rect_fill(V.fb, SCR_W, SCR_H, 0, PATH_Y, SCR_W, PATH_H, UI_COL_RAIL);
    ui_rect_fill(V.fb, SCR_W, SCR_H, 0, LIST_Y, SCR_W, BOT_Y - LIST_Y, UI_COL_PANEL);
    ui_rect_fill(V.fb, SCR_W, SCR_H, 0, BOT_Y, SCR_W, SCR_H - BOT_Y, UI_COL_TOPBAR);

    ui_hline(V.fb, SCR_W, SCR_H, 0, TOP_H - 1, SCR_W, UI_COL_BORDER);
    ui_hline(V.fb, SCR_W, SCR_H, 0, PATH_Y - 1, SCR_W, UI_COL_BORDER);
    ui_hline(V.fb, SCR_W, SCR_H, 0, LIST_Y - 1, SCR_W, UI_COL_BORDER);
    ui_hline(V.fb, SCR_W, SCR_H, 0, BOT_Y, SCR_W, UI_COL_BORDER);

    ui_aa_text(V.fb, SCR_W, SCR_H, &nx7_font_lg, 14, 12, "7HACK FILES", UI_COL_TEXT);

    /* Top bar: 3 Scope pills */
    for (i = 0; i < SCOPE_COUNT; i++) {
        int px = 216 + i * 116;
        int act = (V.scope == i);
        ui_pill_aa(V.fb, SCR_W, SCR_H, px, 7, 108, 30, 6,
                   act ? UI_COL_SEL : UI_COL_OFF_BG,
                   act ? UI_COL_SEL_BORDER : UI_COL_BORDER);
        ui_aa_text_center(V.fb, SCR_W, SCR_H, &nx7_font_md, px + 54, 14,
                          SCOPE_LABELS[i], act ? UI_COL_TEXT : UI_COL_MUTED);
    }

    snprintf(cnt_buf, sizeof cnt_buf, "%d/%d",
             V.nentries > 0 ? V.sel + 1 : 0, V.nentries);
    ui_aa_text_right(V.fb, SCR_W, SCR_H, &nx7_font_md, SCR_W - 14, 14, cnt_buf, UI_COL_AMBER);

    /* Filter pills (7 x 80px) + Sort pill (118px) */
    for (i = 0; i < FLT_COUNT; i++) {
        int fx = 10 + i * 82;
        int act = (V.filter == i);
        ui_pill_aa(V.fb, SCR_W, SCR_H, fx, FLT_Y + 5, 76, 26, 5,
                   act ? 0xFF214E70U : UI_COL_OFF_BG,
                   act ? UI_COL_CYAN : UI_COL_BORDER);
        ui_aa_text_center(V.fb, SCR_W, SCR_H, &nx7_font_sm, fx + 38, FLT_Y + 12,
                          FLT_LABELS[i], act ? UI_COL_TEXT : UI_COL_MUTED);
    }
    ui_pill_aa(V.fb, SCR_W, SCR_H, 590, FLT_Y + 5, 118, 26, 5, 0xFF332818U, UI_COL_AMBER);
    {
        char sbuf[24];
        snprintf(sbuf, sizeof sbuf, "SORT:%s", SORT_LABELS[V.sort_mode]);
        ui_aa_text_center(V.fb, SCR_W, SCR_H, &nx7_font_sm, 590 + 59, FLT_Y + 12, sbuf, UI_COL_AMBER);
    }

    /* Path / Status strip */
    if (V.scope == SCOPE_ALL) {
        char rel[96];
        rel_folder(V.cur_dir, rel, sizeof rel);
        snprintf(path_lbl, sizeof path_lbl, "SD:%s   (Filter: %s, Sort: %s)",
                 rel, FLT_LABELS[V.filter], SORT_LABELS[V.sort_mode]);
    } else if (V.scope == SCOPE_7HACK) {
        snprintf(path_lbl, sizeof path_lbl, "7Hack Outputs & Logs (1017HACK, 7HACK, logs)   Sort: %s",
                 SORT_LABELS[V.sort_mode]);
    } else {
        snprintf(path_lbl, sizeof path_lbl, "All Camera & 7Hack DCIM Media   Sort: %s",
                 SORT_LABELS[V.sort_mode]);
    }
    ui_aa_text_clip(V.fb, SCR_W, SCR_H, &nx7_font_sm, 14, PATH_Y + 6,
                    V.status_msg[0] ? V.status_msg : path_lbl, SCR_W - 28,
                    V.status_msg[0] ? UI_COL_ON_FG : UI_COL_MUTED);

    /* File Rows */
    if (V.nentries == 0) {
        ui_aa_text_center(V.fb, SCR_W, SCR_H, &nx7_font_lg, SCR_W / 2, LIST_Y + 110,
                          "No files match current filter", UI_COL_MUTED);
        ui_aa_text_center(V.fb, SCR_W, SCR_H, &nx7_font_md, SCR_W / 2, LIST_Y + 145,
                          "Press LEFT/RIGHT to change Scope or FN for Filter", UI_COL_CYAN);
    } else {
        int has_sb = (V.nentries > VIS_ROWS);
        int row_w = has_sb ? (SCR_W - 22) : (SCR_W - 12);
        for (i = 0; i < VIS_ROWS; i++) {
            int idx = V.scroll_top + i;
            int ry = LIST_Y + i * ROW_H;
            const v_entry_t *e;
            int sel;
            char btxt[8], sz[24], dt[24], sub[120];
            uint32_t bcol;
            if (idx >= V.nentries) break;
            e = &V.entries[idx];
            sel = (idx == V.sel);

            if (sel) {
                ui_rrect_fill(V.fb, SCR_W, SCR_H, 6, ry + 2, row_w, ROW_H - 4, 5, 0xFF342218U);
                ui_rrect_stroke(V.fb, SCR_W, SCR_H, 6, ry + 2, row_w, ROW_H - 4, 5, 1, UI_COL_SEL_BORDER);
            } else if (i & 1) {
                ui_rect_fill(V.fb, SCR_W, SCR_H, 6, ry + 2, row_w, ROW_H - 4, UI_COL_ROW_ALT);
            }

            bcol = badge_color(e, btxt, sizeof btxt);
            ui_pill_aa(V.fb, SCR_W, SCR_H, 14, ry + 9, 46, 26, 4, bcol, 0xFF4A5568U);
            ui_aa_text_center(V.fb, SCR_W, SCR_H, &nx7_font_sm, 14 + 23, ry + 16, btxt, UI_COL_TEXT);

            ui_aa_text_clip(V.fb, SCR_W, SCR_H, &nx7_font_md, 70, ry + 7, e->name, 410,
                            sel ? UI_COL_TEXT : 0xFFE2E8F0U);
            snprintf(sub, sizeof sub, "%s%s", e->folder, e->is_hidden ? "  [HIDDEN]" : "");
            ui_aa_text_clip(V.fb, SCR_W, SCR_H, &nx7_font_sm, 70, ry + 26, sub, 410, UI_COL_MUTED);

            if (e->is_dir) {
                snprintf(sz, sizeof sz, e->kind == KIND_PARENT ? "UP" : "<DIR>");
            } else {
                fmt_size(e->size, sz, sizeof sz);
            }
            fmt_date(e->mtime, dt, sizeof dt);
            ui_aa_text_right(V.fb, SCR_W, SCR_H, &nx7_font_sm, 6 + row_w - 12, ry + 7, sz,
                             sel ? UI_COL_AMBER : UI_COL_TEXT);
            ui_aa_text_right(V.fb, SCR_W, SCR_H, &nx7_font_sm, 6 + row_w - 12, ry + 26, dt, UI_COL_MUTED);
        }

        if (has_sb) {
            int track_h = BOT_Y - LIST_Y - 12;
            int thumb_h = (track_h * VIS_ROWS) / V.nentries;
            int thumb_y;
            if (thumb_h < 20) thumb_h = 20;
            thumb_y = LIST_Y + 6 + ((track_h - thumb_h) * V.scroll_top) / (V.nentries - VIS_ROWS);
            ui_rect_fill(V.fb, SCR_W, SCR_H, SCR_W - 10, LIST_Y + 6, 5, track_h, 0xFF282F3AU);
            ui_rrect_fill(V.fb, SCR_W, SCR_H, SCR_W - 10, thumb_y, 5, thumb_h, 2, UI_COL_SEL);
        }
    }

    /* Bottom bar buttons */
    {
        static const char *const blabels[6] = { "UP", "DN", "FILTER", "SORT", "OPEN", "CLOSE" };
        static const int bx[6] = { 10, 96, 186, 296, 410, 598 };
        static const int bw[6] = { 78, 78, 102, 102, 114, 112 };
        for (i = 0; i < 6; i++) {
            uint32_t bg = (i == 4) ? UI_COL_SEL : ((i == 5) ? 0xFF3B2428U : UI_COL_OFF_BG);
            uint32_t bd = (i == 4) ? UI_COL_SEL_BORDER : UI_COL_BORDER;
            ui_pill_aa(V.fb, SCR_W, SCR_H, bx[i], BOT_Y + 8, bw[i], 40, 6, bg, bd);
            ui_aa_text_center(V.fb, SCR_W, SCR_H, &nx7_font_md, bx[i] + bw[i] / 2, BOT_Y + 20,
                              blabels[i], UI_COL_TEXT);
        }
    }
}

static void render_view_ui(void)
{
    const v_entry_t *e = (V.nentries > 0) ? &V.entries[V.sel] : NULL;
    int i;
    if (V.view_fb) memcpy(V.fb, V.view_fb, sizeof V.fb);
    else ui_fill(V.fb, SCR_W, SCR_H, 0xFF0E1116U);

    if (V.view_kind == KIND_TXT) {
        int top_y = 48;
        int line_h = 21;
        int vis = 18;
        ui_aa_text(V.fb, SCR_W, SCR_H, &nx7_font_sm, 16, top_y - 16,
                   "Scroll: UP/DN | Next/Prev file: LEFT/RIGHT | Back: MENU", UI_COL_MUTED);
        for (i = 0; i < vis; i++) {
            int li = V.txt_scroll + i;
            if (li >= V.txt_nlines) break;
            ui_aa_text_clip(V.fb, SCR_W, SCR_H, &nx7_font_sm, 16, top_y + i * line_h,
                            V.txt_lines[li], SCR_W - 32, UI_COL_TEXT);
        }
    } else if ((V.view_kind != KIND_JPG && V.view_kind != KIND_SRW) || V.view_err) {
        char sz[32], dt[32], line[400];
        ui_rrect_fill(V.fb, SCR_W, SCR_H, 60, 100, SCR_W - 120, 250, 10, 0xFF181D24U);
        ui_rrect_stroke(V.fb, SCR_W, SCR_H, 60, 100, SCR_W - 120, 250, 10, 1, UI_COL_BORDER);
        if (e) {
            ui_aa_text_clip(V.fb, SCR_W, SCR_H, &nx7_font_lg, 84, 124, e->name, SCR_W - 168, UI_COL_TEXT);
            snprintf(line, sizeof line, "Path: %s", e->path);
            ui_aa_text_clip(V.fb, SCR_W, SCR_H, &nx7_font_sm, 84, 162, line, SCR_W - 168, UI_COL_CYAN);
            fmt_size(e->size, sz, sizeof sz);
            fmt_date(e->mtime, dt, sizeof dt);
            snprintf(line, sizeof line, "Type: %s  |  Size: %s (%ld B)  |  Modified: %s",
                     kind_label(e->kind), sz, (long)e->size, dt);
            ui_aa_text_clip(V.fb, SCR_W, SCR_H, &nx7_font_md, 84, 196, line, SCR_W - 168, UI_COL_AMBER);
            if (V.view_status[0]) {
                ui_aa_text_clip(V.fb, SCR_W, SCR_H, &nx7_font_md, 84, 238, V.view_status, SCR_W - 168, 0xFFFF7A66U);
            } else if (e->kind == KIND_VID) {
                ui_aa_text(V.fb, SCR_W, SCR_H, &nx7_font_md, 84, 238,
                           "Video clip metadata (use Samsung Playback to play MP4)", UI_COL_TEXT);
            } else if (V.magic_len > 0) {
                char hex[80];
                int k, pos = 0;
                for (k = 0; k < V.magic_len && k < 12; k++) {
                    pos += snprintf(hex + pos, sizeof hex - (size_t)pos, "%02X ", V.magic_bytes[k]);
                }
                snprintf(line, sizeof line, "Header: %s", hex);
                ui_aa_text_clip(V.fb, SCR_W, SCR_H, &nx7_font_sm, 84, 240, line, SCR_W - 168, UI_COL_MUTED);
            }
            ui_aa_text(V.fb, SCR_W, SCR_H, &nx7_font_sm, 84, 304,
                       "LEFT/RIGHT: Prev/Next   |   DEL: Delete   |   MENU: Back to list", UI_COL_MUTED);
        }
    }

    if (V.look_label) {
        char label[144];
        snprintf(label, sizeof label, "%s  |  %s", V.sel ? "AFTER" : "BEFORE", V.look_label);
        ui_rect_fill(V.fb, SCR_W, SCR_H, 0, 0, SCR_W, 38, 0xFF10141AU);
        ui_aa_text_clip(V.fb, SCR_W, SCR_H, &nx7_font_md, 14, 10, label, SCR_W - 28, UI_COL_TEXT);
        ui_rect_fill(V.fb, SCR_W, SCR_H, 0, 434, SCR_W, 46, 0xFF10141AU);
        ui_aa_text(V.fb, SCR_W, SCR_H, &nx7_font_md, 14, 449,
                   "OK or tap photo to compare", UI_COL_TEXT);
        ui_pill_aa(V.fb, SCR_W, SCR_H, 600, 439, 108, 36, 6, UI_COL_SEL, UI_COL_SEL_BORDER);
        ui_aa_text_center(V.fb, SCR_W, SCR_H, &nx7_font_md, 654, 449, "CLOSE", UI_COL_TEXT);
        return;
    }

    if (V.show_hud && e) {
        char sz[32], info[192];
        fmt_size(e->size, sz, sizeof sz);
        ui_rect_fill(V.fb, SCR_W, SCR_H, 0, 0, SCR_W, 38, 0xCC10141AU);
        ui_hline(V.fb, SCR_W, SCR_H, 0, 38, SCR_W, UI_COL_BORDER);
        if (V.view_orig_w > 0) {
            snprintf(info, sizeof info, "%s  (%dx%d, %s)  %dx",
                     e->name, V.view_orig_w, V.view_orig_h, sz, V.zoom);
        } else {
            snprintf(info, sizeof info, "%s  (%s)", e->name, sz);
        }
        ui_aa_text_clip(V.fb, SCR_W, SCR_H, &nx7_font_md, 14, 10, info, 580, UI_COL_TEXT);
        snprintf(info, sizeof info, "%d/%d", V.sel + 1, V.nentries);
        ui_aa_text_right(V.fb, SCR_W, SCR_H, &nx7_font_md, SCR_W - 14, 10, info, UI_COL_AMBER);

        ui_rect_fill(V.fb, SCR_W, SCR_H, 0, 434, SCR_W, 46, 0xCC10141AU);
        ui_hline(V.fb, SCR_W, SCR_H, 0, 434, SCR_W, UI_COL_BORDER);
        {
            static const char *const vlbl[6] = { "< PREV", "ZOOM", "HUD", "DEL", "NEXT >", "BACK" };
            static const int vx[6] = { 10, 128, 246, 364, 482, 600 };
            for (i = 0; i < 6; i++) {
                uint32_t bg = (i == 3) ? 0xFF5A2222U : ((i == 5) ? UI_COL_SEL : UI_COL_OFF_BG);
                uint32_t bd = (i == 5) ? UI_COL_SEL_BORDER : UI_COL_BORDER;
                ui_pill_aa(V.fb, SCR_W, SCR_H, vx[i], 439, 108, 36, 6, bg, bd);
                ui_aa_text_center(V.fb, SCR_W, SCR_H, &nx7_font_md, vx[i] + 54, 449, vlbl[i], UI_COL_TEXT);
            }
        }
    }
}

static void render_delete_modal(void)
{
    const v_entry_t *e = (V.nentries > 0) ? &V.entries[V.sel] : NULL;
    char prompt[160];
    ui_rect_fill(V.fb, SCR_W, SCR_H, 0, 0, SCR_W, SCR_H, 0xA0000000U);
    ui_rrect_fill(V.fb, SCR_W, SCR_H, 110, 148, SCR_W - 220, 184, 10, 0xFF181D24U);
    ui_rrect_stroke(V.fb, SCR_W, SCR_H, 110, 148, SCR_W - 220, 184, 10, 2, 0xFFE53935U);
    ui_aa_text_center(V.fb, SCR_W, SCR_H, &nx7_font_lg, SCR_W / 2, 172, "DELETE FILE?", 0xFFFF6E6EU);
    snprintf(prompt, sizeof prompt, "%s", e ? e->name : "");
    ui_aa_text_center(V.fb, SCR_W, SCR_H, &nx7_font_md, SCR_W / 2, 212, prompt, UI_COL_TEXT);
    ui_pill_aa(V.fb, SCR_W, SCR_H, 150, 258, 190, 48, 6, 0xFFC62828U, 0xFFFF6E6EU);
    ui_aa_text_center(V.fb, SCR_W, SCR_H, &nx7_font_md, 245, 274, "OK = DELETE", UI_COL_TEXT);
    ui_pill_aa(V.fb, SCR_W, SCR_H, 380, 258, 190, 48, 6, UI_COL_OFF_BG, UI_COL_BORDER);
    ui_aa_text_center(V.fb, SCR_W, SCR_H, &nx7_font_md, 475, 274, "MENU = CANCEL", UI_COL_TEXT);
}

static void render_ui(void)
{
    if (V.mode == MODE_VIEW) {
        render_view_ui();
    } else {
        render_list_ui();
    }
    if (V.confirm_del) {
        render_delete_modal();
    }
    ui_premultiply_fb(V.fb, (size_t)SCR_W * (size_t)SCR_H);
    if (!V.headless && V.img) {
        evas_object_image_data_set(V.img, V.fb);
        evas_object_image_data_update_add(V.img, 0, 0, SCR_W, SCR_H);
    }
    sync_zone_visibility();
}

static void open_selected_entry(void)
{
    v_entry_t *e;
    if (V.nentries <= 0) return;
    e = &V.entries[V.sel];
    if (e->is_dir) {
        snprintf(V.cur_dir, sizeof V.cur_dir, "%s", e->path);
        V.scope = SCOPE_ALL;
        V.status_msg[0] = '\0';
        rescan_entries(NULL);
        render_ui();
        return;
    }
    V.mode = MODE_VIEW;
    V.zoom = 1;
    V.show_hud = 1;
    load_current_view();
    render_ui();
}

static void do_delete_confirmed(void)
{
    if (V.nentries > 0 && V.sel >= 0 && V.sel < V.nentries) {
        v_entry_t *e = &V.entries[V.sel];
        if (!e->is_dir) {
            if (unlink(e->path) == 0) {
                snprintf(V.status_msg, sizeof V.status_msg, "Deleted: %s", e->name);
                rescan_entries(NULL);
                if (V.mode == MODE_VIEW) {
                    if (V.nentries == 0) {
                        V.mode = MODE_LIST;
                    } else {
                        load_current_view();
                    }
                }
            } else {
                snprintf(V.status_msg, sizeof V.status_msg, "Delete failed (%d)", errno);
            }
        }
    }
    V.confirm_del = 0;
    render_ui();
}

static void move_view_neighbor(int delta)
{
    int idx = V.sel;
    int tries;
    if (V.nentries <= 1) return;
    for (tries = 0; tries < V.nentries; tries++) {
        idx = (idx + delta + V.nentries) % V.nentries;
        if (!V.entries[idx].is_dir) {
            V.sel = idx;
            V.zoom = 1;
            load_current_view();
            render_ui();
            return;
        }
    }
}

static void nav_action(int act, int src)
{
    long now;
    if (act == ACT_NONE) return;
    if (!V.headless) {
        now = now_ms();
        if (src <= 1 && V.last_act_src <= 1 && src != V.last_act_src &&
            act == V.last_act && (now - V.last_act_ms) < 80) {
            return;
        }
        V.last_act = act;
        V.last_act_src = src;
        V.last_act_ms = now;
    }

    if (V.look_label) {
        if (act == ACT_EXIT) {
            V.exited = 1;
            if (!V.headless) elm_exit();
        } else if (act == ACT_OK || act == ACT_LEFT || act == ACT_RIGHT) {
            V.sel = 1 - V.sel;
            load_current_view();
            render_ui();
        }
        return;
    }

    if (V.confirm_del) {
        if (act == ACT_OK) {
            do_delete_confirmed();
        } else {
            V.confirm_del = 0;
            if (!V.headless) render_ui();
        }
        return;
    }

    if (V.mode == MODE_VIEW) {
        switch (act) {
        case ACT_LEFT:
        case ACT_DIAL_UP:
            move_view_neighbor(-1);
            return;
        case ACT_RIGHT:
        case ACT_DIAL_DOWN:
            move_view_neighbor(1);
            return;
        case ACT_UP:
            if (V.view_kind == KIND_TXT) {
                if (V.txt_scroll > 0) V.txt_scroll -= 4;
                if (V.txt_scroll < 0) V.txt_scroll = 0;
            } else {
                V.show_hud = !V.show_hud;
            }
            if (!V.headless) render_ui();
            return;
        case ACT_DOWN:
            if (V.view_kind == KIND_TXT) {
                if (V.txt_scroll + 18 < V.txt_nlines) V.txt_scroll += 4;
            } else {
                V.show_hud = !V.show_hud;
            }
            if (!V.headless) render_ui();
            return;
        case ACT_OK:
            if (V.view_kind == KIND_JPG || V.view_kind == KIND_SRW) {
                V.zoom = (V.zoom == 1) ? 2 : 1;
                load_current_view();
            } else {
                V.show_hud = !V.show_hud;
            }
            if (!V.headless) render_ui();
            return;
        case ACT_DEL:
            V.confirm_del = 1;
            if (!V.headless) render_ui();
            return;
        case ACT_EXIT:
            V.mode = MODE_LIST;
            if (!V.headless) render_ui();
            return;
        default:
            return;
        }
    }

    switch (act) {
    case ACT_UP:
    case ACT_DIAL_UP:
        if (V.nentries > 0) V.sel = (V.sel > 0) ? (V.sel - 1) : (V.nentries - 1);
        break;
    case ACT_DOWN:
    case ACT_DIAL_DOWN:
        if (V.nentries > 0) V.sel = (V.sel + 1 < V.nentries) ? (V.sel + 1) : 0;
        break;
    case ACT_LEFT:
        V.scope = (V.scope + SCOPE_COUNT - 1) % SCOPE_COUNT;
        if (V.scope == SCOPE_ALL) snprintf(V.cur_dir, sizeof V.cur_dir, "%s", V.sd_root);
        V.status_msg[0] = '\0';
        rescan_entries(NULL);
        break;
    case ACT_RIGHT:
        V.scope = (V.scope + 1) % SCOPE_COUNT;
        if (V.scope == SCOPE_ALL) snprintf(V.cur_dir, sizeof V.cur_dir, "%s", V.sd_root);
        V.status_msg[0] = '\0';
        rescan_entries(NULL);
        break;
    case ACT_FILTER:
        V.filter = (V.filter + 1) % FLT_COUNT;
        V.status_msg[0] = '\0';
        rescan_entries(NULL);
        break;
    case ACT_SORT:
        V.sort_mode = (V.sort_mode + 1) % SORT_COUNT;
        V.status_msg[0] = '\0';
        rescan_entries(NULL);
        break;
    case ACT_OK:
        if (!V.headless) open_selected_entry();
        return;
    case ACT_DEL:
        if (V.nentries > 0 && !V.entries[V.sel].is_dir) {
            V.confirm_del = 1;
        }
        break;
    case ACT_EXIT:
        if (V.scope == SCOPE_ALL && strcmp(V.cur_dir, V.sd_root) != 0) {
            char *sl = strrchr(V.cur_dir, '/');
            if (sl && sl > V.cur_dir) *sl = '\0';
            if (strlen(V.cur_dir) < strlen(V.sd_root))
                snprintf(V.cur_dir, sizeof V.cur_dir, "%s", V.sd_root);
            rescan_entries(NULL);
            break;
        }
        V.exited = 1;
        if (!V.headless) elm_exit();
        return;
    default:
        return;
    }
    clamp_list();
    if (!V.headless) render_ui();
}

static void process_evdev_key(const struct input_event *ev)
{
    int act = ACT_NONE;
    int can_ok_exit;
    if (ev->type != EV_KEY || (ev->value != 1 && ev->value != 2)) return;
    can_ok_exit = (ev->value == 1) && (V.headless || (now_ms() - V.start_ms) >= 250);

    switch (ev->code) {
    case 72: case 103: act = ACT_UP; break;
    case 80: case 108: act = ACT_DOWN; break;
    case 75:           act = ACT_LEFT; break;
    case 77:           act = ACT_RIGHT; break;
    case 177: case 163: case 105: act = ACT_DIAL_DOWN; break;
    case 178: case 165: case 106: act = ACT_DIAL_UP; break;
    case 96: case 28:  if (can_ok_exit) act = ACT_OK; break;
    case 172: case 156: if (can_ok_exit) act = ACT_FILTER; break;
    case 185: case 186: if (can_ok_exit) act = ACT_SORT; break;
    case 83:            if (can_ok_exit) act = ACT_DEL; break;
    case KEY_POWER:
    case 125: case 126: /* Half/full press always returns directly to Samsung shooting. */
        if (ev->value == 1) {
            V.exited = 1;
            if (!V.headless) elm_exit();
        }
        return;
    case 127: case 1: case 183:
        if (can_ok_exit) act = ACT_EXIT;
        break;
    default: break;
    }
    if (act != ACT_NONE) nav_action(act, 1);
}

static int norm_touch_y(int raw)
{
    if (V.touch_ymax > 500 && raw >= SCR_H) {
        int y = (raw * SCR_H) / V.touch_ymax;
        if (y < 0) y = 0;
        if (y >= SCR_H) y = SCR_H - 1;
        return y;
    }
    return raw;
}

static void publish_viewer_touch(void)
{
    if (V.headless) return;
    static const char *const owners[3] = { "pending", "raw", "evas" };
    const char *own = owners[(V.touch_owner >= 0 && V.touch_owner <= 2) ? V.touch_owner : 0];
    FILE *f = fopen("/tmp/7h-viewer.touch.new", "w");
    if (!f) return;
    fprintf(f, "pid=%d owner=%s raw_frames=%u evas_down=%u evas_up=%u taps=%u dev=%s\n",
            (int)getpid(), own, V.raw_frames, V.evas_down, V.evas_up, V.taps,
            V.touch_dev[0] ? V.touch_dev : "none");
    fclose(f);
    rename("/tmp/7h-viewer.touch.new", "/tmp/7h-viewer.touch");
}

static void on_hit_scope(void *d, Evas *e, Evas_Object *o, void *ev);
static void on_hit_filter(void *d, Evas *e, Evas_Object *o, void *ev);
static void on_hit_sort(void *d, Evas *e, Evas_Object *o, void *ev);
static void on_hit_list_bot(void *d, Evas *e, Evas_Object *o, void *ev);
static void on_hit_view_btn(void *d, Evas *e, Evas_Object *o, void *ev);
static void on_hit_del_btn(void *d, Evas *e, Evas_Object *o, void *ev);

static void dispatch_viewer_tap_xy(int x, int y)
{
    int i;
    if (V.exited || x < 0 || x >= SCR_W || y < 0 || y >= SCR_H) return;

    if (V.confirm_del && !V.look_label) {
        if (y >= 258 && y < 306) {
            if (x >= 150 && x < 340) { V.taps++; publish_viewer_touch(); on_hit_del_btn((void *)(intptr_t)1, NULL, NULL, NULL); }
            else if (x >= 380 && x < 570) { V.taps++; publish_viewer_touch(); on_hit_del_btn((void *)(intptr_t)0, NULL, NULL, NULL); }
        }
        return;
    }

    if (V.mode == MODE_VIEW) {
        static const int vx[6] = { 10, 128, 246, 364, 482, 600 };
        if (y >= 434 && y < 480) {
            for (i = V.look_label ? 5 : 0; i < 6; i++) {
                if (x >= vx[i] && x < vx[i] + 108) {
                    V.taps++;
                    publish_viewer_touch();
                    on_hit_view_btn((void *)(intptr_t)i, NULL, NULL, NULL);
                    return;
                }
            }
        } else if (y >= 38 && y < 434) {
            V.taps++;
            publish_viewer_touch();
            on_hit_view_btn((void *)(intptr_t)6, NULL, NULL, NULL);
        }
        return;
    }

    if (V.look_label) return;

    /* MODE_LIST hit regions */
    if (y >= 4 && y < 40) {
        for (i = 0; i < SCOPE_COUNT; i++) {
            int sx = 216 + i * 116;
            if (x >= sx && x < sx + 110) {
                V.taps++;
                publish_viewer_touch();
                on_hit_scope((void *)(intptr_t)i, NULL, NULL, NULL);
                return;
            }
        }
    } else if (y >= FLT_Y + 2 && y < FLT_Y + 34) {
        for (i = 0; i < FLT_COUNT; i++) {
            int fx = 10 + i * 82;
            if (x >= fx && x < fx + 76) {
                V.taps++;
                publish_viewer_touch();
                on_hit_filter((void *)(intptr_t)i, NULL, NULL, NULL);
                return;
            }
        }
        if (x >= 590 && x < 708) {
            V.taps++;
            publish_viewer_touch();
            on_hit_sort(NULL, NULL, NULL, NULL);
            return;
        }
    } else if (y >= LIST_Y && y < LIST_Y + VIS_ROWS * ROW_H && x >= 6 && x < SCR_W - 10) {
        int row = (y - LIST_Y) / ROW_H;
        int idx = V.scroll_top + row;
        if (row >= 0 && row < VIS_ROWS && idx >= 0 && idx < V.nentries) {
            V.taps++;
            publish_viewer_touch();
            V.sel = idx;
            V.status_msg[0] = '\0';
            open_selected_entry();
            return;
        }
    } else if (y >= BOT_Y + 4 && y < BOT_Y + 52) {
        static const int bx[6] = { 10, 96, 186, 296, 410, 598 };
        static const int bw[6] = { 78, 78, 102, 102, 114, 112 };
        for (i = 0; i < 6; i++) {
            if (x >= bx[i] && x < bx[i] + bw[i]) {
                V.taps++;
                publish_viewer_touch();
                on_hit_list_bot((void *)(intptr_t)i, NULL, NULL, NULL);
                return;
            }
        }
    }
}

static void drain_touch_fd(void)
{
    struct input_event ev;
    if (V.touch_fd < 0) return;
    while (read(V.touch_fd, &ev, sizeof ev) == (ssize_t)sizeof ev) {
        if (ev.type == EV_ABS) {
            if (ev.code == ABS_MT_POSITION_X || ev.code == ABS_X) {
                V.touch_x = ev.value;
                V.raw_has_x = 1;
            } else if (ev.code == ABS_MT_POSITION_Y || ev.code == ABS_Y) {
                V.touch_y = norm_touch_y(ev.value);
                V.raw_has_y = 1;
                if (V.touch_down && V.touch_anchor_y < 0) V.touch_anchor_y = V.touch_y;
            } else if (ev.code == ABS_MT_TRACKING_ID) {
                if (ev.value < 0) {
                    int tap_ok = V.touch_down && !V.touch_dragged && V.raw_has_x && V.raw_has_y;
                    V.touch_down = 0;
                    if (tap_ok && V.touch_owner != 2) {
                        V.touch_owner = 1;
                        dispatch_viewer_tap_xy(V.touch_x, V.touch_y);
                    }
                } else {
                    V.touch_down = 1;
                    V.touch_dragged = 0;
                    V.touch_anchor_y = V.raw_has_y ? V.touch_y : -1;
                }
            }
        } else if (ev.type == EV_KEY && ev.code == BTN_TOUCH) {
            if (ev.value == 0) {
                int tap_ok = V.touch_down && !V.touch_dragged && V.raw_has_x && V.raw_has_y;
                V.touch_down = 0;
                if (tap_ok && V.touch_owner != 2) {
                    V.touch_owner = 1;
                    dispatch_viewer_tap_xy(V.touch_x, V.touch_y);
                }
            } else if (!V.touch_down) {
                V.touch_down = 1;
                V.touch_dragged = 0;
                V.touch_anchor_y = V.raw_has_y ? V.touch_y : -1;
            }
        } else if (ev.type == EV_SYN && ev.code == SYN_REPORT) {
            V.raw_frames++;
            if (V.raw_frames == 1 || (V.raw_frames % 16U) == 0) publish_viewer_touch();
            if (V.touch_down && V.touch_anchor_y >= 0 && V.mode == MODE_LIST && !V.confirm_del) {
                int dy = V.touch_y - V.touch_anchor_y;
                if (dy <= -42) {
                    V.touch_dragged = 1;
                    if (V.touch_owner == 0) V.touch_owner = 1;
                    V.touch_anchor_y = V.touch_y;
                    nav_action(ACT_DOWN, 2);
                } else if (dy >= 42) {
                    V.touch_dragged = 1;
                    if (V.touch_owner == 0) V.touch_owner = 1;
                    V.touch_anchor_y = V.touch_y;
                    nav_action(ACT_UP, 2);
                }
            }
        }
    }
}

static Eina_Bool on_poll_timer(void *data)
{
    int i;
    struct input_event ev;
    (void)data;
    if (ui_woke_from_suspend(&V.sleep_delta_ms) ||
        (V.look_label && now_ms() - V.start_ms >= 20000)) {
        V.exited = 1;
        unlink("/tmp/7h-viewer.pid");
        elm_exit();
        return EINA_FALSE;
    }
    for (i = 0; i < V.n_evfds && !V.exited; i++) {
        while (!V.exited && read(V.ev_fds[i], &ev, sizeof ev) == (ssize_t)sizeof ev) {
            process_evdev_key(&ev);
        }
    }
    if (!V.exited) drain_touch_fd();
    return V.exited ? EINA_FALSE : EINA_TRUE;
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
        V.exited = 1;
        elm_exit();
        return 1;
    }
    if (key_is(key, kname, "Menu") || key_is(key, kname, "Escape") ||
        key_is(key, kname, "BackSpace")) {
        nav_action(ACT_EXIT, 0);
    } else if (key_is(key, kname, "Up") || key_is(key, kname, "KP_Up")) {
        nav_action(ACT_UP, 0);
    } else if (key_is(key, kname, "Down") || key_is(key, kname, "KP_Down")) {
        nav_action(ACT_DOWN, 0);
    } else if (V.n_evfds == 0 && (key_is(key, kname, "Left") || key_is(key, kname, "KP_Left"))) {
        nav_action(ACT_LEFT, 0);
    } else if (V.n_evfds == 0 && (key_is(key, kname, "Right") || key_is(key, kname, "KP_Right"))) {
        nav_action(ACT_RIGHT, 0);
    } else if (key_is(key, kname, "Return") || key_is(key, kname, "KP_Enter")) {
        nav_action(ACT_OK, 0);
    } else if (key_is(key, kname, "Delete")) {
        nav_action(ACT_DEL, 0);
    } else if (key_is(key, kname, "f")) {
        nav_action(ACT_FILTER, 0);
    } else if (key_is(key, kname, "s")) {
        nav_action(ACT_SORT, 0);
    }
    return 1;
}

static int evas_claim_viewer(void)
{
    if (V.headless) return 1;
    V.evas_down++;
    if (V.touch_owner == 1) {
        publish_viewer_touch();
        return 0;
    }
    V.touch_owner = 2;
    V.taps++;
    publish_viewer_touch();
    return 1;
}

static void on_hit_scope(void *d, Evas *e, Evas_Object *o, void *ev)
{
    int idx = (int)(intptr_t)d;
    if (e && !evas_claim_viewer()) return;
    (void)o; (void)ev;
    if (idx >= 0 && idx < SCOPE_COUNT) {
        V.scope = idx;
        if (V.scope == SCOPE_ALL) snprintf(V.cur_dir, sizeof V.cur_dir, "%s", V.sd_root);
        V.status_msg[0] = '\0';
        rescan_entries(NULL);
        render_ui();
    }
}

static void on_hit_filter(void *d, Evas *e, Evas_Object *o, void *ev)
{
    int idx = (int)(intptr_t)d;
    if (e && !evas_claim_viewer()) return;
    (void)o; (void)ev;
    if (idx >= 0 && idx < FLT_COUNT) {
        V.filter = idx;
        V.status_msg[0] = '\0';
        rescan_entries(NULL);
        render_ui();
    }
}

static void on_hit_sort(void *d, Evas *e, Evas_Object *o, void *ev)
{
    if (e && !evas_claim_viewer()) return;
    (void)d; (void)o; (void)ev;
    nav_action(ACT_SORT, 2);
}

static void on_hit_row_down(void *d, Evas *e, Evas_Object *o, void *ev)
{
    int row = (int)(intptr_t)d;
    int idx = V.scroll_top + row;
    (void)o; (void)ev;
    if (e) {
        V.evas_down++;
        if (V.touch_owner == 1) { publish_viewer_touch(); return; }
        publish_viewer_touch();
    }
    V.down_row = -1;
    V.touch_dragged = 0;
    if (idx >= 0 && idx < V.nentries) {
        V.down_row = row;
        V.sel = idx;
        V.status_msg[0] = '\0';
        render_ui();
    }
}

static void on_hit_row_up(void *d, Evas *e, Evas_Object *o, void *ev)
{
    int row = (int)(intptr_t)d;
    int idx = V.scroll_top + row;
    (void)o; (void)ev;
    drain_touch_fd();
    if (e) {
        V.evas_up++;
        if (V.touch_owner == 1) { V.down_row = -1; publish_viewer_touch(); return; }
    }
    if (!V.touch_dragged && V.down_row == row && idx >= 0 && idx < V.nentries) {
        if (e) { V.touch_owner = 2; V.taps++; publish_viewer_touch(); }
        V.sel = idx;
        open_selected_entry();
    }
    V.down_row = -1;
    V.touch_dragged = 0;
}

static void on_hit_list_bot(void *d, Evas *e, Evas_Object *o, void *ev)
{
    int btn = (int)(intptr_t)d;
    if (e && !evas_claim_viewer()) return;
    (void)o; (void)ev;
    switch (btn) {
    case 0: nav_action(ACT_UP, 2); break;
    case 1: nav_action(ACT_DOWN, 2); break;
    case 2: nav_action(ACT_FILTER, 2); break;
    case 3: nav_action(ACT_SORT, 2); break;
    case 4: nav_action(ACT_OK, 2); break;
    case 5: nav_action(ACT_EXIT, 2); break;
    }
}

static void on_hit_view_btn(void *d, Evas *e, Evas_Object *o, void *ev)
{
    int btn = (int)(intptr_t)d;
    if (e && !evas_claim_viewer()) return;
    (void)o; (void)ev;
    if (V.look_label) {
        if (btn == 5) nav_action(ACT_EXIT, 2);
        if (btn == 6) nav_action(ACT_OK, 2);
        return;
    }
    switch (btn) {
    case 0: nav_action(ACT_LEFT, 2); break;
    case 1: nav_action(ACT_OK, 2); break;
    case 2: V.show_hud = !V.show_hud; render_ui(); break;
    case 3: nav_action(ACT_DEL, 2); break;
    case 4: nav_action(ACT_RIGHT, 2); break;
    case 5: nav_action(ACT_EXIT, 2); break;
    case 6: V.show_hud = !V.show_hud; render_ui(); break;
    }
}

static void on_hit_del_btn(void *d, Evas *e, Evas_Object *o, void *ev)
{
    int yes = (int)(intptr_t)d;
    if (e && !evas_claim_viewer()) return;
    (void)o; (void)ev;
    if (yes) do_delete_confirmed();
    else { V.confirm_del = 0; render_ui(); }
}

static Evas_Object *add_zone(Evas *evas, int x, int y, int w, int h,
                             void (*cb)(void *, Evas *, Evas_Object *, void *), int arg,
                             Evas_Object **arr, int *cnt, int maxn)
{
    Evas_Object *r = evas_object_rectangle_add(evas);
    evas_object_color_set(r, 0, 0, 0, 0);
    evas_object_move(r, x, y);
    evas_object_resize(r, w, h);
    evas_object_show(r);
    evas_object_event_callback_add(r, EVAS_CALLBACK_MOUSE_DOWN, cb, (void *)(intptr_t)arg);
    if (arr && cnt && *cnt < maxn) arr[(*cnt)++] = r;
    return r;
}

static int viewer_probe_touch_fd(const char *candidate)
{
    int fd = open(candidate, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return -1;
    char name[64] = "";
    struct input_absinfo ai;
    int has_mt = ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &ai) == 0 && ai.maximum > ai.minimum;
    int has_abs = !has_mt && ioctl(fd, EVIOCGABS(ABS_Y), &ai) == 0 && ai.maximum > ai.minimum;
    if (ioctl(fd, EVIOCGNAME(sizeof name), name) >= 0 && strstr(name, "Melfas")) {
        if (has_mt || has_abs) V.touch_ymax = ai.maximum;
        snprintf(V.touch_dev, sizeof V.touch_dev, "%s", candidate);
        return fd;
    }
    if (has_mt || has_abs) {
        V.touch_ymax = ai.maximum;
        snprintf(V.touch_dev, sizeof V.touch_dev, "%s", candidate);
        return fd;
    }
    close(fd);
    return -1;
}

static void open_evdevs(void)
{
    const char *env_devs = getenv("SEVENH_VIEWER_DEVS");
    const char *env_touch = getenv("SEVENH_VIEWER_TOUCH");
    const char *devs = (env_devs && *env_devs) ? env_devs : "/dev/event0 /dev/event1";
    char buf[256], *tok, *save = NULL;

    snprintf(buf, sizeof buf, "%s", devs);
    for (tok = strtok_r(buf, " ", &save); tok && V.n_evfds < 4; tok = strtok_r(NULL, " ", &save)) {
        int fd = open(tok, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd >= 0) V.ev_fds[V.n_evfds++] = fd;
    }
    if (env_touch && *env_touch) {
        V.touch_fd = open(env_touch, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (V.touch_fd >= 0) {
            struct input_absinfo ai;
            if (ioctl(V.touch_fd, EVIOCGABS(ABS_MT_POSITION_Y), &ai) == 0 && ai.maximum > ai.minimum)
                V.touch_ymax = ai.maximum;
            else if (ioctl(V.touch_fd, EVIOCGABS(ABS_Y), &ai) == 0 && ai.maximum > ai.minimum)
                V.touch_ymax = ai.maximum;
            snprintf(V.touch_dev, sizeof V.touch_dev, "%s", env_touch);
        }
        return;
    }
    static const char *const candidates[] = {
        "/dev/event2", "/dev/input/event2", "/dev/event3", "/dev/input/event3", NULL
    };
    for (int i = 0; candidates[i] && V.touch_fd < 0; i++) {
        V.touch_fd = viewer_probe_touch_fd(candidates[i]);
    }
}

static void close_input_fds(void)
{
    int i;
    for (i = 0; i < V.n_evfds; i++) {
        if (V.ev_fds[i] >= 0) close(V.ev_fds[i]);
        V.ev_fds[i] = -1;
    }
    if (V.touch_fd >= 0) close(V.touch_fd);
    V.touch_fd = -1;
}

static void json_print_str(const char *s)
{
    putchar('"');
    if (s) {
        for (; *s; s++) {
            unsigned char c = (unsigned char)*s;
            if (c == '"' || c == '\\') {
                putchar('\\');
                putchar((int)c);
            } else if (c < 0x20U) {
                printf("\\u%04x", (unsigned int)c);
            } else {
                putchar((int)c);
            }
        }
    }
    putchar('"');
}

static int has_dotdot_segment(const char *p)
{
    const char *s = p;
    if (!p) return 0;
    if (p[0] == '/') return 1;
    while (*s) {
        if (s[0] == '.' && s[1] == '.' && (s[2] == '\0' || s[2] == '/')) return 1;
        while (*s && *s != '/') s++;
        while (*s == '/') s++;
    }
    return 0;
}

static int add_direct_view(const char *path, int index)
{
    struct stat st;
    v_entry_t *entry;
    if (strlen(path) >= sizeof V.entries[0].path || viewer_lstat(path, &st) != 0 ||
        !S_ISREG(st.st_mode) || ensure_entries(index + 1) != 0) return -1;
    entry = &V.entries[index];
    memset(entry, 0, sizeof *entry);
    snprintf(entry->path, sizeof entry->path, "%s", path);
    const char *slash = strrchr(path, '/');
    snprintf(entry->name, sizeof entry->name, "%s", slash ? slash + 1 : path);
    entry->size = st.st_size;
    entry->mtime = st.st_mtime;
    entry->kind = classify_kind(entry->name, 0);
    V.nentries = index + 1;
    return 0;
}

static int load_look_comparison(const char *before, const char *after, const char *label)
{
    if (ensure_entries(2) != 0 || ensure_view_fb() != 0 ||
        add_direct_view(before, 0) != 0 || add_direct_view(after, 1) != 0 ||
        V.entries[0].kind != KIND_JPG || V.entries[1].kind != KIND_JPG) return -1;
    V.look_label = label;
    V.mode = MODE_VIEW;
    V.sel = 1;
    load_current_view();
    return V.view_err ? -1 : 0;
}

int main(int argc, char **argv)
{
    Evas *evas;
    int i;

    memset(&V, 0, sizeof V);
    snprintf(V.sd_root, sizeof V.sd_root, "%s",
             (getenv("SEVENH_SD") && *getenv("SEVENH_SD")) ? getenv("SEVENH_SD") : "/opt/storage/sdcard");
    snprintf(V.cur_dir, sizeof V.cur_dir, "%s", V.sd_root);
    V.scope = SCOPE_7HACK;
    V.filter = FLT_ALL;
    V.sort_mode = SORT_NEWEST;
    V.mode = MODE_LIST;
    V.show_hud = 1;
    V.zoom = 1;
    V.lock_fd = -1;
    for (i = 0; i < 4; i++) V.ev_fds[i] = -1;
    V.touch_fd = -1;
    V.down_row = -1;

    if (argc > 1 && !strcmp(argv[1], "--probe")) {
        int rc = elm_init(argc, argv);
        printf("viewer_probe=%d ver=%s\n", rc, NX7_VERSION);
        elm_shutdown();
        return 0;
    }

    if (argc >= 3 && !strcmp(argv[1], "--list-json")) {
        int offset = 0, limit = 100, end, idx;
        const char *rel_dir = "";
        size_t rlen;
        time_t now = time(NULL);
        V.headless = 1;
        snprintf(V.sd_root, sizeof V.sd_root, "%s", argv[2]);
        rlen = strlen(V.sd_root);
        while (rlen > 1 && V.sd_root[rlen - 1] == '/') V.sd_root[--rlen] = '\0';
        snprintf(V.cur_dir, sizeof V.cur_dir, "%s", V.sd_root);
        if (argc > 3) V.scope = parse_scope(argv[3], SCOPE_7HACK);
        if (argc > 4) V.filter = parse_filter(argv[4], FLT_ALL);
        if (argc > 5) V.sort_mode = parse_sort(argv[5], SORT_NEWEST);
        if (argc > 6 && argv[6][0]) {
            rel_dir = argv[6];
            if (has_dotdot_segment(rel_dir)) {
                printf("{\"error\":\"invalid path\"}\n");
                return 2;
            }
            snprintf(V.cur_dir, sizeof V.cur_dir, "%s/%s", V.sd_root, rel_dir);
        }
        if (argc > 7) { offset = atoi(argv[7]); if (offset < 0) offset = 0; }
        if (argc > 8) { limit = atoi(argv[8]); if (limit < 1) limit = 1; if (limit > 500) limit = 500; }
        /* Ensure sort happens cleanly before pagination */
        rescan_entries(NULL);
        end = offset + limit;
        if (end > V.nentries) end = V.nentries;
        printf("{\"scope\":"); json_print_str(SCOPE_LABELS[V.scope]);
        printf(",\"filter\":"); json_print_str(FLT_LABELS[V.filter]);
        printf(",\"sort\":"); json_print_str(SORT_LABELS[V.sort_mode]);
        printf(",\"dir\":"); json_print_str(rel_dir);
        printf(",\"total\":%d,\"offset\":%d,\"limit\":%d,\"items\":[", V.nentries, offset, limit);
        for (idx = offset; idx < end; idx++) {
            const v_entry_t *e = &V.entries[idx];
            const char *rel = e->path;
            if (strncmp(rel, V.sd_root, rlen) == 0) {
                rel += rlen;
                while (*rel == '/') rel++;
            }
            if (idx > offset) putchar(',');
            printf("{\"name\":"); json_print_str(e->name);
            printf(",\"rel\":"); json_print_str(rel);
            printf(",\"folder\":"); json_print_str(e->folder);
            printf(",\"size\":%lld,\"mtime\":%lld,\"kind\":", (long long)e->size, (long long)e->mtime);
            json_print_str(kind_label(e->kind));
            int ready = gallery_media_ready(e->path, e->kind, e->size, e->mtime, now);
            printf(",\"is_dir\":%d,\"hidden\":%d,\"sr\":%d,\"lut\":%d,\"ready\":%d,\"pair\":%d}",
                   e->is_dir, e->is_hidden, e->is_sr, e->is_lut, ready,
                   ready && gallery_pair_ready(e, now));
        }
        printf("]}\n");
        return 0;
    }

    if (argc >= 4 && !strcmp(argv[1], "--test-render")) {
        V.headless = 1;
        snprintf(V.sd_root, sizeof V.sd_root, "%s", argv[2]);
        snprintf(V.cur_dir, sizeof V.cur_dir, "%s", V.sd_root);
        if (argc > 4) V.scope = parse_scope(argv[4], SCOPE_7HACK);
        if (argc > 5) V.filter = parse_filter(argv[5], FLT_ALL);
        if (argc > 6) V.sort_mode = parse_sort(argv[6], SORT_NEWEST);
        rescan_entries(NULL);
        render_ui();
        if (ui_write_ppm(argv[3], V.fb, SCR_W, SCR_H) != 0) return 1;
        printf("viewer_render_ok out=%s count=%d scope=%s filter=%s sort=%s top=%s\n",
               argv[3], V.nentries, SCOPE_LABELS[V.scope], FLT_LABELS[V.filter],
               SORT_LABELS[V.sort_mode], V.nentries > 0 ? V.entries[0].name : "none");
        return 0;
    }

    if (argc >= 4 && !strcmp(argv[1], "--test-view")) {
        V.headless = 1;
        V.mode = MODE_VIEW;
        V.zoom = (argc > 4 && atoi(argv[4]) == 2) ? 2 : 1;
        if (add_direct_view(argv[2], 0) != 0 || ensure_view_fb() != 0) return 1;
        V.sel = 0;
        load_current_view();
        render_ui();
        if (ui_write_ppm(argv[3], V.fb, SCR_W, SCR_H) != 0) return 1;
        printf("viewer_view_ok out=%s kind=%s orig=%dx%d dec=%dx%d zoom=%d err=%d\n",
               argv[3], kind_label(V.view_kind), V.view_orig_w, V.view_orig_h,
               V.view_dec_w, V.view_dec_h, V.zoom, V.view_err);
        return 0;
    }

    if (argc == 7 && !strcmp(argv[1], "--test-look-preview")) {
        V.headless = 1;
        if (load_look_comparison(argv[2], argv[3], argv[4]) != 0) return 1;
        render_ui();
        if (ui_write_ppm(argv[5], V.fb, SCR_W, SCR_H) != 0) return 1;
        nav_action(ACT_DEL, 2);
        if (V.confirm_del || V.sel != 1) return 1;
        nav_action(ACT_OK, 2);
        if (V.sel != 0 || V.view_err || ui_write_ppm(argv[6], V.fb, SCR_W, SCR_H) != 0) return 1;
        nav_action(ACT_EXIT, 2);
        return V.exited ? 0 : 1;
    }

    if (argc == 5 && !strcmp(argv[1], "--look-preview")) {
        if (load_look_comparison(argv[2], argv[3], argv[4]) != 0) return 1;
    }

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--root") && i + 1 < argc) {
            snprintf(V.sd_root, sizeof V.sd_root, "%s", argv[++i]);
            snprintf(V.cur_dir, sizeof V.cur_dir, "%s", V.sd_root);
        } else if (!strcmp(argv[i], "--scope") && i + 1 < argc) {
            V.scope = parse_scope(argv[++i], SCOPE_7HACK);
        } else if (!strcmp(argv[i], "--filter") && i + 1 < argc) {
            V.filter = parse_filter(argv[++i], FLT_ALL);
        } else if (!strcmp(argv[i], "--sort") && i + 1 < argc) {
            V.sort_mode = parse_sort(argv[++i], SORT_NEWEST);
        }
    }

    V.lock_fd = open("/tmp/7h-viewer.lock", O_CREAT | O_RDWR | O_CLOEXEC, 0644);
    if (V.lock_fd >= 0 && flock(V.lock_fd, LOCK_EX | LOCK_NB) != 0) {
        close(V.lock_fd);
        return 0;
    }
    {
        FILE *pf = fopen("/tmp/7h-viewer.pid", "w");
        if (pf) {
            fprintf(pf, "%d\n", (int)getpid());
            fclose(pf);
        }
    }

    if (!V.look_label) rescan_entries(NULL);

    V.start_ms = now_ms();
    V.sleep_delta_ms = -1;
    ui_woke_from_suspend(&V.sleep_delta_ms);
    open_evdevs();
    publish_viewer_touch();

    elm_init(argc, argv);
    V.win = elm_win_add(NULL, "7Hack Viewer", ELM_WIN_DIALOG_BASIC);
    if (!V.win) {
        close_input_fds();
        unlink("/tmp/7h-viewer.pid");
        if (V.lock_fd >= 0) close(V.lock_fd);
        return 1;
    }
    elm_win_title_set(V.win, "7Hack Viewer");
    elm_win_borderless_set(V.win, EINA_TRUE);
    evas_object_move(V.win, 0, 0);
    evas_object_resize(V.win, SCR_W, SCR_H);

    evas = evas_object_evas_get(V.win);
    V.img = evas_object_image_add(evas);
    evas_object_image_colorspace_set(V.img, EVAS_COLORSPACE_ARGB8888);
    evas_object_image_alpha_set(V.img, EINA_TRUE);
    evas_object_image_size_set(V.img, SCR_W, SCR_H);
    evas_object_image_fill_set(V.img, 0, 0, SCR_W, SCR_H);
    evas_object_image_data_set(V.img, V.fb);
    evas_object_resize(V.img, SCR_W, SCR_H);
    evas_object_show(V.img);
    elm_win_resize_object_add(V.win, V.img);

    /* List and file-management hit zones are absent in the comparison. */
    if (!V.look_label) {
        for (i = 0; i < SCOPE_COUNT; i++) {
            add_zone(evas, 216 + i * 116, 4, 110, 36, on_hit_scope, i,
                     V.zones.list_zones, &V.zones.n_list_zones, 40);
        }
        for (i = 0; i < FLT_COUNT; i++) {
            add_zone(evas, 10 + i * 82, FLT_Y + 2, 76, 32, on_hit_filter, i,
                     V.zones.list_zones, &V.zones.n_list_zones, 40);
        }
        add_zone(evas, 590, FLT_Y + 2, 118, 32, on_hit_sort, 0,
                 V.zones.list_zones, &V.zones.n_list_zones, 40);
        for (i = 0; i < VIS_ROWS; i++) {
            Evas_Object *r = add_zone(evas, 6, LIST_Y + i * ROW_H, SCR_W - 16, ROW_H, on_hit_row_down, i,
                                      V.zones.list_zones, &V.zones.n_list_zones, 40);
            evas_object_event_callback_add(r, EVAS_CALLBACK_MOUSE_UP, on_hit_row_up, (void *)(intptr_t)i);
        }
        {
            static const int bx[6] = { 10, 96, 186, 296, 410, 598 };
            static const int bw[6] = { 78, 78, 102, 102, 114, 112 };
            for (i = 0; i < 6; i++) {
                add_zone(evas, bx[i], BOT_Y + 4, bw[i], 48, on_hit_list_bot, i,
                         V.zones.list_zones, &V.zones.n_list_zones, 40);
            }
        }
    }

    /* Viewer hit zones */
    add_zone(evas, 0, 38, SCR_W, 396, on_hit_view_btn, 6,
             V.zones.view_zones, &V.zones.n_view_zones, 16);
    {
        static const int vx[6] = { 10, 128, 246, 364, 482, 600 };
        for (i = V.look_label ? 5 : 0; i < 6; i++) {
            add_zone(evas, vx[i], 434, 108, 46, on_hit_view_btn, i,
                     V.zones.view_zones, &V.zones.n_view_zones, 16);
        }
    }

    /* Delete confirmation modal hit zones */
    if (!V.look_label) {
        add_zone(evas, 150, 258, 190, 48, on_hit_del_btn, 1,
                 V.zones.del_zones, &V.zones.n_del_zones, 4);
        add_zone(evas, 380, 258, 190, 48, on_hit_del_btn, 0,
                 V.zones.del_zones, &V.zones.n_del_zones, 4);
    }

    render_ui();

    ecore_event_handler_add(ECORE_EVENT_KEY_DOWN, on_key_down, NULL);
    ecore_timer_add(0.03, on_poll_timer, NULL);

    evas_object_show(V.win);
    elm_win_raise(V.win);
    elm_win_activate(V.win);
    evas_object_focus_set(V.img, EINA_TRUE);

    elm_run();
    publish_viewer_touch();
    unlink("/tmp/7h-viewer.pid");
    elm_shutdown();
    close_input_fds();
    if (V.lock_fd >= 0) close(V.lock_fd);
    return 0;
}
