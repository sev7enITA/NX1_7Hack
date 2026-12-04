/*
 * 7h-vision - Live-View telemetry, Auto-ETTR, Motion Trigger, Starry Sky AF, MJPEG streamer & Scopes
 * for Samsung NX1 · 7Hack v1.0.0. Static ARMv7+NEON binary, zero threads.
 *
 * Subcommands:
 *   7h-vision hist
 *   7h-vision ettr [--apply]
 *   7h-vision motion [thresh=18] [cooldown_ms=1500] [roi=x,y,w,h|center] [max_shots=0] [max_frames=0]
 *   7h-vision starry-af [steps=11] [step_size=12] [fine_step=3]
 *   7h-vision precision-af [roi=center|upper|thirds|full|x,y,w,h] [coarse_step=24] [fine_step=5]
 *   7h-vision focus-trap [mult=1.45] [min_score=180] [cooldown_ms=1500] [roi=center] [max_shots=0] [max_frames=0]
 *   7h-vision snap <out.jpg> [quality=80]
 *   7h-vision mjpeg [fps=8] [quality=72] [max_frames=0]
 *   7h-vision scope-ppm <waveform|parade|falsecolor|zebra|peaking|lut|histogram> <out.ppm> [arg]
 */
#define _GNU_SOURCE
#include "nx7.h"
#include "nx7_lv.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int st_run_custom(const char *cmd, char *out, size_t outlen)
{
    const char *override = getenv("SEVENH_ST");
    if (override && *override) {
        char line[512];
        snprintf(line, sizeof line, "%s %s 2>/dev/null", override, cmd);
        FILE *p = popen(line, "r");
        if (!p) return -1;
        size_t n = out && outlen ? fread(out, 1, outlen - 1, p) : 0;
        if (out && outlen) out[n] = 0;
        return pclose(p) == -1 ? -1 : (int)n;
    }
    return nx7_st_read(cmd, out, outlen);
}

static void trigger_capture(void)
{
    const char *cap_cmd = getenv("SEVENH_CAPTURE_CMD");
    if (cap_cmd && *cap_cmd) {
        int rc = system(cap_cmd);
        (void)rc;
    } else {
        nx7_st("app nx capture single");
    }
}

static int parse_lockinfo(char *buf, int *av, int *tv, int *iso)
{
    *av = -1; *tv = -1; *iso = -1;
    if (!buf || !*buf) return -1;
    char *p;
    if ((p = strstr(buf, "Av"))) sscanf(p, "Av %*[:=] %d", av);
    if ((p = strstr(buf, "Tv"))) sscanf(p, "Tv %*[:=] %d", tv);
    if ((p = strstr(buf, "ISO"))) sscanf(p, "ISO %*[:=] %d", iso);
    return (*av >= 0 || *tv >= 0 || *iso >= 0) ? 0 : -1;
}

static int cmd_hist(void)
{
    nx7_lv_frame_t f;
    nx7_hist_t h;
    if (nx7_lv_grab(&f, 0, 0) < 0) {
        fprintf(stderr, "7h-vision: cannot read live-view frame\n");
        return 1;
    }
    nx7_lv_hist(&f, &h);
    printf("width=%d height=%d mean_y=%.2f p50=%.0f p95=%.0f p99_5=%.0f shadow_pct=%.2f clip_y_pct=%.2f clip_rgb_pct=%.2f ettr_ev=%+.2f\n",
           f.width, f.height, h.mean_y, h.p50_y, h.p95_y, h.p99_5_y,
           h.shadow_pct, h.clip_y_pct, h.clip_rgb_pct, h.ettr_ev_delta);
    nx7_lv_free(&f);
    return 0;
}

static int cmd_ettr(int apply)
{
    nx7_lv_frame_t f;
    nx7_hist_t h;
    char lockbuf[512] = "";
    int av = -1, tv = -1, iso = -1;
    (void)apply;
    if (nx7_lv_grab(&f, 0, 0) < 0) {
        fprintf(stderr, "7h-vision: cannot read live-view frame\n");
        return 1;
    }
    nx7_lv_hist(&f, &h);
    nx7_lv_free(&f);

    if (st_run_custom("cap lockinfo", lockbuf, sizeof lockbuf) > 0)
        parse_lockinfo(lockbuf, &av, &tv, &iso);

    /* Recommend 1/3-EV step integer. Note: NX1 fw 1.41 dca has no working 'st app ae ev' command,
     * so ETTR operates in exact advisory mode telling the photographer how many 1/3-EV clicks to dial. */
    int ev_thirds = (int)llround(h.ettr_ev_delta * 3.0);
    if (ev_thirds > 9) ev_thirds = 9;
    if (ev_thirds < -9) ev_thirds = -9;

    printf("ettr_ev=%+.2f ev_thirds=%+d p99_5=%.0f clip_pct=%.2f av=%d tv=%d iso=%d applied=0 advisory=1\n",
           h.ettr_ev_delta, ev_thirds, h.p99_5_y, h.clip_y_pct, av, tv, iso);
    return 0;
}

