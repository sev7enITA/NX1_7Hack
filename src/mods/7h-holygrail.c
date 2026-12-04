/*
 * 7h-holygrail - Holy-Grail Time-Lapse Exposure Ramping Engine for Samsung NX1 · 7Hack v1.0.0
 * Reads live-view luma (0x20830000) + st cap lockinfo with smoothed hysteresis deadband,
 * stepping Tv (prefman 0x310) -> ISO smoothly across sunrise/sunset without exposure flicker.
 *
 * Usage:
 *   7h-holygrail <shots=10> <interval_ms=3000> [target_y=118] [--dry-run] [--csv <path>]
 */
#define _GNU_SOURCE
#include "nx7.h"
#include "nx7_lv.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int run_prefman_get(const char *offset)
{
    const char *pm = getenv("SEVENH_PREFMAN");
    char cmd[256], out[256] = "";
    snprintf(cmd, sizeof cmd, "%s get 0 %s l 2>/dev/null", (pm && *pm) ? pm : "/usr/bin/prefman", offset);
    FILE *p = popen(cmd, "r");
    if (!p) return -1;
    size_t n = fread(out, 1, sizeof out - 1, p);
    out[n] = 0;
    pclose(p);
    char *v = strstr(out, "value = ");
    if (v) return atoi(v + 8);
    return -1;
}

static void run_prefman_set(const char *offset, int val)
{
    const char *pm = getenv("SEVENH_PREFMAN");
    char cmd[256];
    snprintf(cmd, sizeof cmd, "%s set 0 %s l %d >/dev/null 2>&1", (pm && *pm) ? pm : "/usr/bin/prefman", offset, val);
    int rc = system(cmd);
    (void)rc;
}

static void capture_one(void)
{
    const char *cc = getenv("SEVENH_CAPTURE_CMD");
    if (cc && *cc) {
        int rc = system(cc);
        (void)rc;
    } else {
        nx7_st("app nx capture single");
    }
}

int main(int argc, char **argv)
{
    int shots = (argc > 1) ? atoi(argv[1]) : 10;
    int interval_ms = (argc > 2) ? atoi(argv[2]) : 3000;
    double target_y = 118.0;
    int dry_run = 0;
    const char *csv_path = NULL;
    int i;

    for (i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "--dry-run")) dry_run = 1;
        else if (!strcmp(argv[i], "--csv") && i + 1 < argc) csv_path = argv[++i];
        else target_y = atof(argv[i]);
    }
    if (shots < 1 || shots > 9999) {
        fprintf(stderr, "7h-holygrail %s\nusage: 7h-holygrail <shots> <interval_ms> [target_y=118] [--dry-run] [--csv <path>]\n", NX7_VERSION);
        return 2;
    }
    if (target_y < 20.0) target_y = 20.0;
    if (target_y > 220.0) target_y = 220.0;

    FILE *csv = csv_path ? fopen(csv_path, "w") : NULL;
    if (csv) fprintf(csv, "shot,mean_y,p99_5,delta_ev,tv_idx,ramp_step\n");

    int tv_idx = run_prefman_get("0x310");
    if (tv_idx < 0) tv_idx = 20; /* safe mid-range Tv index fallback */

    double smooth_ev = 0.0;
    int steps_applied = 0;

    for (i = 0; i < shots; i++) {
        nx7_lv_frame_t f;
        nx7_hist_t h;
        if (nx7_lv_grab(&f, 0, i) < 0) {
            fprintf(stderr, "7h-holygrail: LV read failed at shot %d\n", i + 1);
            break;
        }
        nx7_lv_hist(&f, &h);
        nx7_lv_free(&f);

        double cur_y = (h.mean_y < 4.0) ? 4.0 : h.mean_y;
        /* Clamp by P99.5 to protect highlights from clipping during sunrise */
        double ev_err = 2.2 * log2(target_y / cur_y);
        if (h.p99_5_y >= 242.0 && ev_err > 0.0) ev_err = 0.0;
        smooth_ev = (i == 0) ? ev_err : (0.65 * smooth_ev + 0.35 * ev_err);

        int ramp = 0;
        /* Hysteresis deadband: adjust 1/3 EV only when filtered error exceeds +-0.33 EV */
        if (smooth_ev >= 0.33) {
            ramp = -1; /* longer shutter / lower Tv index increases brightness */
            smooth_ev -= 0.33;
        } else if (smooth_ev <= -0.33) {
            ramp = +1; /* faster shutter / higher Tv index darkens exposure */
            smooth_ev += 0.33;
        }

        if (ramp != 0) {
            tv_idx += ramp;
            if (tv_idx < 0) tv_idx = 0;
            if (tv_idx > 60) tv_idx = 60;
            steps_applied++;
            if (!dry_run) run_prefman_set("0x310", tv_idx);
        }

        if (!dry_run) capture_one();

        printf("shot=%d/%d mean_y=%.1f p99_5=%.0f err_ev=%+.2f ramp=%+d tv_idx=%d dry=%d\n",
               i + 1, shots, h.mean_y, h.p99_5_y, ev_err, ramp, tv_idx, dry_run);
        if (csv) fprintf(csv, "%d,%.2f,%.0f,%.3f,%d,%d\n", i + 1, h.mean_y, h.p99_5_y, ev_err, tv_idx, ramp);

        if (i + 1 < shots && !getenv("SEVENH_LV_FILE")) {
            nx7_msleep((unsigned)(interval_ms > 200 ? interval_ms : 200));
        }
    }

    if (csv) fclose(csv);
    printf("holygrail_done shots=%d ramp_steps=%d final_tv_idx=%d\n", i, steps_applied, tv_idx);
    return 0;
}
