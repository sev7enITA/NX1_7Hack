/*
 * 7h-touch-session - Supervise one rear-LCD 7Hack EFL window (7h-menu or 7h-viewer).
 *
 * On Samsung NX1 (Linux 3.5, drivers/input/touchscreen/mms100s_ts.c), resume assigns
 * /sys/bus/i2c/drivers/mms_ts/2-0048/mask = 1, causing mms_report_input_data() to drop
 * ordinary contacts before slot/position/input_sync reports reach evdev.
 *
 * This helper waits for the child window to publish its PID and touch telemetry,
 * verifies rear-LCD output, requests mask=0 once while powered, and restores mask=1
 * on exit only if it changed it, the panel was not natively remasked, and no replacement
 * 7Hack touch window has already taken ownership.
 */
#define _GNU_SOURCE
#ifndef NX7_VERSION
#define NX7_VERSION "1.6.1"
#endif
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define PANEL        "/sys/bus/i2c/drivers/mms_ts/2-0048/"
#define MASK         PANEL "mask"
#define POWER        PANEL "vddcntl"
#define IRQ          "/proc/interrupts"
#define MENU_PID     "/tmp/7h-menu.pid"
#define MENU_TOUCH   "/tmp/7h-menu.touch"
#define VIEW_PID     "/tmp/7h-viewer.pid"
#define VIEW_TOUCH   "/tmp/7h-viewer.touch"
#define LOCK         "/tmp/7h-touch-s3.lock"
#define DEFAULT_LOG  "/mnt/mmc/7hack/logs/touch-s3.log"

#ifdef FIXTURE
/* Targets are redirected only in the separately compiled test executable. */
static const char *path(const char *s)
{
    static char buf[512];
    const char *root = getenv("FIXTURE_ROOT");
    snprintf(buf, sizeof buf, "%s%s", root ? root : "", s);
    return buf;
}
#else
#define path(s) (s)
#endif

static volatile sig_atomic_t child;
static volatile sig_atomic_t stopping;

static void stop(int sig)
{
    stopping = sig;
    if (child > 0) kill(child, sig);
}

static int read_line(const char *name, char *line, size_t size)
{
    FILE *f = fopen(path(name), "r");
    if (!f) return 0;
    int ok = fgets(line, (int)size, f) != NULL;
    fclose(f);
    if (ok) line[strcspn(line, "\r\n")] = 0;
    return ok;
}

static int bit(const char *name)
{
    char text[16];
    if (!read_line(name, text, sizeof text)) return -1;
    if (strcmp(text, "1") == 0) return 1;
    if (strcmp(text, "0") == 0) return 0;
    return -1;
}

