/*
 * 7h-keys - 7Hack input watcher & opt-in 10-minute display/power field recorder for Samsung NX1. GPLv3.
 *
 * Reads the camera's input devices READ-ONLY (no grab: the camera keeps every key and touch) and runs
 * scripts from <scripts dir>, always in the background (a slow script never blocks input handling):
 *   EV_<KEY>.sh      +/- (EV, key code 150 on NX1) held, then <KEY> pressed      e.g. EV_OK.sh = 7Hack menu
 *   EV_EV.sh         +/- pressed twice within 500 ms
 *   TOUCH_SWIPE.sh   a finger lands on the top edge (y < 40 of 480) and slides down more than 120 px within 1 s
 *   TOUCH_TAP2.sh    two fingers land together and lift together without moving (two-finger tap)
 *   POWER.sh         advisory cleanup on KEY_POWER press (cancels active non-preference 7Hack jobs)
 *   auto/<name>.sh   at start and after every wake from sleep (the NX1 suspends when switched off)
 *
 * When <SD>/7hack/POWER-TRACE is present at cold boot, records a bounded 10-minute diagnostic trace to
 * <SD>/7hack/logs/power-b4.tsv (~1s samples, ~15s batched SD writes + immediate event flushes, 128 KiB .1 rotation).
 */
#define _GNU_SOURCE
#include "nx7.h"
#include <ctype.h>
#include <dirent.h>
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
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define MAXDEV     8
#define MAXSLOT    12
#define MAXDEVNAME 64

#define KEY_EV_NX1   150
#define KEY_EV_NX500 173
#define LCD_H        480
#define HDMI_H       720
#define KEY_AFON     188

#define PTRACE_WINDOW_MS  600000L
#define PTRACE_SAMPLE_MS  1000L
#define PTRACE_FLUSH_MS   15000L
#define PTRACE_PROBE_MS   10000L
#define PTRACE_PROBE_TOUT 2500L
#define PTRACE_ROTATE_MAX 131072L
#define PTRACE_BATCH_CAP  20
#define PTRACE_ROW_MAX    1536

static const char *scripts = "/opt/usr/7hack/scripts";
static int debug, bbaf;
static FILE *dlog;
static const char *pid_path = "/tmp/7h-keys.pid";
static const char *status_path = "/tmp/7h-keys.status";
static const char *log_path = "/tmp/7h-keys.log";

static int EDGE_Y = 40;
static int SWIPE_DY = 120;
static int SWIPE_MS = 1000;
static int TAP2_DOWN_MS = 250;
static int TAP2_UP_MS = 400;
static int TAP2_MOVE_PX = 60;
static int AUTO_TIMEOUT = 30;
static int WAKE_MS = 3000;
static int EV_DOUBLE_MS = 500;
static int EV_CHORD_MS = 2000;

static pid_t auto_pid;
static int dirty;
static long nkeys, nframes, nswipe, ntap2, nwake, nauto;
static char lastg[96] = "none";
static char started[32] = "";
static char devlist[512] = "";

static volatile sig_atomic_t stop_sig;

static void on_term_sig(int sig)
{
    stop_sig = sig;
}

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

static long mono_ms(void) { return clock_ms(CLOCK_MONOTONIC); }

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

static void append(const char *s)
{
    size_t l = strlen(devlist);
    if (l + strlen(s) + 2 >= sizeof devlist) return;
    if (l) { devlist[l++] = ' '; devlist[l] = 0; }
    memcpy(devlist + l, s, strlen(s) + 1);
}

/* ---- 10-minute Beta 4 / 1.6.1 field power & touch trace (power-b4.tsv) ---- */
static struct {
    int enabled;
    int batch_n;
    int pending_flush;
    long start_ms;
    long last_sample_ms;
    long last_flush_ms;
    char sd_root[256];
    char log_dir[300];
    char tsv_path[320];
    char sys_class[256];
    char path_af[384];
    char path_card[384];
    char path_bl[384];
    char path_blp[384];
    char path_fb[384];
    char path_lcd[384];
    char path_bstat[384];
    char batch[PTRACE_BATCH_CAP][PTRACE_ROW_MAX];
    /* Non-blocking MONITOROUT probe state */
    pid_t probe_pid;
    int probe_fd;
    long probe_start_ms;
    long last_probe_try_ms;
    long monitor_ts_ms;
    char monitor[24];
    int probe_killed;
    /* Power & camera app tracking */
    int power_paused;
    int power_presses;
    long last_power_ms;
    int app_pid;
    int app_scanned;
    long last_app_scan_ms;
} PT;

