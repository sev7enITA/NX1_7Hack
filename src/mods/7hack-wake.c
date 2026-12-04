/*
 * 7hack-wake - the single 7Hack start-up hook (docs/08-install-mode.md, hook H2).
 *
 * Started by the udev rule /etc/udev/rules.d/99-7hack.rules when the SD card appears (the NX1 restores a
 * factory hibernation image, so systemd units added later never start). Stays resident (sleeps in poll())
 * and runs the installed 7Hack payload every time the SD card gets mounted.
 *
 *   - single instance (flock on /tmp/7hack-wake.lock)
 *   - kill switch: if <sd>/7hack-off exists, nothing is started (recovery without a computer)
 *   - runs "/bin/sh <init> wake" detached; children are reaped automatically
 *
 * Idea credit: nx-on-wake (Vasile Dumitrescu, GPLv3) for the mount-watching approach.
 * This is an independent implementation. Paths can be overridden for tests:
 *   SEVENH_MOUNTS (default /proc/mounts), SEVENH_SD (/opt/storage/sdcard), SEVENH_INIT (/opt/usr/7hack/init),
 *   SEVENH_LOG (/tmp/7hack-wake.log), SEVENH_LOCK (/tmp/7hack-wake.lock)
 *
 * Usage: 7hack-wake            daemon
 *        7hack-wake --once     check once in the foreground (tests), exit 0 if init was started
 *        7hack-wake --version
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#ifndef NX7_VERSION
#define NX7_VERSION "dev"
#endif

static const char *env_or(const char *name, const char *def) {
    const char *v = getenv(name);
    return (v && *v) ? v : def;
}

static void wlog(const char *fmt, ...) {
    FILE *f = fopen(env_or("SEVENH_LOG", "/tmp/7hack-wake.log"), "a");
    if (!f) return;
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    fprintf(f, "[%ld.%02ld] ", (long)ts.tv_sec, ts.tv_nsec / 10000000);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

/* 1 if <sd> is a mount point in the mounts file */
static int sd_mounted(const char *mounts, const char *sd) {
    FILE *f = fopen(mounts, "r");
    if (!f) return 0;
    char line[512], src[256], dst[256];
    int found = 0;
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "%255s %255s", src, dst) == 2 && strcmp(dst, sd) == 0) { found = 1; break; }
    }
    fclose(f);
    return found;
}

static int exists(const char *p) { struct stat st; return stat(p, &st) == 0; }

/* returns 1 if the payload was started */
static int on_sd_mounted(void) {
    const char *sd = env_or("SEVENH_SD", "/opt/storage/sdcard");
    const char *init = env_or("SEVENH_INIT", "/opt/usr/7hack/init");
    char kill_switch[512];
    snprintf(kill_switch, sizeof kill_switch, "%s/7hack-off", sd);
    if (exists(kill_switch)) { wlog("SD mounted: kill switch %s present, nothing started", kill_switch); return 0; }
    if (!exists(init)) { wlog("SD mounted: %s missing, nothing started", init); return 0; }
    pid_t pid = fork();
    if (pid < 0) { wlog("fork failed: %s", strerror(errno)); return 0; }
    if (pid == 0) {
        setsid();
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) { dup2(devnull, 0); dup2(devnull, 1); dup2(devnull, 2); if (devnull > 2) close(devnull); }
        execl("/bin/sh", "sh", init, "wake", (char *)NULL);
        _exit(127);
    }
    wlog("SD mounted: started %s (pid %d)", init, (int)pid);
    return 1;
}

int main(int argc, char **argv) {
    const char *mounts = env_or("SEVENH_MOUNTS", "/proc/mounts");
    const char *sd = env_or("SEVENH_SD", "/opt/storage/sdcard");

    if (argc > 1 && strcmp(argv[1], "--version") == 0) { printf("7hack-wake %s\n", NX7_VERSION); return 0; }
    if (argc > 1 && strcmp(argv[1], "--once") == 0) {
        signal(SIGCHLD, SIG_DFL);
        return sd_mounted(mounts, sd) && on_sd_mounted() ? 0 : 1;
    }

    int lock = open(env_or("SEVENH_LOCK", "/tmp/7hack-wake.lock"), O_CREAT | O_RDWR, 0644);
    if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB) != 0) return 0;   /* already running */
    if (daemon(0, 0) != 0) return 1;
    signal(SIGCHLD, SIG_IGN);                                          /* auto-reap the payload */
    /* leave udevd's cgroup (best effort): a process left in a service cgroup can be killed with it */
    FILE *cg = fopen(env_or("SEVENH_CGROUP", "/sys/fs/cgroup/systemd/tasks"), "w");
    if (cg) { fprintf(cg, "%d\n", (int)getpid()); fclose(cg); }
    wlog("7hack-wake %s started", NX7_VERSION);

    /* One fd kept open: /proc/mounts reports POLLERR|POLLPRI once per mount-table change (poll itself
     * acknowledges the event). We also re-check every minute in case an event is missed. */
    int fd = open(mounts, O_RDONLY);
    int was = 0;
    for (;;) {
        int now = sd_mounted(mounts, sd);
        if (now && !was) on_sd_mounted();
        if (!now && was) wlog("SD unmounted");
        was = now;
        if (fd < 0) { sleep(5); fd = open(mounts, O_RDONLY); continue; }
        struct pollfd pfd = { .fd = fd, .events = POLLERR | POLLPRI, .revents = 0 };
        int r = poll(&pfd, 1, 60000);
        if (r < 0 && errno != EINTR) sleep(5);
    }
    return 0;
}
