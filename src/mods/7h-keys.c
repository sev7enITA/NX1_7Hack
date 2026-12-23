/*
 * 7h-keys - 7Hack input watcher for the Samsung NX1 (replaces the upstream keyscan). GPLv3.
 *
 * Reads the camera's input devices READ-ONLY (no grab: the camera keeps every key and touch) and runs
 * scripts from <scripts dir>, always in the background (a slow script never blocks input handling):
 *   EV_<KEY>.sh      +/- (EV, key code 150 on NX1) held, then <KEY> pressed      e.g. EV_OK.sh = 7Hack menu
 *   EV_EV.sh         +/- pressed twice within 500 ms
 *   TOUCH_SWIPE.sh   a finger lands on the top edge (y < 25 of 480) and slides down more than 120 px within 1 s
 *   TOUCH_TAP2.sh    two fingers land together and lift together without moving (two-finger tap)
 *   auto/<name>.sh   at start and after every wake from sleep (the NX1 suspends when switched off);
 *                    the names listed in auto/order run first, then the rest in alphabetical order
 * Option "bbaf": back-button AF (AF-ON press = AF, release = MF so the half press does not focus).
 * Option "debug": every key and touch event goes to the log, to map keys and the touchscreen on the camera.
 *
 * Fixes the upstream keyscan bug on NX1: a single press of EV (code 150) fired the "EV_EV" combo, so
 * "EV + OK" could never happen and every +/- press would have run EV_EV.sh.
 *
 * Usage: 7h-keys <scripts dir> [bbaf] [debug]
 *        7h-keys --version
 * Environment (tests): SEVENH_KEYS_DEVS (input devices), SEVENH_KEYS_TOUCH (which one is the touchscreen),
 *   SEVENH_KEYS_PID, SEVENH_KEYS_STATUS, SEVENH_KEYS_LOG, SEVENH_CGROUP (where to leave the service cgroup)
 *   and one SEVENH_KEYS_<NAME> per tunable below.
 * At start it leaves the cgroup of the service it was started in (di-camera-app.service from the SD trigger).
 * A short report is always written to the status file: from a saved log it tells which devices deliver
 * events on a real camera and which gestures were recognised.
 * No threads, no EFL, no camera libraries: one static ARM binary (the camera runs Linux 3.5 / glibc 2.13).
 * Single instance (flock on the pid file).
 */
#define _GNU_SOURCE
#include "nx7.h"
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <linux/input.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define MAXDEV     8
#define MAXSLOT    12
#define MAXDEVNAME 64

#define KEY_EV_NX1   150
#define KEY_EV_NX500 173
#define LCD_H        480    /* lines of the NX1 LCD as the touchscreen reports it (720 x 480) */
#define HDMI_H       720    /* lines of the virtual HDMI screen the touch driver uses while HDMI is connected */
#define KEY_AFON     188

static const char *scripts = "/opt/usr/7hack/scripts";
static int debug, bbaf;
static FILE *dlog;
static const char *pid_path = "/tmp/7h-keys.pid";
static const char *status_path = "/tmp/7h-keys.status";
static const char *log_path = "/tmp/7h-keys.log";

/* Tunables. An environment variable SEVENH_KEYS_<NAME> overrides each one (tests). */
static int EDGE_Y = 40;         /* px of 480: bezel-friendly top-edge swipe zone (~3.3mm on 3" LCD) */
static int SWIPE_DY = 120;      /* px: minimum downward travel of a swipe */
static int SWIPE_MS = 1000;     /* the swipe must be completed within this time */
static int TAP2_DOWN_MS = 250;  /* the second finger must land within this of the first */
static int TAP2_UP_MS = 400;    /* both fingers must be up within this of the second landing */
static int TAP2_MOVE_PX = 60;   /* neither finger may travel further than this for a two-finger tap */
static int AUTO_TIMEOUT = 30;   /* s: a script of auto/ that runs longer is stopped (0 = never) */
static int WAKE_MS = 3000;      /* ms of suspend time that counts as "the camera woke up" */
static int EV_DOUBLE_MS = 500;  /* two +/- presses within this time = EV_EV */
static int EV_CHORD_MS = 2000;  /* +/- chord expires after this long to avoid stuck EV state */

