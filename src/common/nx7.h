/* nx7.h - 7Hack common runtime for the Samsung NX1 (Tizen / DRIMe V userland) */
#ifndef NX7_H
#define NX7_H
#include <stddef.h>

#ifndef NX7_VERSION
#define NX7_VERSION "dev"
#endif

#define NX7_ST_QUEUE_KEY 0x8828   /* SysV msg queue served by di-camera-app ("st" bridge) */
#define NX7_ST_MSG_LEN   208      /* 4-byte argc + up to 10 args x 20 bytes */
#define NX7_ST_MAX_ARGS  10
#define NX7_ST_ARG_LEN   20

/* Send an "st" command (e.g. "app nx capture single") without forking /usr/bin/st.
 * Returns 0 on success, -1 on error (errno set). Each word must be < 20 chars. */
int  nx7_st(const char *cmd);

/* Fallback: run the st binary and capture its stdout (for commands that print). */
int  nx7_st_read(const char *cmd, char *out, size_t outlen);

/* Camera model ("NX1"/"NX500") and firmware version from /etc/version.info. */
int  nx7_model(char *model, size_t mlen, char *fw, size_t flen);

/* Lens focus helpers (st cap iq af ...). */
int  nx7_focus_pos(void);                      /* returns position or -1 */
int  nx7_focus_move(int steps, int speed);     /* relative move, speed 1..255 */

/* Small helpers */
void nx7_msleep(unsigned ms);
void nx7_log(const char *fmt, ...);            /* -> /tmp/7hack.log + stderr */
#endif
