/* 7h-ctl - 7Hack command-line control tool for the NX1.
 *   7h-ctl version
 *   7h-ctl st "app nx capture single"     send raw st command via msg queue
 *   7h-ctl shoot [n] [interval_ms]        n frames (intervalometer base)
 *   7h-ctl focus pos | focus move <steps> [speed]
 *   7h-ctl bracket-focus <shots> <step> [settle_ms]
 *   7h-ctl rack-ease <target_pos> [duration_ms] [steps]
 *   7h-ctl bracket-ab <posA> <posB> <shots> [settle_ms]
 *   7h-ctl wait-shutter [timeout_s] [cycle]   wait for physical S2 (MENU/PB cancels)
 */
#include "nx7.h"
#include <sys/file.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int is_fast_test(void)
{
    const char *v = getenv("SEVENH_FAST_TEST");
    return v && *v && strcmp(v, "0") != 0;
}

static int parse_afmode(unsigned int *afmode_out, int *has_afmode)
{
    char afout[256], *lp, *rp;
    *afmode_out = 0;
    *has_afmode = 0;
    if (nx7_st_read("cap capdtm getusr AFMODE", afout, sizeof afout) <= 0) return -1;
    /* Real NX1 output: "\0UserData is AFMODE_SINGLE (0x70000)" or mock "(458752)" */
    lp = strchr(afout, '(');
    if (lp) {
        lp++;
        rp = strchr(lp, ')');
        if (rp) *rp = '\0';
        if (*lp) {
            *afmode_out = (unsigned int)strtoul(lp, NULL, 0);
            *has_afmode = 1;
            return 0;
        }
    }
    {
        char *p;
        for (p = afout + strlen(afout); p > afout && !(p[-1] >= '0' && p[-1] <= '9'); p--) ;
        while (p > afout && ((p[-1] >= '0' && p[-1] <= '9') || p[-1] == 'x' || p[-1] == 'X' ||
                             (p[-1] >= 'a' && p[-1] <= 'f') || (p[-1] >= 'A' && p[-1] <= 'F'))) p--;
        if (*p) {
            *afmode_out = (unsigned int)strtoul(p, NULL, 0);
            *has_afmode = 1;
            return 0;
        }
    }
    return -1;
}

static void restore_afmode(unsigned int afmode)
{
    char cmd[64];
    unsigned int sub = afmode & 0xFU;
    if (sub == 0U) nx7_st("app nx capture af-mode single");
    else if (sub == 1U) nx7_st("app nx capture af-mode caf");
    else if (sub == 4U) nx7_st("app nx capture af-mode auto");
    else if (sub == 3U) nx7_st("app nx capture af-mode manual");
    snprintf(cmd, sizeof cmd, "cap capdtm setusr AFMODE 0x%x", afmode);
    nx7_st(cmd);
}

static long mono_ms_now(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t) < 0) return 0;
    return (long)(t.tv_sec * 1000L + t.tv_nsec / 1000000L);
}