static pid_t auto_pid;          /* the runner of the auto/ scripts while it is busy */
static int dirty;               /* the status file must be rewritten */
static long nkeys, nframes, nswipe, ntap2, nwake, nauto;
static char lastg[96] = "none";
static char started[32] = "";
static char devlist[512] = "";

static const char *keyname(int c)
{
    switch (c) {
    case 96: return "OK";      case 183: return "PB";     case 172: return "FN";     case 83: return "DEL";
    case 72: return "UP";      case 80: return "DOWN";    case 75: return "LEFT";    case 77: return "RIGHT";
    case 156: return "AEL";    case 215: return "MOBILE"; case 125: return "S1";     case 126: return "S2";
    case 149: return "TOP_LCD"; case 151: return "EVF";   case 185: return "WB";     case 186: return "ISO";
    case 184: return "AF";     case 93: return "METERING"; case 193: return "FRONT"; case 188: return "AFON";
    case 150: case 173: return "EV";
    default: return NULL;
    }
}

static long clock_ms(clockid_t clk)
{
    struct timespec t;
    if (clock_gettime(clk, &t) < 0) return -1;
    return t.tv_sec * 1000L + t.tv_nsec / 1000000L;
}

static long mono_ms(void)  { return clock_ms(CLOCK_MONOTONIC); }

static long real_ms(void)
{
    struct timeval t;
    gettimeofday(&t, NULL);
    return t.tv_sec * 1000L + t.tv_usec / 1000L;
}

static void dbg(const char *fmt, ...)
{
    va_list ap;
    if (!debug || !dlog) return;
    fprintf(dlog, "%ld ", real_ms() / 1000);
    va_start(ap, fmt);
    vfprintf(dlog, fmt, ap);
    va_end(ap);
    fputc('\n', dlog);
    fflush(dlog);
}

static int env_int(const char *name, int def)
{
    const char *v = getenv(name);
    char *e;
    long n;
    if (!v || !*v) return def;
    n = strtol(v, &e, 10);
    return (*e == 0 && n >= 0 && n <= 100000) ? (int)n : def;
}

static const char *env_str(const char *name, const char *def)
{
    const char *v = getenv(name);
    return (v && *v) ? v : def;
}

static void append(const char *s)     /* one blank-separated token more in the device list */
{
    size_t l = strlen(devlist);
    if (l + strlen(s) + 2 >= sizeof devlist) return;
    if (l) { devlist[l++] = ' '; devlist[l] = 0; }
    memcpy(devlist + l, s, strlen(s) + 1);
}

/* "/bin/sh <path>" in the background, detached. timeout > 0: the script is stopped after that many seconds. */
static void spawn(const char *path, int timeout)
{
    pid_t p;
    if (access(path, R_OK) != 0) { dbg("no script %s", path); return; }
    dbg("run %s", path);
    p = fork();
    if (p == 0) {
        setsid();
        signal(SIGHUP, SIG_IGN);
        signal(SIGPIPE, SIG_IGN);
        if (timeout > 0) alarm((unsigned)timeout);
        execl("/bin/sh", "sh", path, (char *)NULL);
        _exit(127);
    }
    if (p < 0) dbg("fork failed: %s", strerror(errno));
}

static void gesture(const char *name, const char *detail)
{
    char path[512];
    snprintf(lastg, sizeof lastg, "%s %s", name, detail);
    dirty = 1;
    dbg("gesture %s", lastg);
    snprintf(path, sizeof path, "%s/%s.sh", scripts, name);
    spawn(path, 0);
}

/* ---- auto/ scripts: one after the other in a detached runner, so they never block input handling ---- */
static void auto_one(const char *what)
{
    char path[512];
    pid_t c;
    int st = 0;
    if (strchr(what, '/')) snprintf(path, sizeof path, "%s", what);
    else snprintf(path, sizeof path, "%s/auto/%s.sh", scripts, what);
    if (access(path, R_OK) != 0) return;
    c = fork();
    if (c == 0) {
        signal(SIGHUP, SIG_IGN);
        signal(SIGPIPE, SIG_IGN);
        if (AUTO_TIMEOUT > 0) alarm((unsigned)AUTO_TIMEOUT);
        setenv("NX7_BOOT", "1", 1);
        execl("/bin/sh", "sh", path, (char *)NULL);
        _exit(127);
    }
    if (c > 0) while (waitpid(c, &st, 0) < 0 && errno == EINTR) ;
}