static int cmd_ppu_test(void)
{
    int w = 0, h = 0;
    nx7_lv_fmt_t fmt = 0;
    uint32_t y_out = 0, c_out = 0;

    /* 1. Primary NV12 (bit 0x100 = 1) -> must pick 0x428 y_pri and NV12 */
    if (nx7_lv_decode_ppu(0x100U, 0U, 0x96100000U, 0x96200000U, 0x96300000U, 0,
                          &w, &h, &fmt, &y_out, &c_out) != 0 ||
        w != 720 || h != 480 || fmt != NX7_LV_NV12 || y_out != 0x96100000U) {
        fprintf(stderr, "ppu-test failed case 1\n");
        return 1;
    }
    /* 2. Primary NV16 (bit 0x100 = 0) -> must STILL pick 0x428 y_pri (never 0x458 OSD!) and NV16 */
    if (nx7_lv_decode_ppu(0x000U, 30U, 0xA8000000U, 0xA8100000U, 0xB8000000U, 0,
                          &w, &h, &fmt, &y_out, &c_out) != 0 ||
        w != 720 || h != 420 || fmt != NX7_LV_NV16 || y_out != 0xA8000000U || c_out != 0xB8000000U) {
        fprintf(stderr, "ppu-test failed case 2 (w=%d h=%d fmt=%d y=0x%x)\n", w, h, (int)fmt, y_out);
        return 1;
    }
    /* 3. Secondary NV12 (bit 0x200 = 1) vs NV16 (0) -> must pick 0x440 y_sec */
    if (nx7_lv_decode_ppu(0x200U, 0U, 0x96100000U, 0x96400000U, 0x96500000U, 1,
                          &w, &h, &fmt, &y_out, &c_out) != 0 ||
        fmt != NX7_LV_NV12 || y_out != 0x96400000U) {
        fprintf(stderr, "ppu-test failed case 3\n");
        return 1;
    }
    if (nx7_lv_decode_ppu(0x000U, 0U, 0x96100000U, 0x96400000U, 0x96500000U, 1,
                          &w, &h, &fmt, &y_out, &c_out) != 0 ||
        fmt != NX7_LV_NV16 || y_out != 0x96400000U) {
        fprintf(stderr, "ppu-test failed case 4\n");
        return 1;
    }
    /* 5. Real NX1 hw PPU snapshot (mlan0/0xFB2E4AE0 NV12 720x404) */
    if (nx7_lv_decode_ppu(0x103U, 0x01BA0026U, 0xFB2E4AE0U, 0U, 0xFB335B70U, 0,
                          &w, &h, &fmt, &y_out, &c_out) != 0 ||
        w != 720 || h != 404 || fmt != NX7_LV_NV12 ||
        y_out != 0xFB2E4AE0U || c_out != 0xFB335B70U) {
        fprintf(stderr, "ppu-test failed case 5 (w=%d h=%d fmt=%d y=0x%x c=0x%x)\n", w, h, (int)fmt, y_out, c_out);
        return 1;
    }
    printf("ppu_test_ok primary=0x428 secondary=0x440 nv12_bit=1 max_ddr=0xFFF00000\n");
    return 0;
}