static void resolve_glob_one(const char *base, const char *pattern, char *out, size_t outsz)
{
    char full[384];
    glob_t g;
    out[0] = 0;
    snprintf(full, sizeof full, "%s/%s", base, pattern);
    if (glob(full, 0, NULL, &g) == 0) {
        if (g.gl_pathc > 0 && g.gl_pathv[0])
            snprintf(out, outsz, "%s", g.gl_pathv[0]);
        globfree(&g);
    }
    if (!out[0]) snprintf(out, outsz, "%s", full);
}

static void read_clean_field(const char *p, char *out, size_t outsz)
{
    FILE *f;
    size_t i = 0;
    if (!p || !p[0] || outsz < 3) {
        if (outsz >= 3) strcpy(out, "NA");
        return;
    }
    f = fopen(p, "r");
    if (!f) {
        strcpy(out, "NA");
        return;
    }
    if (!fgets(out, (int)outsz, f)) {
        fclose(f);
        strcpy(out, "NA");
        return;
    }
    fclose(f);
    out[strcspn(out, "\r\n")] = 0;
    for (i = 0; out[i]; i++) {
        if (out[i] == '\t') out[i] = ' ';
    }
    while (i > 0 && out[i - 1] == ' ') out[--i] = 0;
    if (!out[0]) strcpy(out, "NA");
}

static void ptrace_kill_probe(int mark_cancelled)
{
    if (PT.probe_pid > 0) {
        kill(PT.probe_pid, SIGKILL);
        while (waitpid(PT.probe_pid, NULL, 0) < 0 && errno == EINTR) ;
        PT.probe_pid = 0;
    }
    if (PT.probe_fd >= 0) {
        close(PT.probe_fd);
        PT.probe_fd = -1;
    }
    if (mark_cancelled) {
        snprintf(PT.monitor, sizeof PT.monitor, "cancelled");
        PT.monitor_ts_ms = mono_ms();
    }
}

static void ptrace_poll_monitor(long now)
{
    if (PT.probe_pid > 0) {
        char buf[128];
        int st = 0;
        pid_t w = waitpid(PT.probe_pid, &st, WNOHANG);
        if (w == 0) {
            if (now - PT.probe_start_ms >= PTRACE_PROBE_TOUT) {
                ptrace_kill_probe(0);
                snprintf(PT.monitor, sizeof PT.monitor, "timeout");
                PT.monitor_ts_ms = now;
            }
            return;
        }
        ssize_t n = (PT.probe_fd >= 0) ? read(PT.probe_fd, buf, sizeof buf - 1) : -1;
        if (PT.probe_fd >= 0) { close(PT.probe_fd); PT.probe_fd = -1; }
        PT.probe_pid = 0;
        if (w > 0 && WIFEXITED(st) && WEXITSTATUS(st) == 0 && n > 0) {
            ssize_t j = 0;
            for (ssize_t k = 0; k < n; k++) {
                if (buf[k] != '\0') buf[j++] = buf[k];
            }
            buf[j] = 0;
            if (strstr(buf, "EVF")) snprintf(PT.monitor, sizeof PT.monitor, "EVF");
            else if (strstr(buf, "LCD")) snprintf(PT.monitor, sizeof PT.monitor, "LCD");
            else snprintf(PT.monitor, sizeof PT.monitor, "unknown");
        } else {
            snprintf(PT.monitor, sizeof PT.monitor, "unknown");
        }
        PT.monitor_ts_ms = now;
        return;
    }

    if (PT.power_paused) return;
    if (PT.last_probe_try_ms > 0 && now - PT.last_probe_try_ms < PTRACE_PROBE_MS) return;

    int pfd[2];
    if (pipe(pfd) != 0) return;
    PT.last_probe_try_ms = now;
    pid_t pid = fork();
    if (pid == 0) {
        const char *st_bin = env_str("SEVENH_ST", "/usr/bin/st");
        close(pfd[0]);
        dup2(pfd[1], 1);
        close(pfd[1]);
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) { dup2(devnull, 0); dup2(devnull, 2); if (devnull > 2) close(devnull); }
        execl(st_bin, "st", "cap", "capdtm", "getusr", "MONITOROUT", (char *)NULL);
        _exit(127);
    }
    close(pfd[1]);
    if (pid < 0) {
        close(pfd[0]);
        return;
    }
    fcntl(pfd[0], F_SETFL, O_NONBLOCK);
    fcntl(pfd[0], F_SETFD, FD_CLOEXEC);
    PT.probe_pid = pid;
    PT.probe_fd = pfd[0];
    PT.probe_start_ms = now;
}