static void auto_runner(void)   /* runs in the detached runner process */
{
    char path[512], line[128];
    char listed[32][96];         /* the names in auto/order: they are skipped in the alphabetical pass */
    int nlisted = 0;
    FILE *order;
    glob_t g;
    size_t i;
    int j;
    setsid();
    signal(SIGHUP, SIG_IGN);
    signal(SIGPIPE, SIG_IGN);
    /* 1. the names listed in auto/order, in that order (the on-screen button and the splash come first) */
    snprintf(path, sizeof path, "%s/auto/order", scripts);
    if ((order = fopen(path, "r")) != NULL) {
        while (fgets(line, sizeof line, order)) {
            char *s = line, *e;
            while (*s == ' ' || *s == '\t') s++;
            e = s + strlen(s);
            while (e > s && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' ' || e[-1] == '\t')) *--e = 0;
            if (*s == 0 || *s == '#' || strchr(s, '/')) continue;
            if (nlisted < 32) snprintf(listed[nlisted++], sizeof listed[0], "%s", s);
            auto_one(s);
        }
        fclose(order);
    }
    /* 2. every other script of auto/, in alphabetical order (glob sorts) */
    snprintf(path, sizeof path, "%s/auto/*.sh", scripts);
    if (glob(path, 0, NULL, &g) == 0) {
        for (i = 0; i < g.gl_pathc; i++) {
            const char *b = strrchr(g.gl_pathv[i], '/');
            size_t lb;
            b = b ? b + 1 : g.gl_pathv[i];
            lb = strlen(b);
            for (j = 0; j < nlisted; j++) {
                size_t ln = strlen(listed[j]);
                if (lb == ln + 3 && !memcmp(b, listed[j], ln) && !strcmp(b + ln, ".sh")) break;
            }
            if (j == nlisted) auto_one(g.gl_pathv[i]);
        }
        globfree(&g);
    }
    _exit(0);
}

static void run_auto(void)
{
    pid_t p;
    if (auto_pid > 0 && kill(auto_pid, 0) == 0) return;   /* the previous run is still busy */
    p = fork();
    if (p == 0) auto_runner();
    if (p > 0) { auto_pid = p; nauto++; dirty = 1; dbg("auto scripts"); }
}

/* ---- touchscreen: gestures (Linux MT protocol B, as the Melfas MMS100s sends it; single-touch ABS_X/ABS_Y too) ---- */
struct finger { int active, x0, y0, x, y, move; long tdown; };
static struct {
    int fd;                      /* -1: no touchscreen found */
    int xmin, ymin, ymax;
    int slot;
    struct finger f[MAXSLOT];
    int nactive, maxactive, seq_open;
    long t_first, t_second;      /* first finger down; second finger down */
    int locked;                  /* a gesture fired in this touch sequence: wait until every finger is up */
    int swipe_dead;              /* the first finger did not start on the top edge, was too slow, or a second came */
    int seq_move;                /* the largest travel of any finger in this touch sequence */
    char name[MAXDEVNAME], dev[MAXDEVNAME];
} tc = { .fd = -1, .xmin = 0, .ymin = 0, .ymax = 479, .slot = 0 };

/* A touch coordinate in pixels of the 720x480 LCD (NX1 board data: max_x 720, max_y 480; the kernel's flip
 * hooks exist but nothing calls them). With a HDMI monitor connected the driver maps every touch into a
 * 1280x720 virtual screen placed below the LCD area (y >= 480, set_ts_hdmi_info): bring it back. The reported
 * axis range is not used for this: it stays 0..1200 after the first HDMI connection while the coordinates
 * go back to 0..480. x is left as reported (only its travel is compared). */
static int tnorm(int raw)
{
    long v = raw;
    if (v >= LCD_H + 4) v = (v - LCD_H) * LCD_H / HDMI_H;
    if (v < 0) return 0;
    if (v > 2000) return 2000;
    return (int)v;
}