static int cmd_motion(int argc, char **argv)
{
    double thresh = (argc > 2) ? atof(argv[2]) : 18.0;
    int cooldown_ms = (argc > 3) ? atoi(argv[3]) : 1500;
    const char *roi_s = (argc > 4) ? argv[4] : "center";
    int max_shots = (argc > 5) ? atoi(argv[5]) : 0;
    int max_frames = (argc > 6) ? atoi(argv[6]) : 0;

    int rx = 0, ry = 0, rw = 0, rh = 0, explicit_roi = 0;
    if (strcmp(roi_s, "center") != 0 && strcmp(roi_s, "full") != 0) {
        if (sscanf(roi_s, "%d,%d,%d,%d", &rx, &ry, &rw, &rh) == 4) explicit_roi = 1;
    }

    uint8_t *bg = NULL;
    int fidx = 0, shots = 0;
    struct timespec last_shot = {0, 0};

    while (max_frames <= 0 || fidx < max_frames) {
        nx7_lv_frame_t f;
        if (nx7_lv_grab(&f, 0, fidx) < 0) break;
        if (!explicit_roi) {
            if (!strcmp(roi_s, "full")) { rx = 0; ry = 0; rw = f.width; rh = f.height; }
            else { rx = f.width / 4; ry = f.height / 4; rw = f.width / 2; rh = f.height / 2; }
        }
        if (rx < 0) rx = 0;
        if (ry < 0) ry = 0;
        if (rx + rw > f.width) rw = f.width - rx;
        if (ry + rh > f.height) rh = f.height - ry;

        size_t rsz = (size_t)rw * (size_t)rh;
        if (!bg) {
            bg = (uint8_t *)malloc(rsz);
            if (!bg) { nx7_lv_free(&f); return 1; }
            int y;
            for (y = 0; y < rh; y++)
                memcpy(bg + (size_t)y * rw, f.y + (size_t)(ry + y) * f.width + rx, (size_t)rw);
        } else {
            uint64_t sad = 0;
            uint32_t cnt = 0;
            int y, x;
            for (y = 0; y < rh; y += 2) {
                const uint8_t *row = f.y + (size_t)(ry + y) * f.width + rx;
                uint8_t *brow = bg + (size_t)y * rw;
                for (x = 0; x < rw; x += 2) {
                    int diff = abs((int)row[x] - (int)brow[x]);
                    sad += (uint64_t)diff;
                    cnt++;
                    /* Slow EMA adaptation when below trigger so gradual cloud changes don't drift */
                    brow[x] = (uint8_t)((brow[x] * 7 + row[x]) >> 3);
                }
            }
            double mad = cnt ? ((double)sad / (double)cnt) : 0.0;
            struct timespec now;
            clock_gettime(CLOCK_MONOTONIC, &now);
            long elapsed_ms = (shots == 0 && last_shot.tv_sec == 0)
                ? cooldown_ms + 1
                : (now.tv_sec - last_shot.tv_sec) * 1000L + (now.tv_nsec - last_shot.tv_nsec) / 1000000L;
            if (mad >= thresh && elapsed_ms >= cooldown_ms) {
                trigger_capture();
                last_shot = now;
                shots++;
                printf("trigger frame=%d mad=%.2f shots=%d\n", fidx, mad, shots);
                fflush(stdout);
                if (max_shots > 0 && shots >= max_shots) {
                    nx7_lv_free(&f);
                    break;
                }
            }
        }
        nx7_lv_free(&f);
        fidx++;
        if (!getenv("SEVENH_LV_FILE")) nx7_msleep(80);
    }
    free(bg);
    printf("motion_done frames=%d shots=%d\n", fidx, shots);
    return 0;
}

/* Starry Sky AF (#14): score tiny bright point sources by local high-pass concentration */
static double score_stars(const nx7_lv_frame_t *f)
{
    int x0 = f->width / 4, x1 = (3 * f->width) / 4;
    int y0 = f->height / 4, y1 = (3 * f->height) / 4;
    double score = 0.0;
    int y, x;
    for (y = y0 + 2; y < y1 - 2; y++) {
        const uint8_t *r0 = f->y + (size_t)(y - 1) * f->width;
        const uint8_t *r1 = f->y + (size_t)y * f->width;
        const uint8_t *r2 = f->y + (size_t)(y + 1) * f->width;
        for (x = x0 + 2; x < x1 - 2; x++) {
            int lap = 4 * (int)r1[x] - (int)r0[x] - (int)r2[x] - (int)r1[x - 1] - (int)r1[x + 1];
            if (lap > 18) score += (double)lap * (double)lap;
        }
    }
    return score;
}

static int focus_read(void)
{
    char out[256] = "";
    char *p;
    int pos = -1;
    if (st_run_custom("cap iq af pos", out, sizeof out) > 0) {
        if ((p = strstr(out, "fcs_pos")) != NULL) {
            while (*p && (*p < '0' || *p > '9') && *p != '-') p++;
            if (*p) pos = atoi(p);
        }
    }
    return pos;
}

