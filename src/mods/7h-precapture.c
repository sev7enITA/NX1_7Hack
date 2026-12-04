/*
 * 7h-precapture - Rolling Live-View Pre-Capture Ring Buffer Prototype (7Hack v1.0.0)
 * Continuously samples 720x480 LV frames into an N-slot ring buffer in RAM (/tmp/7h-ring).
 * When triggered (SIGUSR1, flag file /tmp/7h-precap.trig, or --oneshot-flush for scripted runs),
 * flushes the pre-trigger frames in chronological order to <out_dir>/PRECAP_000.jpg ..
 *
 * Usage:
 *   7h-precapture <ring_dir=/tmp/7h-ring> <out_dir=/opt/storage/sdcard/DCIM/7H_PRECAP> [slots=10] [quality=78] [oneshot_frames=0]
 */
#define _GNU_SOURCE
#include "nx7.h"
#include "nx7_lv.h"
#include <dirent.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int next_prcp_index(const char *dir)
{
    DIR *d = opendir(dir);
    int mx = 0;
    struct dirent *de;
    if (!d) return 1;
    while ((de = readdir(d)) != NULL) {
        if (!strncmp(de->d_name, "PRCP", 4) && strlen(de->d_name) == 12) {
            int n = atoi(de->d_name + 4);
            if (n > mx) mx = n;
        }
    }
    closedir(d);
    return mx + 1;
}

static volatile sig_atomic_t g_trig = 0, g_stop = 0;
static void on_usr1(int s) { (void)s; g_trig = 1; }
static void on_term(int s) { (void)s; g_stop = 1; }

static int copy_file(const char *src, const char *dst)
{
    FILE *fi = fopen(src, "rb");
    FILE *fo = fopen(dst, "wb");
    uint8_t buf[16384];
    size_t n;
    if (!fi || !fo) { if (fi) fclose(fi); if (fo) fclose(fo); return -1; }
    while ((n = fread(buf, 1, sizeof buf, fi)) > 0) fwrite(buf, 1, n, fo);
    fclose(fi);
    fclose(fo);
    return 0;
}

static void mkdir_p(const char *p)
{
    char tmp[256], *s;
    snprintf(tmp, sizeof tmp, "%s", p);
    for (s = tmp + 1; *s; s++) {
        if (*s == '/') { *s = 0; mkdir(tmp, 0755); *s = '/'; }
    }
    mkdir(tmp, 0755);
}

int main(int argc, char **argv)
{
    const char *ring_dir = (argc > 1) ? argv[1] : "/tmp/7h-ring";
    const char *out_dir  = (argc > 2) ? argv[2] : "/opt/storage/sdcard/DCIM/1017HACK";
    int slots = (argc > 3) ? atoi(argv[3]) : 10;
    int qual  = (argc > 4) ? atoi(argv[4]) : 78;
    int oneshot_frames = (argc > 5) ? atoi(argv[5]) : 0;

    if (slots < 2) slots = 2;
    if (slots > 30) slots = 30;
    mkdir_p(ring_dir);
    mkdir_p(out_dir);

    signal(SIGUSR1, on_usr1);
    signal(SIGTERM, on_term);
    signal(SIGINT,  on_term);

    int head = 0, filled = 0, fidx = 0;
    const char *trig_file = "/tmp/7h-precap.trig";

    while (!g_stop) {
        nx7_lv_frame_t f;
        if (nx7_lv_grab(&f, 0, fidx) < 0) break;
        char slot_path[300];
        snprintf(slot_path, sizeof slot_path, "%s/slot_%02d.jpg", ring_dir, head);
        if (nx7_jpeg_write_lv_file(slot_path, &f, qual) == 0) {
            head = (head + 1) % slots;
            if (filled < slots) filled++;
        }
        nx7_lv_free(&f);
        fidx++;

        int want_flush = g_trig || (access(trig_file, F_OK) == 0);
        if (oneshot_frames > 0 && fidx >= oneshot_frames) want_flush = 1;

        if (want_flush) {
            g_trig = 0;
            remove(trig_file);
            int start = (filled < slots) ? 0 : head;
            int flushed = 0, k;
            int seq = next_prcp_index(out_dir);
            for (k = 0; k < filled; k++) {
                int sidx = (start + k) % slots;
                char sp[300], dp[300];
                snprintf(sp, sizeof sp, "%s/slot_%02d.jpg", ring_dir, sidx);
                snprintf(dp, sizeof dp, "%s/PRCP%04d.JPG", out_dir, seq + k);
                if (copy_file(sp, dp) == 0) flushed++;
            }
            printf("precapture_flushed frames=%d out=%s\n", flushed, out_dir);
            fflush(stdout);
            if (oneshot_frames > 0) break;
        }
        if (!getenv("SEVENH_LV_FILE")) nx7_msleep(90);
    }
    return 0;
}