static void finger_down(struct finger *f, long now)
{
    if (f->active) return;
    f->active = 1; f->x0 = -1; f->y0 = -1; f->x = -1; f->y = -1; f->move = 0; f->tdown = now;
    tc.nactive++;
    if (tc.nactive == 1) {          /* a new touch sequence */
        tc.seq_open = 1; tc.t_first = now; tc.t_second = now;
        tc.locked = 0; tc.swipe_dead = 0; tc.maxactive = 1; tc.seq_move = 0;
    } else if (tc.nactive == 2) {
        tc.t_second = now;
    }
    if (tc.nactive > tc.maxactive) tc.maxactive = tc.nactive;
    dbg("finger down slot=%d n=%d", (int)(f - tc.f), tc.nactive);
}

static void finger_pos(struct finger *f, int v, int is_x, long now)
{
    int m;
    if (!f->active) finger_down(f, now);
    if (is_x) { if (f->x0 < 0) f->x0 = v; f->x = v; }
    else       { if (f->y0 < 0) f->y0 = v; f->y = v; }
    if (f->x0 < 0 || f->y0 < 0) return;
    m = abs(f->x - f->x0);
    if (abs(f->y - f->y0) > m) m = abs(f->y - f->y0);
    if (m > f->move) f->move = m;
    if (m > tc.seq_move) tc.seq_move = m;
}

static void tap2_check(long now)    /* every finger is up: was it a two-finger tap? */
{
    char d[80];
    if (tc.locked || tc.maxactive != 2) return;
    if (tc.t_second - tc.t_first > TAP2_DOWN_MS) return;
    if (now - tc.t_second > TAP2_UP_MS) return;
    if (tc.seq_move > TAP2_MOVE_PX) return;
    tc.locked = 1; ntap2++;
    snprintf(d, sizeof d, "down=%ldms up=%ldms move=%d", tc.t_second - tc.t_first, now - tc.t_second, tc.seq_move);
    gesture("TOUCH_TAP2", d);
}

static void finger_up(struct finger *f, long now)
{
    if (!f->active) return;
    f->active = 0;
    if (tc.nactive > 0) tc.nactive--;
    dbg("finger up slot=%d n=%d", (int)(f - tc.f), tc.nactive);
    if (tc.nactive == 0) {
        if (tc.seq_open) tap2_check(now);
        tc.seq_open = 0;
    }
}

static void all_up(long now)
{
    int i;
    for (i = 0; i < MAXSLOT; i++) if (tc.f[i].active) finger_up(&tc.f[i], now);
}

static void end_of_frame(long now)  /* a complete touch frame was received: look for the edge swipe */
{
    int i, dy;
    long dt;
    struct finger *fa = NULL;
    char d[80];
    if (!tc.seq_open || tc.locked || tc.nactive != 1) return;
    for (i = 0; i < MAXSLOT && !fa; i++) if (tc.f[i].active) fa = &tc.f[i];
    if (!fa || tc.swipe_dead || fa->y0 < 0) return;
    dt = now - fa->tdown;
    dy = fa->y - fa->y0;
    if (fa->y0 >= EDGE_Y || dt > SWIPE_MS || dy < -SWIPE_DY) { tc.swipe_dead = 1; return; }
    if (dy < SWIPE_DY) return;
    tc.locked = 1; nswipe++;
    snprintf(d, sizeof d, "y0=%d dy=%d ms=%ld", fa->y0, dy, dt);
    gesture("TOUCH_SWIPE", d);
}

static void touch_event(const struct input_event *e)
{
    long now = mono_ms();
    struct finger *f = &tc.f[(tc.slot >= 0 && tc.slot < MAXSLOT) ? tc.slot : 0];
    if (e->type == EV_ABS) {
        switch (e->code) {
        case ABS_MT_SLOT:
            tc.slot = (e->value >= 0 && e->value < MAXSLOT) ? e->value : 0;
            break;
        case ABS_MT_TRACKING_ID:
            if (e->value < 0) finger_up(f, now); else finger_down(f, now);
            break;
        case ABS_MT_POSITION_X:
            finger_pos(f, e->value, 1, now);
            break;
        case ABS_MT_POSITION_Y:
            finger_pos(f, tnorm(e->value), 0, now);
            break;
        case ABS_MT_TOUCH_MAJOR:
            if (e->value == 0) finger_up(f, now);
            break;
        case ABS_X:    /* single-touch devices, and the first finger of MT devices that also report ABS_X/Y */
            if (tc.nactive <= 1) finger_pos(&tc.f[0], e->value, 1, now);
            break;
        case ABS_Y:
            if (tc.nactive <= 1) finger_pos(&tc.f[0], tnorm(e->value), 0, now);
            break;
        }
    } else if (e->type == EV_KEY && e->code == BTN_TOUCH) {
        if (e->value == 0) all_up(now);
        else if (tc.nactive == 0) finger_down(&tc.f[0], now);
    }
    if (e->type == EV_SYN && e->code == SYN_REPORT) {
        nframes++;
        if (tc.nactive > 1) tc.swipe_dead = 1;
        end_of_frame(now);
    }
    dbg("touch %04x %04x %d", e->type, e->code, e->value);
}