static void focus_step(int steps, int speed)
{
    char cmd[64];
    if (steps == 0) return;
    snprintf(cmd, sizeof cmd, "cap iq af mv 255 %d %d", steps, speed);
    if (getenv("SEVENH_ST")) {
        char tmp[64];
        st_run_custom(cmd, tmp, sizeof tmp);
    } else {
        nx7_focus_move(steps, speed);
    }
}

static void st_send_cmd(const char *cmd)
{
    if (getenv("SEVENH_ST")) {
        char tmp[64];
        st_run_custom(cmd, tmp, sizeof tmp);
    } else {
        nx7_st(cmd);
    }
}

static int parse_afmode_hex(unsigned int *afmode_out)
{
    char afout[256] = "", *lp, *rp;
    *afmode_out = 0;
    if (st_run_custom("cap capdtm getusr AFMODE", afout, sizeof afout) <= 0) return -1;
    lp = strchr(afout, '(');
    if (lp) {
        lp++;
        rp = strchr(lp, ')');
        if (rp) *rp = '\0';
        if (*lp) {
            *afmode_out = (unsigned int)strtoul(lp, NULL, 0);
            return 0;
        }
    }
    return -1;
}

static void restore_afmode_hex(unsigned int afmode)
{
    char cmd[64];
    unsigned int sub = afmode & 0xFU;
    if (sub == 0U) st_send_cmd("app nx capture af-mode single");
    else if (sub == 1U) st_send_cmd("app nx capture af-mode caf");
    else if (sub == 4U) st_send_cmd("app nx capture af-mode auto");
    else if (sub == 3U) st_send_cmd("app nx capture af-mode manual");
    snprintf(cmd, sizeof cmd, "cap capdtm setusr AFMODE 0x%x", afmode);
    st_send_cmd(cmd);
}

static double grab_stars_score(int fidx)
{
    nx7_lv_frame_t f;
    if (nx7_lv_grab(&f, 0, fidx) < 0) return -1.0;
    double sc = score_stars(&f);
    nx7_lv_free(&f);
    return sc;
}

static int cmd_starry_af(int argc, char **argv)
{
    int steps = (argc > 2) ? atoi(argv[2]) : 11;
    int step_sz = (argc > 3) ? atoi(argv[3]) : 12;
    int fine_sz = (argc > 4) ? atoi(argv[4]) : 3;
    int live = (getenv("SEVENH_LV_FILE") == NULL);
    unsigned int afmode = 0;
    int has_af = 0;
    if (steps < 3) steps = 3;
    if (steps > 41) steps = 41;

    has_af = (parse_afmode_hex(&afmode) == 0);
    st_send_cmd("app nx capture af-mode manual");
    st_send_cmd("cap capdtm setusr AFMODE 0x70003");
    if (live) nx7_msleep(120);

    int orig_pos = focus_read();
    int half = steps / 2;
    int cur_rel = -half * step_sz;
    focus_step(cur_rel, 45);
    if (live) nx7_msleep(220);

    int best_i = 0, best_rel = cur_rel, i;
    double best_score = -1.0;

    for (i = 0; i < steps; i++) {
        double sc = grab_stars_score(i);
        if (sc < 0.0) {
            if (has_af) restore_afmode_hex(afmode);
            fprintf(stderr, "7h-vision starry-af: cannot read live-view frame\n");
            return 1;
        }
        printf("sweep step=%d rel=%+d score=%.1f\n", i, cur_rel, sc);
        if (sc > best_score) {
            best_score = sc;
            best_i = i;
            best_rel = cur_rel;
        }
        if (i + 1 < steps) {
            focus_step(step_sz, 35);
            cur_rel += step_sz;
            if (live) nx7_msleep(180);
        }
    }

    /* Real 3-point fine pass around coarse best_rel */
    int target_rel = best_rel;
    if (fine_sz > 0) {
        int probe_rels[3] = { best_rel - fine_sz, best_rel, best_rel + fine_sz };
        double f_best = -1.0;
        int f_rel = best_rel;
        for (int k = 0; k < 3; k++) {
            int mv = probe_rels[k] - cur_rel;
            if (mv != 0) {
                focus_step(mv, 20);
                cur_rel += mv;
                if (live) nx7_msleep(160);
            }
            double fsc = grab_stars_score(steps + k);
            if (fsc > f_best) { f_best = fsc; f_rel = probe_rels[k]; }
        }
        target_rel = f_rel;
        if (f_best > best_score) best_score = f_best;
    }

    if (target_rel != cur_rel) {
        focus_step(target_rel - cur_rel, 20);
        cur_rel = target_rel;
        if (live) nx7_msleep(180);
    }
    int final_pos = focus_read();
    if (final_pos < 0 && orig_pos >= 0) final_pos = orig_pos + cur_rel;
    if (has_af) restore_afmode_hex(afmode);

    printf("starry_af_done orig_pos=%d best_step=%d best_rel=%+d fine_rel=%+d best_score=%.1f final_pos=%d\n",
           orig_pos, best_i, best_rel, cur_rel, best_score, final_pos);
    return 0;
}

