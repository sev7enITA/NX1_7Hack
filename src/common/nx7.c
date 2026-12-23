/* nx7.c - 7Hack common runtime. GPLv3.
 * The st message-queue protocol was reverse-engineered by the nx500_nx1_modding
 * project (focus_stack.c, Otto Kiksmaler / Georg Lukas). */
#define _GNU_SOURCE
#include "nx7.h"
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <time.h>
#include <unistd.h>

struct nx7_msg { long mtype; char mtext[NX7_ST_MSG_LEN]; };

int nx7_st(const char *cmd)
{
    const char *override = getenv("SEVENH_ST");
    if (override && *override) {
        char line[512];
        snprintf(line, sizeof line, "%s %s >/dev/null 2>&1", override, cmd);
        return system(line) == 0 ? 0 : -1;
    }

    struct nx7_msg m;
    char buf[256], *save = NULL, *tok;
    int argc = 0, q;

    memset(&m, 0, sizeof m);
    m.mtype = 1;
    /* argv[0] is always the st binary path, as the camera expects */
    if (snprintf(buf, sizeof buf, "/usr/bin/st %s", cmd) >= (int)sizeof buf) { errno = E2BIG; return -1; }
    for (tok = strtok_r(buf, " \t\n", &save); tok; tok = strtok_r(NULL, " \t\n", &save)) {
        size_t l = strlen(tok);
        if (argc >= NX7_ST_MAX_ARGS || l >= NX7_ST_ARG_LEN) { errno = E2BIG; return -1; }
        memcpy(m.mtext + 4 + argc * NX7_ST_ARG_LEN, tok, l);
        argc++;
    }
    snprintf(m.mtext, 4, "%d", argc);
    if ((q = msgget(NX7_ST_QUEUE_KEY, 0666)) < 0) return -1;
    if (msgsnd(q, &m, NX7_ST_MSG_LEN, IPC_NOWAIT) < 0) return -1;
    return 0;
}

int nx7_st_read(const char *cmd, char *out, size_t outlen)
{
    const char *override = getenv("SEVENH_ST");
    const char *bin = (override && *override) ? override : "/usr/bin/st";
    char line[384];
    size_t n = 0;
    FILE *p;
    if (snprintf(line, sizeof line, "exec busybox timeout -s KILL 2 \"%s\" %s 2>/dev/null",
                 bin, cmd) >= (int)sizeof line) return -1;
    if (!(p = popen(line, "r"))) return -1;
    if (out && outlen) {
        size_t i;
        n = fread(out, 1, outlen - 1, p);
        /* st output starts with a stray byte (often NUL, see upstream focus_stack.c
         * "fix st output"): neutralise embedded NULs so string parsing works. */
        for (i = 0; i < n; i++) if (out[i] == '\0') out[i] = ' ';
        out[n] = 0;
    }
    return pclose(p) != 0 ? -1 : (int)n;
}

int nx7_model(char *model, size_t mlen, char *fw, size_t flen)
{
    /* version.info: first line "NX1" style model, second line firmware version */
    FILE *f = fopen("/etc/version.info", "r");
    char a[64] = "", b[64] = "";
    if (!f) return -1;
    if (fscanf(f, "%63s %63s", b, a) < 1) { fclose(f); return -1; }
    fclose(f);
    if (fw) snprintf(fw, flen, "%s", b);
    if (model) snprintf(model, mlen, "%s", a[0] ? a : "unknown");
    return 0;
}

int nx7_focus_pos(void)
{
    char out[256];
    char *p;
    if (nx7_st_read("cap iq af pos", out, sizeof out) < 0) return -1;
    if (!(p = strstr(out, "fcs_pos"))) return -1;
    while (*p && (*p < '0' || *p > '9') && *p != '-') p++;
    if (!*p) return -1;
    return atoi(p);
}

int nx7_focus_move(int steps, int speed)
{
    char cmd[64];
    if (speed < 1) speed = 1;
    if (speed > 255) speed = 255;
    snprintf(cmd, sizeof cmd, "cap iq af mv 255 %d %d", steps, speed);
    return nx7_st(cmd);
}

void nx7_msleep(unsigned ms)
{
    struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };
    while (nanosleep(&ts, &ts) && errno == EINTR) ;
}

void nx7_log(const char *fmt, ...)
{
    va_list ap;
    FILE *f = fopen("/tmp/7hack.log", "a");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    if (f) {
        va_start(ap, fmt);
        vfprintf(f, fmt, ap);
        va_end(ap);
        fclose(f);
    }
}