/* is this input device a touchscreen? fills in its name and axis range */
static int is_touch(int fd)
{
    char name[MAXDEVNAME] = "";
    unsigned long absbit[(ABS_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = {0};
    struct input_absinfo ai;
    int y;
    if (ioctl(fd, EVIOCGNAME(sizeof name), name) >= 0) snprintf(tc.name, sizeof tc.name, "%s", name);
    if (ioctl(fd, EVIOCGBIT(EV_ABS, sizeof absbit), absbit) < 0) return 0;
    y = (int)((absbit[ABS_MT_POSITION_Y / (8 * sizeof(long))] >> (ABS_MT_POSITION_Y % (8 * sizeof(long)))) & 1);
    if (!y && !((absbit[ABS_Y / (8 * sizeof(long))] >> (ABS_Y % (8 * sizeof(long)))) & 1)) return 0;
    tc.ymin = 0; tc.ymax = 479; tc.xmin = 0;
    if (ioctl(fd, EVIOCGABS(y ? ABS_MT_POSITION_Y : ABS_Y), &ai) == 0 && ai.maximum > ai.minimum) {
        tc.ymin = ai.minimum; tc.ymax = ai.maximum;
    }
    if (ioctl(fd, EVIOCGABS(y ? ABS_MT_POSITION_X : ABS_X), &ai) == 0) tc.xmin = ai.minimum;
    return 1;
}

static void status_write(void)
{
    FILE *f = fopen(status_path, "w");
    if (!f) return;
    fprintf(f, "7h-keys %s pid=%d started=%s debug=%d scripts=%s\n", NX7_VERSION, (int)getpid(), started, debug, scripts);
    fprintf(f, "devices: %s\n", devlist[0] ? devlist : "none");
    if (tc.fd >= 0)
        fprintf(f, "touch: %s \"%s\" x=%d y=%d..%d\n", tc.dev, tc.name, tc.xmin, tc.ymin, tc.ymax);
    else
        fprintf(f, "touch: none (no device with ABS_MT_POSITION_Y or ABS_Y)\n");
    fprintf(f, "counters: keys=%ld touchframes=%ld swipe=%ld tap2=%ld wake=%ld auto=%ld\n",
            nkeys, nframes, nswipe, ntap2, nwake, nauto);
    fprintf(f, "last gesture: %s\n", lastg);
    fprintf(f, "tuning: edge_y=%d swipe_dy=%d swipe_ms=%d tap2_down_ms=%d tap2_up_ms=%d tap2_move_px=%d auto_timeout=%d\n",
            EDGE_Y, SWIPE_DY, SWIPE_MS, TAP2_DOWN_MS, TAP2_UP_MS, TAP2_MOVE_PX, AUTO_TIMEOUT);
    fclose(f);
}

/* open every input device; the first one with a touch axis is the touchscreen (SEVENH_KEYS_TOUCH forces it).
 * returns the highest fd (-1 = no device), *count = devices opened */
static int open_devs(const char *list, int *fds, int *count)
{
    char buf[512], *tok, *save = NULL;
    const char *forced = env_str("SEVENH_KEYS_TOUCH", "");
    int n = 0, mx = -1;
    devlist[0] = 0;
    snprintf(buf, sizeof buf, "%s", list);
    for (tok = strtok_r(buf, " ", &save); tok && n < MAXDEV; tok = strtok_r(NULL, " ", &save)) {
        int fd = open(tok, O_RDONLY | O_NONBLOCK | O_CLOEXEC);   /* O_NONBLOCK: a test pipe without a writer must not spin */
        int touch;
        if (fd < 0) { dbg("open %s: %s", tok, strerror(errno)); continue; }
        touch = 0;
        if (tc.fd < 0) {
            touch = *forced ? !strcmp(forced, tok) : is_touch(fd);
            if (*forced) is_touch(fd);               /* name and axis range of the forced device */
            if (touch) { tc.fd = fd; snprintf(tc.dev, sizeof tc.dev, "%s", tok); }
        }
        fds[n++] = fd;
        append(tok);
        if (touch) append("(touch)");
        if (fd > mx) mx = fd;
    }
    *count = n;
    return mx;
}

static void key_event(const struct input_event *e, int *ev_down, long *ev_last)
{
    char nm[32];
    const char *k;
    if (e->type != EV_KEY) return;
    nkeys++;
    dbg("key %s%d", e->value == 1 ? "down " : e->value == 0 ? "up " : "repeat ", e->code);
    if (e->code == KEY_POWER) {
        *ev_down = 0;
        *ev_last = -10000;
        if (e->value == 1) gesture("POWER", "KEY_POWER down");
        return;
    }
    if (e->code == KEY_EV_NX1 || e->code == KEY_EV_NX500) {
        if (e->value == 1) {
            long now = mono_ms();
            if (now - *ev_last <= EV_DOUBLE_MS) { gesture("EV_EV", "double press"); *ev_last = -10000; *ev_down = 0; }
            else { *ev_last = now; *ev_down = 1; }
        } else if (e->value == 0) *ev_down = 0;
        return;
    }
    if (bbaf && e->code == KEY_AFON && e->value != 2)
        nx7_st(e->value == 1 ? "cap capdtm setusr AFMODE 0x70001" : "cap capdtm setusr AFMODE 0x70003");
    if (*ev_down && e->value == 1) {
        long now = mono_ms();
        *ev_down = 0;
        if (now - *ev_last <= EV_CHORD_MS) {
            k = keyname((int)e->code);
            if (k) { snprintf(nm, sizeof nm, "EV_%s", k); gesture(nm, "key combo"); }
        }
    }
}

int main(int argc, char **argv)
{
    int fds[MAXDEV], n = 0, i, ev_down = 0, lockfd, mx, alive;
    FILE *cg;
    long ev_last = -10000, susp0 = -1, real0 = -1, last_status = 0, last_try = -10000;
    char devs[512];
    struct timeval tv;
    time_t now0;
    struct tm tm0;

    if (argc > 1 && !strcmp(argv[1], "--version")) { printf("7h-keys %s\n", NX7_VERSION); return 0; }
    if (argc > 1) scripts = argv[1];
    for (i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "bbaf")) bbaf = 1;
        if (!strcmp(argv[i], "debug")) debug = 1;
    }
    pid_path = env_str("SEVENH_KEYS_PID", pid_path);
    status_path = env_str("SEVENH_KEYS_STATUS", status_path);
    log_path = env_str("SEVENH_KEYS_LOG", log_path);
    EDGE_Y = env_int("SEVENH_KEYS_EDGE_Y", EDGE_Y);
    SWIPE_DY = env_int("SEVENH_KEYS_SWIPE_DY", SWIPE_DY);
    SWIPE_MS = env_int("SEVENH_KEYS_SWIPE_MS", SWIPE_MS);
    TAP2_DOWN_MS = env_int("SEVENH_KEYS_TAP2_DOWN_MS", TAP2_DOWN_MS);
    TAP2_UP_MS = env_int("SEVENH_KEYS_TAP2_UP_MS", TAP2_UP_MS);
    TAP2_MOVE_PX = env_int("SEVENH_KEYS_TAP2_MOVE_PX", TAP2_MOVE_PX);
    AUTO_TIMEOUT = env_int("SEVENH_KEYS_AUTO_TIMEOUT", AUTO_TIMEOUT);
    WAKE_MS = env_int("SEVENH_KEYS_WAKE_MS", WAKE_MS);
    EV_DOUBLE_MS = env_int("SEVENH_KEYS_EV_DOUBLE_MS", EV_DOUBLE_MS);
    EV_CHORD_MS = env_int("SEVENH_KEYS_EV_CHORD_MS", EV_CHORD_MS);
    snprintf(devs, sizeof devs, "%s", env_str("SEVENH_KEYS_DEVS", "/dev/event0 /dev/event1 /dev/event2 /dev/event3"));
    if (debug) dlog = fopen(log_path, "a");

    lockfd = open(pid_path, O_CREAT | O_RDWR | O_CLOEXEC, 0644);
    if (lockfd < 0 || flock(lockfd, LOCK_EX | LOCK_NB) != 0) { fprintf(stderr, "7h-keys: already running\n"); return 2; }
    if (ftruncate(lockfd, 0) == 0) {
        char b[16];
        int l = snprintf(b, sizeof b, "%d\n", (int)getpid());
        if (write(lockfd, b, (size_t)l) < 0) { /* nothing to do: the lock is what matters */ }
    }
    signal(SIGCHLD, SIG_DFL);
    signal(SIGHUP, SIG_IGN);
    signal(SIGPIPE, SIG_IGN);
    /* Leave the service cgroup we were started in (runtime only; the installer and 7hack-wake do the same).
     * The SD trigger starts us inside di-camera-app.service, and systemd kills whatever is left in a service
     * cgroup when that service stops or is restarted: the watcher, the button and the menu with it. */
    cg = fopen(env_str("SEVENH_CGROUP", "/sys/fs/cgroup/systemd/tasks"), "w");
    if (cg) { fprintf(cg, "%d\n", (int)getpid()); fclose(cg); }

    now0 = time(NULL);
    localtime_r(&now0, &tm0);
    strftime(started, sizeof started, "%H:%M:%S", &tm0);

    mx = open_devs(devs, fds, &n);
    alive = n;
    status_write();
    dbg("7h-keys %s started: %d device(s), touch=%s", NX7_VERSION, n, tc.fd >= 0 ? tc.dev : "none");
    if (!n) fprintf(stderr, "7h-keys: no input device yet: looking again every 5 s\n");
    /* the enabled mods run whatever happened to the devices (the main loop looks for them again every 5 s) */
    run_auto();
    last_status = mono_ms();

    for (;;) {
        fd_set rs;
        int r, woke = 0;
        long boot, mono, real;
        pid_t w;

        FD_ZERO(&rs);
        for (i = 0; i < n; i++) if (fds[i] >= 0) FD_SET(fds[i], &rs);
        tv.tv_sec = 1; tv.tv_usec = 0;
        r = (mx >= 0) ? select(mx + 1, &rs, NULL, NULL, &tv) : select(0, NULL, NULL, NULL, &tv);
        if (r < 0 && errno != EINTR) { dbg("select: %s", strerror(errno)); sleep(1); }

        while ((w = waitpid(-1, NULL, WNOHANG)) > 0) if (w == auto_pid) auto_pid = 0;   /* finished scripts */

        /* wake from sleep: the suspend time (BOOTTIME - MONOTONIC) grew, or the wall clock jumped */
        boot = clock_ms(CLOCK_BOOTTIME); mono = mono_ms(); real = real_ms();
        if (boot >= 0 && mono >= 0) {
            if (susp0 < 0) susp0 = boot - mono;
            else if (boot - mono - susp0 > WAKE_MS) { susp0 = boot - mono; woke = 1; }
        } else if (real0 >= 0 && real - real0 > WAKE_MS) woke = 1;
        real0 = real;
        if (woke) { ev_down = 0; nwake++; dirty = 1; dbg("wake from sleep: auto scripts again"); run_auto(); }

        if (r > 0) for (i = 0; i < n; i++) {
            struct input_event e;
            ssize_t rd;
            if (fds[i] < 0 || !FD_ISSET(fds[i], &rs)) continue;
            rd = read(fds[i], &e, sizeof e);
            if (rd != (ssize_t)sizeof e) {
                if (rd < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) continue;
                dbg("device fd %d is gone", fds[i]);
                if (fds[i] == tc.fd) tc.fd = -1;
                ev_down = 0;
                close(fds[i]); fds[i] = -1; alive--; dirty = 1;
                continue;
            }
            if (fds[i] == tc.fd) { touch_event(&e); continue; }
            key_event(&e, &ev_down, &ev_last);
        }
        if (alive <= 0 && mono_ms() - last_try > 5000) {   /* every device disappeared: look for them again */
            last_try = mono_ms();
            ev_down = 0;
            mx = open_devs(devs, fds, &n); alive = n; dirty = 1;
        }
        mono = mono_ms();
        if (dirty || mono - last_status > 30000) { status_write(); last_status = mono; dirty = 0; }
    }
    return 1;
}