static void resolve_roi(const char *spec, int fw, int fh, int *rx, int *ry, int *rw, int *rh)
{
    int x = 0, y = 0, w = 0, h = 0;
    if (!spec || !*spec || !strcmp(spec, "center")) {
        *rx = (fw * 3) / 10; *ry = (fh * 3) / 10; *rw = (fw * 4) / 10; *rh = (fh * 4) / 10;
    } else if (!strcmp(spec, "upper")) {
        *rx = (fw * 3) / 10; *ry = (fh * 12) / 100; *rw = (fw * 4) / 10; *rh = (fh * 36) / 100;
    } else if (!strcmp(spec, "thirds")) {
        *rx = fw / 5; *ry = fh / 5; *rw = (fw * 3) / 5; *rh = (fh * 3) / 5;
    } else if (!strcmp(spec, "full")) {
        *rx = 2; *ry = 2; *rw = fw - 4; *rh = fh - 4;
    } else if (sscanf(spec, "%d,%d,%d,%d", &x, &y, &w, &h) == 4 && w > 8 && h > 8) {
        *rx = x; *ry = y; *rw = w; *rh = h;
    } else {
        *rx = (fw * 3) / 10; *ry = (fh * 3) / 10; *rw = (fw * 4) / 10; *rh = (fh * 4) / 10;
    }
    if (*rx < 2) *rx = 2;
    if (*ry < 2) *ry = 2;
    if (*rx + *rw > fw - 2) *rw = fw - 2 - *rx;
    if (*ry + *rh > fh - 2) *rh = fh - 2 - *ry;
    if (*rw < 8) *rw = 8;
    if (*rh < 8) *rh = 8;
}

/* Hybrid Tenengrad + Modified-Laplacian focus sharpness metric normalized per ROI pixel */
static double score_focus_roi(const nx7_lv_frame_t *f, int rx, int ry, int rw, int rh)
{
    uint64_t sum = 0;
    uint32_t cnt = 0;
    int y, x;
    int x1 = rx + rw, y1 = ry + rh;
    for (y = ry; y < y1; y++) {
        const uint8_t *ru = f->y + (size_t)(y - 1) * f->width;
        const uint8_t *rc = f->y + (size_t)y * f->width;
        const uint8_t *rd = f->y + (size_t)(y + 1) * f->width;
        for (x = rx; x < x1; x++) {
            int gx = ((int)ru[x + 1] + 2 * (int)rc[x + 1] + (int)rd[x + 1]) -
                     ((int)ru[x - 1] + 2 * (int)rc[x - 1] + (int)rd[x - 1]);
            int gy = ((int)rd[x - 1] + 2 * (int)rd[x] + (int)rd[x + 1]) -
                     ((int)ru[x - 1] + 2 * (int)ru[x] + (int)ru[x + 1]);
            int ml = abs(2 * (int)rc[x] - (int)rc[x - 1] - (int)rc[x + 1]) +
                     abs(2 * (int)rc[x] - (int)ru[x] - (int)rd[x]);
            uint64_t ten = (uint64_t)gx * (uint64_t)gx + (uint64_t)gy * (uint64_t)gy;
            sum += (ten >> 5) + (uint64_t)(ml * ml);
            cnt++;
        }
    }
    return cnt ? ((double)sum / (double)cnt) : 0.0;
}

static double grab_focus_score(const char *roi_s, int fidx)
{
    nx7_lv_frame_t f;
    int rx = 0, ry = 0, rw = 0, rh = 0;
    double sc;
    if (nx7_lv_grab(&f, 0, fidx) < 0) return -1.0;
    resolve_roi(roi_s, f.width, f.height, &rx, &ry, &rw, &rh);
    sc = score_focus_roi(&f, rx, ry, rw, rh);
    nx7_lv_free(&f);
    return sc;
}