static void ptrace_read_app(long now, char *out, size_t outsz)
{
    const char *proc_root = env_str("SEVENH_DIAG_PROC", "/proc");
    char p[512], buf[256];

    if (PT.app_pid <= 0 && (!PT.app_scanned || now - PT.last_app_scan_ms > 9999)) {
        DIR *d = opendir(proc_root);
        PT.app_scanned = 1;
        PT.last_app_scan_ms = now;
        if (d) {
            struct dirent *de;
            while ((de = readdir(d)) != NULL) {
                if (!isdigit((unsigned char)de->d_name[0])) continue;
                snprintf(p, sizeof p, "%s/%s/comm", proc_root, de->d_name);
                read_clean_field(p, buf, sizeof buf);
                if (strcmp(buf, "di-camera-app") == 0) {
                    PT.app_pid = (int)strtol(de->d_name, NULL, 10);
                    break;
                }
            }
            closedir(d);
        }
    }

    if (PT.app_pid > 0) {
        snprintf(p, sizeof p, "%s/%d/stat", proc_root, PT.app_pid);
        read_clean_field(p, buf, sizeof buf);
        char *rp = strrchr(buf, ')');
        if (rp && strstr(buf, "(di-camera-app)") && rp[1] == ' ' && rp[2]) {
            snprintf(out, outsz, "%d/%c", PT.app_pid, rp[2]);
            return;
        }
        PT.app_pid = 0;
    }
    snprintf(out, outsz, "unseen");
}

static void ptrace_flush(void)
{
    struct stat st;
    size_t add_bytes = 0;
    int i;
    FILE *f;

    if (!PT.batch_n) return;
    mkdir(PT.log_dir, 0755);
    for (i = 0; i < PT.batch_n; i++) add_bytes += strlen(PT.batch[i]);

    if (stat(PT.tsv_path, &st) == 0 && (long)(st.st_size + (off_t)add_bytes) > PTRACE_ROTATE_MAX) {
        char rot[340];
        snprintf(rot, sizeof rot, "%s.1", PT.tsv_path);
        rename(PT.tsv_path, rot);
    }
    f = fopen(PT.tsv_path, "a");
    if (!f) return;
    for (i = 0; i < PT.batch_n; i++) {
        if (fputs(PT.batch[i], f) == EOF) {
            fclose(f);
            return;
        }
    }
    if (fflush(f) == 0 && fclose(f) == 0) {
        PT.batch_n = 0;
        PT.pending_flush = 0;
        PT.last_flush_ms = mono_ms();
    } else {
        fclose(f);
    }
}