static int cmd_wait_shutter(int timeout_s, int fast, int cycle)
{
    const char *env_devs = getenv("SEVENH_KEYS_DEVS");
    const char *devs = (env_devs && *env_devs) ? env_devs : "/dev/event0 /dev/event1";
    char buf[256], *tok, *save = NULL;
    int fds[4], nfds = 0, i;
    long start_ms, guard_ms;
    int pressed = 0;

    if (timeout_s < 1) timeout_s = 1;
    if (timeout_s > 300) timeout_s = 300;

    snprintf(buf, sizeof buf, "%s", devs);
    for (tok = strtok_r(buf, " ", &save); tok && nfds < 4; tok = strtok_r(NULL, " ", &save)) {
        int fd = open(tok, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd >= 0) fds[nfds++] = fd;
    }
    if (nfds == 0) {
        printf("shutter_no_evdev\n");
        return 3;
    }

    /* Drain any stale pre-existing events on real evdev nodes; keep regular test files intact. */
    if (!fast) {
        struct input_event drain;
        for (i = 0; i < nfds; i++) {
            while (read(fds[i], &drain, sizeof drain) == (ssize_t)sizeof drain) ;
        }
    }

    start_ms = mono_ms_now();
    guard_ms = fast ? 0L : 200L;

    for (;;) {
        long elapsed = mono_ms_now() - start_ms;
        if (elapsed >= (long)timeout_s * 1000L) break;

        for (i = 0; i < nfds; i++) {
            struct input_event ev;
            while (read(fds[i], &ev, sizeof ev) == (ssize_t)sizeof ev) {
                if (elapsed < guard_ms) continue;
                if (ev.type == EV_KEY && ev.code == 126 && pressed && ev.value == 0) {
                    for (i = 0; i < nfds; i++) close(fds[i]);
                    printf("shutter_released\n");
                    return 0;
                }
                if (ev.type == EV_KEY && ev.value == 1) {
                    if (ev.code == 126) { /* NXKEY_S2 full shutter press */
                        if (cycle) { pressed = 1; continue; }
                        for (i = 0; i < nfds; i++) close(fds[i]);
                        printf("shutter_pressed\n");
                        return 0;
                    }
                    if (ev.code == 127 || ev.code == 183 || ev.code == 83 || ev.code == 1) {
                        /* MENU, PB, DEL, ESC */
                        for (i = 0; i < nfds; i++) close(fds[i]);
                        printf("shutter_cancelled\n");
                        return 2;
                    }
                    /* 125 (NXKEY_S1 half-press): ignore so user focuses freely */
                }
            }
        }
        nx7_msleep(20U);
    }

    for (i = 0; i < nfds; i++) close(fds[i]);
    printf("shutter_timeout\n");
    return 4;
}

static int usage(void)
{
    fprintf(stderr, "7h-ctl %s\nusage: 7h-ctl version|st <cmd>|shoot [n] [ms]|"
                    "focus pos|focus move <steps> [speed]|bracket-focus <shots> <step> [settle_ms]|"
                    "rack-ease <target_pos> [duration_ms] [steps]|bracket-ab <posA> <posB> <shots> [settle_ms]|"
                    "wait-shutter [timeout_s]\n",
            NX7_VERSION);
    return 2;
}