static int cmd_precision_af(int argc, char **argv)
{
    const char *roi_s = (argc > 2 && argv[2][0]) ? argv[2] : "center";
    int coarse_step = (argc > 3) ? atoi(argv[3]) : 24;
    int fine_step = (argc > 4) ? atoi(argv[4]) : 5;
    int live = (getenv("SEVENH_LV_FILE") == NULL);
    int gf = 0, start_pos, cur_rel = 0, best_rel = 0, final_rel, end_pos, k;
    double start_score, s1, best_score, prev_score;

    if (coarse_step < 4) coarse_step = 4;
    if (coarse_step > 120) coarse_step = 120;
    if (fine_step < 1) fine_step = 1;
    if (fine_step > coarse_step) fine_step = coarse_step;

    start_pos = focus_read();
    start_score = grab_focus_score(roi_s, gf++);
    if (start_score < 0.0) {
        fprintf(stderr, "7h-vision precision-af: cannot read live-view frame\n");
        return 1;
    }

    /* Stage 1: Adaptive directional coarse hill-climb */
    focus_step(+coarse_step, 60);
    cur_rel += coarse_step;
    if (live) nx7_msleep(160);
    s1 = grab_focus_score(roi_s, gf++);
    if (s1 < 0.0) s1 = start_score;

    best_rel = (s1 >= start_score) ? coarse_step : 0;
    best_score = (s1 >= start_score) ? s1 : start_score;
    prev_score = s1;

    if (s1 >= start_score) {
        for (k = 0; k < 6; k++) {
            double sn;
            focus_step(+coarse_step, 55);
            cur_rel += coarse_step;
            if (live) nx7_msleep(150);
            sn = grab_focus_score(roi_s, gf++);
            if (sn < 0.0) break;
            if (sn > best_score) { best_score = sn; best_rel = cur_rel; }
            if (sn < prev_score * 0.98) break;
            prev_score = sn;
        }
    } else {
        focus_step(-2 * coarse_step, 60);
        cur_rel -= 2 * coarse_step;
        if (live) nx7_msleep(170);
        prev_score = start_score;
        for (k = 0; k < 6; k++) {
            double sn = grab_focus_score(roi_s, gf++);
            if (sn < 0.0) break;
            if (sn > best_score) { best_score = sn; best_rel = cur_rel; }
            if (sn < prev_score * 0.98) break;
            prev_score = sn;
            focus_step(-coarse_step, 55);
            cur_rel -= coarse_step;
            if (live) nx7_msleep(150);
        }
    }

    /* Stage 2: Fine 3-point parabolic vertex lock around best_rel */
    {
        double sm, sc, sp, denom;
        int move_m = (best_rel - fine_step) - cur_rel;
        if (move_m != 0) { focus_step(move_m, 30); cur_rel += move_m; if (live) nx7_msleep(140); }
        sm = grab_focus_score(roi_s, gf++);

        focus_step(+fine_step, 25); cur_rel += fine_step;
        if (live) nx7_msleep(120);
        sc = grab_focus_score(roi_s, gf++);

        focus_step(+fine_step, 25); cur_rel += fine_step;
        if (live) nx7_msleep(120);
        sp = grab_focus_score(roi_s, gf++);

        final_rel = best_rel;
        if (sm >= 0.0 && sc >= 0.0 && sp >= 0.0) {
            denom = sm - 2.0 * sc + sp;
            if (denom < -1e-6 && sc >= sm && sc >= sp) {
                double d = 0.5 * (double)fine_step * (sm - sp) / denom;
                if (d < -(double)fine_step) d = -(double)fine_step;
                if (d > (double)fine_step) d = (double)fine_step;
                final_rel = best_rel + (int)llround(d);
                if (sc > best_score) best_score = sc;
            } else if (sm >= sc && sm >= sp) {
                final_rel = best_rel - fine_step;
                if (sm > best_score) best_score = sm;
            } else if (sp >= sc && sp >= sm) {
                final_rel = best_rel + fine_step;
                if (sp > best_score) best_score = sp;
            }
        }
        if (final_rel - cur_rel != 0) {
            focus_step(final_rel - cur_rel, 20);
            if (live) nx7_msleep(120);
        }
    }

    end_pos = focus_read();
    if (end_pos < 0 && start_pos >= 0) end_pos = start_pos + final_rel;
    {
        double gain_pct = (start_score > 1.0) ? ((best_score - start_score) * 100.0 / start_score) : 0.0;
        printf("precision_af_ok roi=%s start_pos=%d best_pos=%d rel=%+d start_score=%.1f best_score=%.1f gain_pct=%+.1f\n",
               roi_s, start_pos, end_pos, final_rel, start_score, best_score, gain_pct);
    }
    return 0;
}