static void ptrace_sample(long now, const char *event)
{
    char af[16], card[16], bl[16], blp[16], fb[16], lcdp[16];
    char last_ui[96], job[64], bstat[140], app[32], handler[96], touch[256];
    const char *busy_file = env_str("SEVENH_BUSY_FILE", "/tmp/7h-busy");
    int menu_pf;
    long mon_age, since_pwr, bms;

    if (!PT.enabled) return;
    if (!event && now - PT.last_sample_ms < PTRACE_SAMPLE_MS) return;

    if (event) {
        if (strcmp(event, "power-key") == 0) {
            PT.power_paused = 1;
            PT.power_presses++;
            PT.last_power_ms = now;
            if (PT.probe_pid > 0) ptrace_kill_probe(1);
        } else if (strcmp(event, "wake") == 0) {
            PT.power_paused = 0;
        }
    }

    if (now - PT.start_ms >= PTRACE_WINDOW_MS) {
        PT.enabled = 0;
        if (PT.probe_pid > 0) ptrace_kill_probe(0);
        event = "trace-end";
    } else {
        ptrace_poll_monitor(now);
    }

    PT.last_sample_ms = now;
    read_clean_field(PT.path_af, af, sizeof af);
    read_clean_field(PT.path_card, card, sizeof card);
    read_clean_field(PT.path_bl, bl, sizeof bl);
    read_clean_field(PT.path_blp, blp, sizeof blp);
    read_clean_field(PT.path_fb, fb, sizeof fb);
    read_clean_field(PT.path_lcd, lcdp, sizeof lcdp);
    read_clean_field("/tmp/7h-menu.location", last_ui, sizeof last_ui);
    read_clean_field(busy_file, job, sizeof job);
    read_clean_field(PT.path_bstat, bstat, sizeof bstat);
    read_clean_field("/tmp/7h-power.phase", handler, sizeof handler);
    read_clean_field("/tmp/7h-menu.touch", touch, sizeof touch);
    ptrace_read_app(now, app, sizeof app);

    menu_pf = access("/tmp/7h-menu.pid", F_OK) == 0 ? 1 : 0;
    mon_age = PT.monitor_ts_ms > 0 ? (now - PT.monitor_ts_ms) : -1;
    since_pwr = PT.power_presses > 0 ? (now - PT.last_power_ms) : -1;
    bms = clock_ms(CLOCK_BOOTTIME);
    if (bms < 0) bms = now;

    if (PT.batch_n >= PTRACE_BATCH_CAP) {
        memmove(PT.batch[0], PT.batch[1], (PTRACE_BATCH_CAP - 1) * PTRACE_ROW_MAX);
        PT.batch_n = PTRACE_BATCH_CAP - 1;
    }
    snprintf(PT.batch[PT.batch_n++], PTRACE_ROW_MAX,
             "%ld\t%ld\t%s\taf=%s card=%s backlight=%s bl_power=%s fb_blank=%s "
             "menu_pidfile=%d last_ui=%s keys=%ld frames=%ld wake=%ld auto_pid=%d "
             "job=%s block_stat=%s monitor=%s monitor_age_ms=%ld lcd_power=%s app=%s "
             "power_presses=%d since_power_ms=%ld handler=[%s] touch=[%s] boot_ms=%ld version=%s\n",
             (long)time(NULL), now, event ? event : "sample",
             af, card, bl, blp, fb, menu_pf, last_ui,
             nkeys, nframes, nwake, (int)auto_pid,
             job, bstat, PT.monitor, mon_age, lcdp, app,
             PT.power_presses, since_pwr, handler, touch, bms, NX7_VERSION);

    if (event) PT.pending_flush = 1;
    if (PT.pending_flush || now - PT.last_flush_ms >= PTRACE_FLUSH_MS || !PT.enabled) {
        ptrace_flush();
    }
}