static int write_mask(char value)
{
    int fd = open(path(MASK), O_WRONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    char data[2] = {value, '\n'};
    ssize_t n;
    do n = write(fd, data, sizeof data); while (n < 0 && errno == EINTR);
    close(fd);
    return n == (ssize_t)sizeof data;
}

static long long irq_count(void)
{
    FILE *f = fopen(path(IRQ), "r");
    char line[1024];
    long long total = -1;
    if (!f) return total;
    while (fgets(line, sizeof line, f)) {
        char *label = strstr(line, "mms_ts");
        char *p = strchr(line, ':');
        if (!p || !label || label <= p || !isspace((unsigned char)label[-1]) ||
            (label[6] && !isspace((unsigned char)label[6]))) continue;
        p++;
        for (;;) {
            while (isspace((unsigned char)*p)) p++;
            if (!isdigit((unsigned char)*p)) break;
            if (total < 0) total = 0;
            total += strtoll(p, &p, 10);
        }
        break;
    }
    fclose(f);
    return total;
}

static int window_counts(const char *counts_file, pid_t pid, char *out, size_t size)
{
    long owner;
    return read_line(counts_file, out, size) &&
           sscanf(out, "pid=%ld", &owner) == 1 && owner == (long)pid;
}

static const char *log_target(char *buf, size_t sz)
{
#ifndef FIXTURE
    const char *sd = getenv("SEVENH_SD");
    if (sd && *sd) {
        snprintf(buf, sz, "%s/7hack", sd);
        mkdir(buf, 0755);
        snprintf(buf, sz, "%s/7hack/logs", sd);
        mkdir(buf, 0755);
        snprintf(buf, sz, "%s/7hack/logs/touch-s3.log", sd);
        return buf;
    }
#else
    (void)buf;
    (void)sz;
#endif
    return path(DEFAULT_LOG);
}

static void record(const char *counts_file, const char *phase, pid_t pid,
                   int mask, int power, long long irq)
{
    char counts[256], up[80], lpath[320];
    if (!window_counts(counts_file, pid, counts, sizeof counts))
        strcpy(counts, "unavailable");
    if (!read_line("/proc/uptime", up, sizeof up))
        strcpy(up, "?");
    up[strcspn(up, " ")] = 0;
    FILE *f = fopen(log_target(lpath, sizeof lpath), "a");
    if (!f) f = stderr;
    fprintf(f, "build=%s time=%ld uptime=%s phase=%s menu=%ld mask=%d vdd=%d irq=%lld touch=[%s]\n",
            NX7_VERSION, (long)time(NULL), up, phase, (long)pid, mask, power, irq, counts);
    if (f != stderr) fclose(f);
}

/* Recheck LCD right before changing mask, guarding against eye-sensor switches during EFL startup. */
static int still_on_lcd(void)
{
    pid_t probe = fork();
    if (probe == 0) {
        execl(path("/bin/sh"), "sh", "-c",
              ". \"${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh\" && monitor_sure_lcd",
              (char *)NULL);
        _exit(127);
    }
    if (probe < 0) return 0;
    int status;
    pid_t ret;
    do ret = waitpid(probe, &status, 0); while (ret < 0 && errno == EINTR);
    return ret == probe && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

/* True if another live 7Hack touch window has already claimed a PID file. */
static int active_replacement_window(pid_t self)
{
    const char *const files[2] = {MENU_PID, VIEW_PID};
    char id[32];
    for (int i = 0; i < 2; i++) {
        if (!read_line(files[i], id, sizeof id)) continue;
        long other = atol(id);
        if (other > 1 && other != (long)self &&
            (kill((pid_t)other, 0) == 0 || errno == EPERM)) {
            return 1;
        }
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        printf("7h-touch-session %s\n", NX7_VERSION);
        return 0;
    }
    if (argc < 2) return 2;

    const int is_viewer = strstr(argv[1], "7h-viewer") != NULL;
    const char *pidfile = is_viewer ? VIEW_PID : MENU_PID;
    const char *counts_file = is_viewer ? VIEW_TOUCH : MENU_TOUCH;

    struct sigaction action = {.sa_handler = stop};
    sigemptyset(&action.sa_mask);
    const int signals[] = {SIGTERM, SIGINT, SIGHUP};
    sigset_t blocked, previous;
    sigemptyset(&blocked);
    for (unsigned i = 0; i < sizeof signals / sizeof signals[0]; i++)
        sigaddset(&blocked, signals[i]);
    sigprocmask(SIG_BLOCK, &blocked, &previous);

    pid_t pid = fork();
    if (pid == 0) {
        sigprocmask(SIG_SETMASK, &previous, NULL);
        execv(argv[1], argv + 1);
        _exit(127);
    }
    if (pid < 0) return 1;
    child = pid;
    for (unsigned i = 0; i < sizeof signals / sizeof signals[0]; i++)
        sigaction(signals[i], &action, NULL);
    sigprocmask(SIG_SETMASK, &previous, NULL);

    int status = 0, lock = -1, changed = 0, finished = 0, ready = 0;
    char id[32], counts[256];
    for (int i = 0; i < 100 && !stopping; i++) {
        pid_t ret = waitpid(pid, &status, WNOHANG);
        if (ret == pid) { finished = 1; break; }
        if (read_line(pidfile, id, sizeof id) && atol(id) == (long)pid &&
            window_counts(counts_file, pid, counts, sizeof counts)) {
            ready = 1;
            break;
        }
        usleep(50000);
    }

    if (ready && !stopping) {
        lock = open(path(LOCK), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
        int owned = 0;
        if (lock >= 0) {
            for (int tries = 0; tries < 8 && !stopping; tries++) {
                if (flock(lock, LOCK_EX | LOCK_NB) == 0) { owned = 1; break; }
                usleep(25000);
            }
        }
        int before = bit(MASK), vdd = bit(POWER);
        record(counts_file, "ready", pid, before, vdd, irq_count());
        int pending = owned && before == 1 && vdd == 1 && !stopping;
        int lcd = pending && still_on_lcd();
        if (lcd && !stopping && bit(POWER) == 1 &&
            read_line(pidfile, id, sizeof id) && atol(id) == (long)pid && bit(MASK) == 1) {
            changed = write_mask('0');
            int now = bit(MASK);
            record(counts_file, changed && now == 0 ? "unmasked" : "unmask-failed",
                   pid, now, vdd, irq_count());
        } else {
            const char *why = !owned ? "lock-busy" : (pending && !lcd ? "lcd-unconfirmed" : "observe");
            record(counts_file, why, pid, before, vdd, irq_count());
        }
    }

    if (!finished) {
        pid_t ret;
        do ret = waitpid(pid, &status, 0); while (ret < 0 && errno == EINTR);
        finished = ret == pid;
    }
    child = 0;
    int before = bit(MASK);
    if (changed && before == 0) {
        if (active_replacement_window(pid)) {
            record(counts_file, "handoff", pid, before, bit(POWER), irq_count());
        } else {
            int ok = write_mask('1');
            int now = bit(MASK);
            record(counts_file, ok && now == 1 ? "restored" : "restore-failed",
                   pid, now, bit(POWER), irq_count());
        }
    } else {
        record(counts_file, ready ? "closed" : "no-ready-window",
               pid, before, bit(POWER), irq_count());
    }
    if (lock >= 0) close(lock);
    if (!finished) return 1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}