/* Focus-Trap Catch-AF: fires shutter automatically when subject enters focal plane */
static int cmd_focus_trap(int argc, char **argv)
{
    double mult = (argc > 2) ? atof(argv[2]) : 1.45;
    double min_score = (argc > 3) ? atof(argv[3]) : 180.0;
    int cooldown_ms = (argc > 4) ? atoi(argv[4]) : 1500;
    const char *roi_s = (argc > 5 && argv[5][0]) ? argv[5] : "center";
    int max_shots = (argc > 6) ? atoi(argv[6]) : 0;
    int max_frames = (argc > 7) ? atoi(argv[7]) : 0;
    int live = (getenv("SEVENH_LV_FILE") == NULL);
    int calib_n = live ? 6 : ((max_frames > 0 && max_frames / 3 < 4) ? (max_frames / 3 > 0 ? max_frames / 3 : 1) : 2);
    double base = 0.0;
    int fidx = 0, shots = 0;
    struct timespec last_shot = {0, 0};

    if (mult < 1.05) mult = 1.05;
    while (max_frames <= 0 || fidx < max_frames) {
        double sc = grab_focus_score(roi_s, fidx);
        if (sc < 0.0) break;
        if (fidx < calib_n) {
            base = (base * (double)fidx + sc) / (double)(fidx + 1);
        } else {
            double thr = base * mult;
            struct timespec now;
            long elapsed_ms;
            if (min_score > thr) thr = min_score;
            clock_gettime(CLOCK_MONOTONIC, &now);
            elapsed_ms = (shots == 0 && last_shot.tv_sec == 0)
                ? cooldown_ms + 1
                : (now.tv_sec - last_shot.tv_sec) * 1000L + (now.tv_nsec - last_shot.tv_nsec) / 1000000L;
            if (sc >= thr && elapsed_ms >= cooldown_ms) {
                trigger_capture();
                last_shot = now;
                shots++;
                printf("focus_trap_trigger frame=%d score=%.1f base=%.1f shots=%d\n", fidx, sc, base, shots);
                fflush(stdout);
                if (max_shots > 0 && shots >= max_shots) {
                    fidx++;
                    break;
                }
            } else if (sc < thr) {
                base = base * 0.85 + sc * 0.15;
            }
        }
        fidx++;
        if (live) nx7_msleep(70);
    }
    printf("focus_trap_done frames=%d shots=%d\n", fidx, shots);
    return 0;
}

static int cmd_snap(int argc, char **argv)
{
    if (argc < 3) return 2;
    int qual = (argc > 3) ? atoi(argv[3]) : 80;
    nx7_lv_frame_t f;
    if (nx7_lv_grab(&f, 0, 0) < 0) {
        fprintf(stderr, "7h-vision: cannot read live-view frame\n");
        return 1;
    }
    int r = nx7_jpeg_write_lv_file(argv[2], &f, qual);
    nx7_lv_free(&f);
    return r < 0 ? 1 : 0;
}

static int cmd_mjpeg(int argc, char **argv)
{
    int fps = (argc > 2) ? atoi(argv[2]) : 8;
    int qual = (argc > 3) ? atoi(argv[3]) : 72;
    int max_frames = (argc > 4) ? atoi(argv[4]) : 0;
    if (fps < 1) fps = 1;
    if (fps > 25) fps = 25;
    unsigned delay_ms = 1000U / (unsigned)fps;
    int i = 0;

    printf("HTTP/1.0 200 OK\r\n"
           "Content-Type: multipart/x-mixed-replace; boundary=7hack\r\n"
           "Cache-Control: no-cache\r\n\r\n");
    fflush(stdout);

    while (max_frames <= 0 || i < max_frames) {
        nx7_lv_frame_t f;
        uint8_t *jbuf = NULL;
        size_t jlen = 0;
        if (nx7_lv_grab(&f, 0, i) < 0) break;
        if (nx7_jpeg_encode_lv_mem(&f, qual, &jbuf, &jlen) == 0) {
            printf("--7hack\r\nContent-Type: image/jpeg\r\nContent-Length: %zu\r\n\r\n", jlen);
            fwrite(jbuf, 1, jlen, stdout);
            printf("\r\n");
            fflush(stdout);
            free(jbuf);
        }
        nx7_lv_free(&f);
        i++;
        if (!getenv("SEVENH_LV_FILE")) nx7_msleep(delay_ms);
    }
    return 0;
}