static void ptrace_init(long now)
{
    char marker[320];
    struct stat st;

    memset(&PT, 0, sizeof PT);
    PT.probe_fd = -1;
    snprintf(PT.monitor, sizeof PT.monitor, "unobserved");
    snprintf(PT.sd_root, sizeof PT.sd_root, "%s", env_str("SEVENH_SD", "/mnt/mmc"));
    snprintf(marker, sizeof marker, "%s/7hack/POWER-TRACE", PT.sd_root);
    if (access(marker, F_OK) != 0) return;

    PT.enabled = 1;
    PT.start_ms = now;
    PT.last_flush_ms = now;
    snprintf(PT.log_dir, sizeof PT.log_dir, "%s/7hack/logs", PT.sd_root);
    snprintf(PT.tsv_path, sizeof PT.tsv_path, "%s/power-b4.tsv", PT.log_dir);
    snprintf(PT.sys_class, sizeof PT.sys_class, "%s", env_str("SEVENH_DIAG_CLASS", "/sys/class"));

    snprintf(PT.path_af, sizeof PT.path_af, "%s/leds/af/brightness", PT.sys_class);
    snprintf(PT.path_card, sizeof PT.path_card, "%s/leds/card/brightness", PT.sys_class);
    resolve_glob_one(PT.sys_class, "backlight/*/actual_brightness", PT.path_bl, sizeof PT.path_bl);
    resolve_glob_one(PT.sys_class, "backlight/*/bl_power", PT.path_blp, sizeof PT.path_blp);
    snprintf(PT.path_fb, sizeof PT.path_fb, "%s/graphics/fb0/blank", PT.sys_class);
    resolve_glob_one(PT.sys_class, "lcd/*/lcd_power", PT.path_lcd, sizeof PT.path_lcd);

    if (stat(PT.sd_root, &st) == 0) {
        snprintf(PT.path_bstat, sizeof PT.path_bstat, "%s/../dev/block/%u:%u/stat",
                 PT.sys_class, major(st.st_dev), minor(st.st_dev));
    }
    ptrace_sample(now, "start");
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

static void auto_runner(void)
{
    char path[512], line[128];
    char listed[32][96];
    int nlisted = 0;
    FILE *order;
    glob_t g;
    size_t i;
    int j;
    setsid();
    signal(SIGHUP, SIG_IGN);
    signal(SIGPIPE, SIG_IGN);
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
    if (auto_pid > 0 && kill(auto_pid, 0) == 0) return;
    p = fork();
    if (p == 0) auto_runner();
    if (p > 0) { auto_pid = p; nauto++; dirty = 1; dbg("auto scripts"); }
}

/* ---- touchscreen: gestures (Linux MT protocol B, Melfas MMS100s; single-touch ABS_X/ABS_Y too) ---- */
struct finger { int active, x0, y0, x, y, move; long tdown; };
static struct {
    int fd;
    int xmin, ymin, ymax;
    int slot;
    struct finger f[MAXSLOT];
    int nactive, maxactive, seq_open;
    long t_first, t_second;
    int locked;
    int swipe_dead;
    int seq_move;
    char name[MAXDEVNAME], dev[MAXDEVNAME];
} tc = { .fd = -1, .xmin = 0, .ymin = 0, .ymax = 479, .slot = 0 };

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
    if (tc.nactive == 1) {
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

static void tap2_check(long now)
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

static void end_of_frame(long now)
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
        case ABS_X:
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

static int open_devs(const char *list, int *fds, int *count)
{
    char buf[512], *tok, *save = NULL;
    const char *forced = env_str("SEVENH_KEYS_TOUCH", "");
    int n = 0, mx = -1;
    devlist[0] = 0;
    snprintf(buf, sizeof buf, "%s", list);
    for (tok = strtok_r(buf, " ", &save); tok && n < MAXDEV; tok = strtok_r(NULL, " ", &save)) {
        int fd = open(tok, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        int touch;
        if (fd < 0) { dbg("open %s: %s", tok, strerror(errno)); continue; }
        touch = 0;
        if (tc.fd < 0) {
            touch = *forced ? !strcmp(forced, tok) : is_touch(fd);
            if (*forced) is_touch(fd);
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
        if (e->value == 1) {
            gesture("POWER", "KEY_POWER down");
            ptrace_sample(mono_ms(), "power-key");
        } else if (e->value == 0) {
            ptrace_sample(mono_ms(), "power-release");
        }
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
    struct sigaction sa;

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
        if (write(lockfd, b, (size_t)l) < 0) {}
    }
    signal(SIGCHLD, SIG_DFL);
    signal(SIGHUP, SIG_IGN);
    signal(SIGPIPE, SIG_IGN);
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_term_sig;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);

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
    run_auto();
    last_status = mono_ms();
    ptrace_init(last_status);

    while (!stop_sig) {
        fd_set rs;
        int r, woke = 0;
        long boot, mono, real;
        pid_t w;

        FD_ZERO(&rs);
        for (i = 0; i < n; i++) if (fds[i] >= 0) FD_SET(fds[i], &rs);
        if (PT.probe_fd >= 0) {
            FD_SET(PT.probe_fd, &rs);
            if (PT.probe_fd > mx) mx = PT.probe_fd;
        }
        tv.tv_sec = 1; tv.tv_usec = 0;
        r = (mx >= 0) ? select(mx + 1, &rs, NULL, NULL, &tv) : select(0, NULL, NULL, NULL, &tv);
        if (stop_sig) break;
        if (r < 0 && errno != EINTR) { dbg("select: %s", strerror(errno)); sleep(1); }

        while ((w = waitpid(-1, NULL, WNOHANG)) > 0) {
            if (w == auto_pid) auto_pid = 0;
            if (w == PT.probe_pid) ptrace_poll_monitor(mono_ms());
        }

        boot = clock_ms(CLOCK_BOOTTIME); mono = mono_ms(); real = real_ms();
        if (boot >= 0 && mono >= 0) {
            if (susp0 < 0) susp0 = boot - mono;
            else if (boot - mono - susp0 > WAKE_MS) { susp0 = boot - mono; woke = 1; }
        } else if (real0 >= 0 && real - real0 > WAKE_MS) woke = 1;
        real0 = real;
        if (woke) {
            ev_down = 0; nwake++; dirty = 1;
            dbg("wake from sleep: auto scripts again");
            run_auto();
            ptrace_sample(mono, "wake");
        }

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
        if (alive <= 0 && mono_ms() - last_try > 5000) {
            last_try = mono_ms();
            ev_down = 0;
            mx = open_devs(devs, fds, &n); alive = n; dirty = 1;
        }
        mono = mono_ms();
        ptrace_sample(mono, NULL);
        if (dirty || mono - last_status > 30000) { status_write(); last_status = mono; dirty = 0; }
    }

    if (PT.enabled) {
        ptrace_kill_probe(0);
        ptrace_sample(mono_ms(), stop_sig == SIGINT ? "watcher-int" : "watcher-term");
        ptrace_flush();
    }
    status_write();
    return 0;
}