int main(int argc, char **argv)
{
    int fast = is_fast_test();
    if (argc < 2) return usage();
    if (!strcmp(argv[1], "job-lock") && argc == 2) {
        /* FD 9 is inherited from the job shell. The lock remains held by that
         * open file description until the shell closes it. */
        return flock(9, LOCK_EX | LOCK_NB) == 0 ? 0 : 1;
    }
    if (!strcmp(argv[1], "version")) {
        char m[32], fw[32];
        if (nx7_model(m, sizeof m, fw, sizeof fw)) { m[0] = fw[0] = 0; }
        printf("7Hack %s on %s fw %s\n", NX7_VERSION, m[0] ? m : "?", fw[0] ? fw : "?");
        return 0;
    }
    if (!strcmp(argv[1], "st") && argc == 3)
        return nx7_st(argv[2]) ? (perror("st"), 1) : 0;
    if (!strcmp(argv[1], "shoot")) {
        int n = argc > 2 ? atoi(argv[2]) : 1, ms = argc > 3 ? atoi(argv[3]) : 1000, i;
        for (i = 0; i < n; i++) {
            if (nx7_st("app nx capture single")) { perror("capture"); return 1; }
            nx7_log("[7h-ctl] frame %d/%d\n", i + 1, n);
            if (i + 1 < n && !fast) nx7_msleep((unsigned)ms);
        }
        return 0;
    }
    if (!strcmp(argv[1], "focus") && argc >= 3) {
        if (!strcmp(argv[2], "pos")) { printf("%d\n", nx7_focus_pos()); return 0; }
        if (!strcmp(argv[2], "move") && argc >= 4)
            return nx7_focus_move(atoi(argv[3]), argc > 4 ? atoi(argv[4]) : 50) ? 1 : 0;
    }
    if (!strcmp(argv[1], "bracket-focus") && argc >= 4) {
        int shots = atoi(argv[2]), step = atoi(argv[3]), settle = argc > 4 ? atoi(argv[4]) : 400, i;
        unsigned int afmode = 0;
        int has_afmode = 0;
        if (shots < 1 || shots > 999) return usage();
        parse_afmode(&afmode, &has_afmode);
        nx7_log("[bracket-focus] saved AFMODE=0x%x (valid=%d)\n", afmode, has_afmode);
        nx7_st("app nx capture af-mode manual");
        nx7_st("cap capdtm setusr AFMODE 0x70003");
        for (i = 0; i < shots; i++) {
            nx7_st("app nx capture single");
            nx7_log("[bracket-focus] shot %d/%d at pos %d\n", i + 1, shots, nx7_focus_pos());
            nx7_msleep(fast ? 1U : 1500U);
            if (i + 1 < shots) { nx7_focus_move(step, 30); nx7_msleep(fast ? 1U : (unsigned)settle); }
        }
        if (has_afmode) {
            restore_afmode(afmode);
        } else {
            fprintf(stderr, "AF mode could not be read: set AF back on the camera\n");
            return 2;
        }
        return 0;
    }
    if (!strcmp(argv[1], "rack-ease") && argc >= 3) {
        int target = atoi(argv[2]);
        int duration_ms = (argc > 3) ? atoi(argv[3]) : 2500;
        int steps = (argc > 4) ? atoi(argv[4]) : 16;
        int pos0 = nx7_focus_pos(), cur, k;
        if (pos0 < 0) {
            fprintf(stderr, "7h-ctl rack-ease: focus position unreadable\n");
            return 1;
        }
        if (steps < 4) steps = 4;
        if (steps > 40) steps = 40;
        if (duration_ms < 100) duration_ms = 100;
        if (duration_ms > 30000) duration_ms = 30000;
        cur = pos0;
        for (k = 1; k <= steps; k++) {
            double t = (double)k / (double)steps;
            double u = t * t * (3.0 - 2.0 * t);
            double vel = 6.0 * t * (1.0 - t); /* peak 1.5 at midpoint */
            int tk = pos0 + (int)lround((double)(target - pos0) * u);
            int delta = tk - cur;
            int spd = 8 + (int)lround((vel / 1.5) * 140.0);
            if (spd < 8) spd = 8;
            if (spd > 180) spd = 180;
            if (delta != 0) {
                nx7_focus_move(delta, spd);
                cur += delta;
            }
            if (k < steps && !fast) nx7_msleep((unsigned)(duration_ms / steps));
        }
        printf("rack_ease_ok from=%d to=%d steps=%d duration_ms=%d\n", pos0, target, steps, duration_ms);
        return 0;
    }
    if (!strcmp(argv[1], "bracket-ab") && argc >= 5) {
        int posA = atoi(argv[2]), posB = atoi(argv[3]), shots = atoi(argv[4]);
        int settle = (argc > 5) ? atoi(argv[5]) : 400;
        unsigned int afmode = 0;
        int has_afmode = 0, cur, i;
        if (shots < 2 || shots > 60) return usage();
        parse_afmode(&afmode, &has_afmode);
        nx7_st("app nx capture af-mode manual");
        nx7_st("cap capdtm setusr AFMODE 0x70003");
        cur = nx7_focus_pos();
        if (cur >= 0 && cur != posA) {
            nx7_focus_move(posA - cur, 120);
            nx7_msleep(fast ? 1U : 250U);
        }
        cur = posA;
        for (i = 0; i < shots; i++) {
            int next_pos = posA + (int)lround((double)(posB - posA) * (double)i / (double)(shots - 1));
            int delta = next_pos - cur;
            if (delta != 0) {
                nx7_focus_move(delta, 40);
                cur += delta;
                nx7_msleep(fast ? 1U : (unsigned)settle);
            }
            nx7_st("app nx capture single");
            nx7_log("[bracket-ab] shot %d/%d at target=%d\n", i + 1, shots, cur);
            nx7_msleep(fast ? 1U : 1500U);
        }
        if (has_afmode) {
            restore_afmode(afmode);
        } else {
            fprintf(stderr, "AF mode could not be read: set AF back on the camera\n");
            return 2;
        }
        printf("bracket_ab_ok posA=%d posB=%d shots=%d\n", posA, posB, shots);
        return 0;
    }
    if (!strcmp(argv[1], "wait-shutter")) {
        int tout = (argc > 2) ? atoi(argv[2]) : 30;
        if (tout <= 0) tout = 30;
        return cmd_wait_shutter(tout, fast, argc > 3 && !strcmp(argv[3], "cycle"));
    }
    return usage();
}