static int cmd_scope_ppm(int argc, char **argv)
{
    if (argc < 4) return 2;
    const char *mstr = argv[2];
    const char *outp = argv[3];
    const char *arg = (argc > 4) ? argv[4] : "";
    nx7_scope_mode_t mode;
    int param = 0, out_w = 720, out_h = 480;
    nx7_lut3d_t lut = {0};

    if (!strcmp(mstr, "waveform"))        { mode = NX7_SCOPE_WAVEFORM; out_w = 360; out_h = 180; }
    else if (!strcmp(mstr, "parade"))     { mode = NX7_SCOPE_PARADE; out_w = 360; out_h = 180; }
    else if (!strcmp(mstr, "falsecolor")) { mode = NX7_SCOPE_FALSECOLOR; }
    else if (!strcmp(mstr, "zebra"))      { mode = NX7_SCOPE_ZEBRA; param = *arg ? atoi(arg) : 95; }
    else if (!strcmp(mstr, "peaking"))    { mode = NX7_SCOPE_PEAKING; param = *arg ? atoi(arg) : 180; }
    else if (!strcmp(mstr, "histogram"))  { mode = NX7_SCOPE_HISTOGRAM; out_w = 256; out_h = 128; }
    else if (!strcmp(mstr, "lut")) {
        mode = NX7_SCOPE_LUT;
        if (*arg) {
            if (nx7_lut_load_cube(&lut, arg) < 0 && nx7_lut_builtin(&lut, arg) < 0) {
                fprintf(stderr, "7h-vision: cannot load LUT '%s'\n", arg);
                return 1;
            }
        } else {
            nx7_lut_builtin(&lut, "chrome");
        }
    } else {
        fprintf(stderr, "7h-vision: unknown scope '%s'\n", mstr);
        return 2;
    }

    nx7_lv_frame_t f;
    if (nx7_lv_grab(&f, 0, 0) < 0) { nx7_lut_free(&lut); return 1; }
    uint32_t *argb = (uint32_t *)malloc((size_t)out_w * (size_t)out_h * sizeof(uint32_t));
    if (!argb) { nx7_lv_free(&f); nx7_lut_free(&lut); return 1; }
    nx7_render_scope(&f, mode, param, lut.data ? &lut : NULL, argb, out_w, out_h);
    int r = nx7_write_ppm_argb(outp, argb, out_w, out_h);
    free(argb);
    nx7_lv_free(&f);
    nx7_lut_free(&lut);
    return r < 0 ? 1 : 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "7h-vision %s\nusage: 7h-vision hist|ettr [--apply]|motion|starry-af|precision-af|focus-trap|snap|mjpeg|scope-ppm\n", NX7_VERSION);
        return 2;
    }
    if (!strcmp(argv[1], "hist")) return cmd_hist();
    if (!strcmp(argv[1], "ettr")) return cmd_ettr(argc > 2 && !strcmp(argv[2], "--apply"));
    if (!strcmp(argv[1], "ppu-test")) return cmd_ppu_test();
    if (!strcmp(argv[1], "motion")) return cmd_motion(argc, argv);
    if (!strcmp(argv[1], "starry-af")) return cmd_starry_af(argc, argv);
    if (!strcmp(argv[1], "precision-af")) return cmd_precision_af(argc, argv);
    if (!strcmp(argv[1], "focus-trap")) return cmd_focus_trap(argc, argv);
    if (!strcmp(argv[1], "snap")) return cmd_snap(argc, argv);
    if (!strcmp(argv[1], "mjpeg")) return cmd_mjpeg(argc, argv);
    if (!strcmp(argv[1], "scope-ppm")) return cmd_scope_ppm(argc, argv);
    fprintf(stderr, "7h-vision: unknown command '%s'\n", argv[1]);
    return 2;
}
