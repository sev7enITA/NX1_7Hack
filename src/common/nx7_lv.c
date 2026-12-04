/*
 * nx7_lv.c - DRIMe V Live-View DP PPU tap (0x20830000), scopes, .cube 3D-LUT engine & compact JPEG encoder.
 * Hardware register layout reversed directly from /usr/lib/libsystem-tools.so (get_display_screen, fw 1.41).
 * Opens /dev/mem strictly O_RDONLY | O_SYNC. Supports SEVENH_LV_FILE for deterministic QEMU testing.
 */
#define _GNU_SOURCE
#include "nx7_lv.h"
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

static inline uint8_t clamp_u8(int v)
{
    return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
}

static inline float clamp_01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

static int read_exact(int fd, void *buf, size_t len)
{
    uint8_t *p = (uint8_t *)buf;
    size_t got = 0;
    while (got < len) {
        ssize_t r = read(fd, p + got, len - got);
        if (r < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (r == 0) return -1;
        got += (size_t)r;
    }
    return 0;
}

/* Optional offline file formats:
 *   1) Header "NX7L" + uint32 w, h, fmt (1=NV12,2=NV16) followed by raw Y+UV planes
 *   2) Headerless raw 720x480 NV12 frames back-to-back (518,400 B per frame) */
static int grab_from_file(const char *path, nx7_lv_frame_t *out, int frame_index)
{
    int fd = open(path, O_RDONLY);
    uint8_t hdr[16];
    int w = 720, h = 480;
    nx7_lv_fmt_t fmt = NX7_LV_NV12;
    off_t data_off = 0, file_sz;
    size_t ysz, csz, fsz;

    if (fd < 0) return -1;
    file_sz = lseek(fd, 0, SEEK_END);
    if (file_sz < 0) { close(fd); return -1; }
    lseek(fd, 0, SEEK_SET);
    if (file_sz >= 16 && read_exact(fd, hdr, 16) == 0 && memcmp(hdr, "NX7L", 4) == 0) {
        memcpy(&w, hdr + 4, 4);
        memcpy(&h, hdr + 8, 4);
        memcpy(&fmt, hdr + 12, 4);
        data_off = 16;
    }
    if (w < 16 || h < 16 || w > NX7_LV_MAX_W || h > NX7_LV_MAX_H ||
        (fmt != NX7_LV_NV12 && fmt != NX7_LV_NV16)) {
        close(fd);
        return -1;
    }
    ysz = (size_t)w * (size_t)h;
    csz = (fmt == NX7_LV_NV16) ? ysz : (ysz / 2);
    fsz = ysz + csz;
    if (frame_index < 0) frame_index = 0;
    off_t target = data_off + (off_t)frame_index * (off_t)fsz;
    if (target + (off_t)fsz > file_sz) {
        /* clamp to last available frame if sequence ends */
        off_t avail = (file_sz - data_off) / (off_t)fsz;
        if (avail <= 0) { close(fd); return -1; }
        target = data_off + (avail - 1) * (off_t)fsz;
    }
    if (lseek(fd, target, SEEK_SET) < 0) { close(fd); return -1; }

    out->y = (uint8_t *)malloc(ysz);
    out->uv = (uint8_t *)malloc(csz);
    if (!out->y || !out->uv || read_exact(fd, out->y, ysz) < 0 || read_exact(fd, out->uv, csz) < 0) {
        free(out->y); free(out->uv); out->y = NULL; out->uv = NULL;
        close(fd);
        return -1;
    }
    close(fd);
    out->width = w;
    out->height = h;
    out->fmt = fmt;
    out->phys_y = 0;
    out->phys_c = 0;
    return 0;
}

static int copy_phys(int memfd, uint32_t phys, uint8_t *dst, size_t len)
{
    uint32_t page_base = phys & ~0xFFFU;
    uint32_t page_off = phys & 0xFFFU;
    size_t map_len = (size_t)page_off + len;
#ifdef SYS_mmap2
    void *m = (void *)(intptr_t)syscall(SYS_mmap2, NULL, map_len, PROT_READ, MAP_SHARED,
                                         memfd, (unsigned long)(page_base >> 12));
#else
    void *m = mmap(NULL, map_len, PROT_READ, MAP_SHARED, memfd, (off_t)page_base);
#endif
    if (m == MAP_FAILED) return -1;
    memcpy(dst, (const uint8_t *)m + page_off, len);
    munmap(m, map_len);
    return 0;
}

int nx7_lv_decode_ppu(uint32_t mainctrl, uint32_t vpos, uint32_t y_pri, uint32_t y_sec,
                      uint32_t c_reg, int secondary, int *w_out, int *h_out,
                      nx7_lv_fmt_t *fmt_out, uint32_t *y_out, uint32_t *c_out)
{
    /* Verified in libsystem-tools.so get_display_screen() (0xb90..0xc30):
     * - For Live View video (non-OSD), Y base is ALWAYS ppu[0x428/4] (primary) or ppu[0x440/4] (secondary).
     *   (0x458 / 0x468 are ARGB Graphics OSD planes, NOT YUV Live View!)
     * - Format bit in mainctrl (0x400): bit 0x100 (primary) / 0x200 (secondary):
     *   bit = 1 -> NV12 (csz = ysz / 2), bit = 0 -> NV16 (csz = ysz).
     * - Line stride is always 720 px; height = 480 - 2 * (vpos & 0xFFFF). */
    nx7_lv_fmt_t fmt = (mainctrl & (secondary ? 0x200U : 0x100U)) ? NX7_LV_NV12 : NX7_LV_NV16;
    uint32_t y_reg = secondary ? y_sec : y_pri;
    int w = 720;
    int h = 480 - (int)((vpos & 0xFFFFU) * 2U);
    size_t ysz, csz;

    if (h <= 0 || h > NX7_LV_MAX_H) h = 480;
    if (w_out) *w_out = w;
    if (h_out) *h_out = h;
    if (fmt_out) *fmt_out = fmt;
    if (y_out) *y_out = y_reg;
    if (c_out) *c_out = c_reg;

    if (!y_reg || !c_reg) return -1;
    ysz = (size_t)w * (size_t)h;
    csz = (fmt == NX7_LV_NV16) ? ysz : (ysz / 2);
    /* DRIMe V DDR/framebuffer range [0x40000000, 0xFFF00000) covers CMA + RTOS LV (0xFBxxxxxx on fw 1.41). */
    if (y_reg < 0x40000000U || y_reg >= 0xFFF00000U || (y_reg & 3U) ||
        c_reg < 0x40000000U || c_reg >= 0xFFF00000U || (c_reg & 3U) ||
        (0xFFF00000U - y_reg) < ysz || (0xFFF00000U - c_reg) < csz) {
        return -1;
    }
    return 0;
}

int nx7_lv_grab(nx7_lv_frame_t *out, int secondary, int frame_index)
{
    const char *sim;
    int fd;
    volatile uint32_t *ppu;
    uint32_t mainctrl, vpos, y_pri, y_sec, c_reg, y_reg = 0, c_addr = 0;
    int w = 720, h = 480;
    nx7_lv_fmt_t fmt = NX7_LV_NV12;
    size_t ysz, csz;

    if (!out) return -1;
    memset(out, 0, sizeof *out);
    sim = getenv("SEVENH_LV_FILE");
    if (sim && *sim) return grab_from_file(sim, out, frame_index);

    fd = open("/dev/mem", O_RDONLY | O_SYNC);
    if (fd < 0) fd = open("/dev/mem", O_RDONLY);
    if (fd < 0) {
        fprintf(stderr, "nx7_lv_grab: open(/dev/mem) failed: %s\n", strerror(errno));
        return -1;
    }
    ppu = (volatile uint32_t *)mmap(NULL, 4096, PROT_READ, MAP_SHARED, fd, (off_t)NX7_DP_PPU_PHYS);
    if (ppu == MAP_FAILED) {
        fprintf(stderr, "nx7_lv_grab: mmap(0x%08lx) failed: %s\n", (unsigned long)NX7_DP_PPU_PHYS, strerror(errno));
        close(fd);
        return -1;
    }

    mainctrl = ppu[0x400 / 4];
    vpos = ppu[0x43c / 4];
    y_pri = ppu[0x428 / 4];
    y_sec = ppu[0x440 / 4];
    c_reg = ppu[0x430 / 4];
    munmap((void *)ppu, 4096);

    if (nx7_lv_decode_ppu(mainctrl, vpos, y_pri, y_sec, c_reg, secondary,
                          &w, &h, &fmt, &y_reg, &c_addr) < 0) {
        fprintf(stderr, "nx7_lv_grab: fail mainctrl=0x%08x y=0x%08x c=0x%08x w=%d h=%d fmt=%d\n",
                mainctrl, y_reg, c_addr, w, h, (int)fmt);
        close(fd);
        return -1;
    }

    out->phys_y = y_reg;
    out->phys_c = c_addr;
    out->width = w;
    out->height = h;
    out->fmt = fmt;

    ysz = (size_t)w * (size_t)h;
    csz = (out->fmt == NX7_LV_NV16) ? ysz : (ysz / 2);
    out->y = (uint8_t *)malloc(ysz);
    out->uv = (uint8_t *)malloc(csz);
    if (!out->y || !out->uv ||
        copy_phys(fd, out->phys_y, out->y, ysz) < 0 ||
        copy_phys(fd, out->phys_c, out->uv, csz) < 0) {
        fprintf(stderr, "nx7_lv_grab: copy_phys failed mainctrl=0x%08x y=0x%08x c=0x%08x w=%d h=%d fmt=%d\n",
                mainctrl, out->phys_y, out->phys_c, w, h, (int)fmt);
        nx7_lv_free(out);
        close(fd);
        return -1;
    }
    close(fd);
    return 0;
}

void nx7_lv_free(nx7_lv_frame_t *f)
{
    if (!f) return;
    free(f->y); free(f->uv);
    f->y = NULL; f->uv = NULL;
}

static inline void yuv_to_rgb(int y, int u, int v, uint8_t *r, uint8_t *g, uint8_t *b)
{
    /* BT.601 studio-to-full / YCbCr integer fast path matching camera JPEG YCbCr */
    int c = y;
    int d = u - 128;
    int e = v - 128;
    int rr = c + ((359 * e) >> 8);
    int gg = c - ((88 * d + 183 * e) >> 8);
    int bb = c + ((454 * d) >> 8);
    *r = clamp_u8(rr);
    *g = clamp_u8(gg);
    *b = clamp_u8(bb);
}

void nx7_lv_to_rgb24(const nx7_lv_frame_t *f, uint8_t *rgb_out)
{
    int x, y;
    int w = f->width, h = f->height;
    int is_nv16 = (f->fmt == NX7_LV_NV16);
    for (y = 0; y < h; y++) {
        const uint8_t *yp = f->y + (size_t)y * (size_t)w;
        const uint8_t *uvp = f->uv + (size_t)(is_nv16 ? y : (y >> 1)) * (size_t)w;
        uint8_t *dst = rgb_out + (size_t)y * (size_t)w * 3;
        for (x = 0; x < w; x += 2) {
            int u = uvp[x];
            int v = uvp[x + 1];
            yuv_to_rgb(yp[x], u, v, dst, dst + 1, dst + 2);
            yuv_to_rgb(yp[x + 1], u, v, dst + 3, dst + 4, dst + 5);
            dst += 6;
        }
    }
}

void nx7_lv_hist(const nx7_lv_frame_t *f, nx7_hist_t *h)
{
    int x, y;
    uint32_t i, cum = 0;
    uint64_t sum_y = 0;
    uint32_t sh = 0, clpy = 0, clprgb = 0;
    int is_nv16 = (f->fmt == NX7_LV_NV16);
    int w = f->width, ht = f->height;
    double p50 = 0, p95 = 0, p995 = 0;
    int got50 = 0, got95 = 0, got995 = 0;

    memset(h, 0, sizeof *h);
    h->total_px = (uint32_t)w * (uint32_t)ht;
    for (y = 0; y < ht; y++) {
        const uint8_t *yp = f->y + (size_t)y * (size_t)w;
        const uint8_t *uvp = f->uv + (size_t)(is_nv16 ? y : (y >> 1)) * (size_t)w;
        for (x = 0; x < w; x++) {
            int uvx = x & ~1;
            uint8_t yy = yp[x], r, g, b;
            yuv_to_rgb(yy, uvp[uvx], uvp[uvx + 1], &r, &g, &b);
            h->bins_y[yy]++;
            h->bins_r[r]++; h->bins_g[g]++; h->bins_b[b]++;
            sum_y += yy;
            if (yy <= 8) sh++;
            if (yy >= 250) clpy++;
            if (r >= 252 || g >= 252 || b >= 252) clprgb++;
        }
    }
    for (i = 0; i < 256; i++) {
        cum += h->bins_y[i];
        double frac = (double)cum / (double)h->total_px;
        if (!got50 && frac >= 0.50) { p50 = i; got50 = 1; }
        if (!got95 && frac >= 0.95) { p95 = i; got95 = 1; }
        if (!got995 && frac >= 0.995) { p995 = i; got995 = 1; }
    }
    h->mean_y = (double)sum_y / (double)h->total_px;
    h->p50_y = p50;
    h->p95_y = p95;
    h->p99_5_y = p995;
    h->shadow_pct = 100.0 * (double)sh / (double)h->total_px;
    h->clip_y_pct = 100.0 * (double)clpy / (double)h->total_px;
    h->clip_rgb_pct = 100.0 * (double)clprgb / (double)h->total_px;
    /* Gamma-encoded LV approximation: ~2.2 exponent between stops and luma values */
    {
        double v_cur = (p995 < 4.0) ? 4.0 : p995;
        double ev = 2.2 * log2(242.0 / v_cur);
        if (ev > 4.0) ev = 4.0;
        if (ev < -4.0) ev = -4.0;
        h->ettr_ev_delta = ev;
    }
}

/* ---------------- 3D LUT (.cube) & Built-in Film/Cine Presets ---------------- */
void nx7_lut_free(nx7_lut3d_t *lut)
{
    if (!lut) return;
    free(lut->data);
    free(lut->data_u8);
    lut->data = NULL;
    lut->data_u8 = NULL;
    lut->size = 0;
}

static int nx7_lut_build_u8(nx7_lut3d_t *lut)
{
    size_t i, total;
    if (!lut || !lut->data || lut->size < 2) return -1;
    total = (size_t)lut->size * (size_t)lut->size * (size_t)lut->size * 3U;
    free(lut->data_u8);
    lut->data_u8 = (uint8_t *)malloc(total);
    if (!lut->data_u8) return -1;
    for (i = 0; i < total; i++) {
        float v = clamp_01(lut->data[i]);
        lut->data_u8[i] = clamp_u8((int)(v * 255.0f + 0.5f));
    }
    return 0;
}

static float lut_scurve_k(float x, float amt)
{
    x = clamp_01(x);
    float s = x * x * (3.0f - 2.0f * x);
    return clamp_01(x * (1.0f - amt) + s * amt);
}

static float lut_scurve(float x)
{
    return lut_scurve_k(x, 0.55f);
}

int nx7_lut_builtin(nx7_lut3d_t *lut, const char *name)
{
    const int N = 17;
    int r, g, b;
    memset(lut, 0, sizeof *lut);
    lut->data = (float *)malloc((size_t)N * N * N * 3 * sizeof(float));
    if (!lut->data) return -1;
    lut->size = N;
    snprintf(lut->name, sizeof lut->name, "%s", name && *name ? name : "rec709");

    for (b = 0; b < N; b++) {
        float fb = (float)b / (float)(N - 1);
        for (g = 0; g < N; g++) {
            float fg = (float)g / (float)(N - 1);
            for (r = 0; r < N; r++) {
                float fr = (float)r / (float)(N - 1);
                float lum = 0.299f * fr + 0.587f * fg + 0.114f * fb;
                float sh = 1.0f - lum;
                float cr = fr - lum, cg = fg - lum, cb = fb - lum;
                float or_ = fr, og = fg, ob = fb;

                if (!strcasecmp(lut->name, "rec709")) {
                    or_ = lut_scurve(fr); og = lut_scurve(fg); ob = lut_scurve(fb);
                } else if (!strcasecmp(lut->name, "chrome") || !strcasecmp(lut->name, "fuji_classic_chrome")) {
                    float amt = !strcasecmp(lut->name, "fuji_classic_chrome") ? 0.70f : 0.65f;
                    or_ = clamp_01(lum + cr * 0.78f);
                    og = clamp_01(lum + cg * 0.88f);
                    ob = clamp_01(lum + cb * 0.92f + sh * 0.03f);
                    or_ = lut_scurve_k(or_, amt);
                    og = lut_scurve_k(og, amt);
                    ob = lut_scurve_k(ob, amt);
                } else if (!strcasecmp(lut->name, "cine")) {
                    or_ = clamp_01(fr + lum * 0.06f - sh * 0.04f);
                    og = clamp_01(fg + sh * 0.02f);
                    ob = clamp_01(fb + sh * 0.07f - lum * 0.05f);
                } else if (!strcasecmp(lut->name, "portra")) {
                    or_ = clamp_01(fr * 1.04f + 0.02f);
                    og = clamp_01(fg * 1.00f + 0.01f);
                    ob = clamp_01(fb * 0.94f + 0.02f);
                } else if (!strcasecmp(lut->name, "tri-x")) {
                    float ml = clamp_01(0.32f * fr + 0.56f * fg + 0.12f * fb);
                    float c = ml * ml * (3.0f - 2.0f * ml);
                    or_ = og = ob = clamp_01(0.02f + c * 0.96f);
                } else if (!strcasecmp(lut->name, "lumix_blockbuster")) {
                    /* Panasonic Dramatic BlockBuster-S: deep cinema teal shadows + amber-orange highlights */
                    float sat = 1.08f;
                    or_ = clamp_01(lum + cr * sat + lum * 0.08f - sh * 0.055f);
                    og = clamp_01(lum + cg * sat + lum * 0.02f + sh * 0.015f);
                    ob = clamp_01(lum + cb * sat + sh * 0.085f - lum * 0.065f);
                    or_ = lut_scurve_k(or_, 0.72f);
                    og = lut_scurve_k(og, 0.72f);
                    ob = lut_scurve_k(ob, 0.72f);
                } else if (!strcasecmp(lut->name, "lumix_smoky")) {
                    /* Panasonic Smoky Color-S: matte charcoal blacks, soft highlight rolloff, slate blues */
                    or_ = clamp_01(0.045f + (lum + cr * 0.80f) * 0.89f + sh * 0.005f - lum * 0.01f);
                    og = clamp_01(0.045f + (lum + cg * 0.82f) * 0.89f + sh * 0.012f);
                    ob = clamp_01(0.050f + (lum + cb * 0.88f) * 0.88f + sh * 0.030f - lum * 0.015f);
                } else if (!strcasecmp(lut->name, "lumix_bloom")) {
                    /* Panasonic Bloom: airy dynamic lift, glowing clean whites, subtle cool-rose veil */
                    or_ = clamp_01(0.03f + (lum + cr * 0.94f) * 0.95f + lum * 0.025f);
                    og = clamp_01(0.03f + (lum + cg * 0.94f) * 0.95f + lum * 0.012f);
                    ob = clamp_01(0.03f + (lum + cb * 0.96f) * 0.95f + lum * 0.022f);
                } else if (!strcasecmp(lut->name, "lumix_backlight")) {
                    /* Panasonic Backlight-N: softened mid contrast & golden sunlit highlight veil */
                    or_ = clamp_01(0.035f + (lum + cr * 0.92f) * 0.91f + lum * 0.045f);
                    og = clamp_01(0.032f + (lum + cg * 0.90f) * 0.90f + lum * 0.025f);
                    ob = clamp_01(0.028f + (lum + cb * 0.86f) * 0.88f - lum * 0.020f);
                } else if (!strcasecmp(lut->name, "lumix_nisebeni")) {
                    /* Panasonic Nisebeni: crimson-vermilion shadow tint + deep tuned emerald greens */
                    or_ = clamp_01(lum + cr * 0.96f + sh * 0.050f);
                    og = clamp_01(lum + cg * 1.06f - sh * 0.012f);
                    ob = clamp_01(lum + cb * 0.86f - sh * 0.018f - lum * 0.010f);
                    or_ = lut_scurve_k(or_, 0.68f);
                    og = lut_scurve_k(og, 0.68f);
                    ob = lut_scurve_k(ob, 0.68f);
                } else if (!strcasecmp(lut->name, "lumix_classic_neo")) {
                    /* Panasonic L.ClassicNeo: 70s/80s nostalgic ivory highlights & gentle cyan shadows */
                    or_ = clamp_01(0.020f + (lum + cr * 0.86f) * 0.94f + lum * 0.030f - sh * 0.015f);
                    og = clamp_01(0.020f + (lum + cg * 0.86f) * 0.94f + lum * 0.015f);
                    ob = clamp_01(0.022f + (lum + cb * 0.88f) * 0.92f + sh * 0.025f - lum * 0.025f);
                } else if (!strcasecmp(lut->name, "lumix_mono_d")) {
                    /* Panasonic L.Monochrome D: high-impact monochrome with deep blacks */
                    float ml = clamp_01(0.34f * fr + 0.54f * fg + 0.12f * fb);
                    or_ = og = ob = lut_scurve_k(clamp_01((ml - 0.02f) * 1.03f), 0.82f);
                } else if (!strcasecmp(lut->name, "fuji_classic_neg")) {
                    /* Fujifilm Classic Neg: amber highlights, green-cyan shadows, crisp micro-contrast */
                    or_ = clamp_01(lum + cr * 0.94f + lum * 0.038f - sh * 0.022f);
                    og = clamp_01(lum + cg * 0.92f + lum * 0.012f + sh * 0.024f);
                    ob = clamp_01(lum + cb * 0.88f + sh * 0.032f - lum * 0.038f);
                    or_ = lut_scurve_k(or_, 0.75f);
                    og = lut_scurve_k(og, 0.75f);
                    ob = lut_scurve_k(ob, 0.75f);
                } else if (!strcasecmp(lut->name, "fuji_velvia")) {
                    /* Fujifilm Velvia: vivid slide-film saturation and punchy contrast */
                    or_ = lut_scurve_k(clamp_01(lum + cr * 1.28f), 0.70f);
                    og = lut_scurve_k(clamp_01(lum + cg * 1.26f), 0.70f);
                    ob = lut_scurve_k(clamp_01(lum + cb * 1.24f), 0.70f);
                } else if (!strcasecmp(lut->name, "fuji_eterna")) {
                    /* Fujifilm Eterna Cinema: gentle saturation & soft dynamic range roll-off */
                    or_ = clamp_01(0.040f + (lum + cr * 0.72f) * 0.91f);
                    og = clamp_01(0.040f + (lum + cg * 0.74f) * 0.91f);
                    ob = clamp_01(0.042f + (lum + cb * 0.76f) * 0.91f + sh * 0.010f);
                } else if (!strcasecmp(lut->name, "fuji_nostalgic_neg")) {
                    /* Fujifilm Nostalgic Neg: rich amber highlights & creamy deep tonal density */
                    or_ = clamp_01(0.018f + (lum + cr * 0.96f) * 0.95f + lum * 0.045f);
                    og = clamp_01(0.016f + (lum + cg * 0.92f) * 0.94f + lum * 0.022f);
                    ob = clamp_01(0.020f + (lum + cb * 0.90f) * 0.92f + sh * 0.018f - lum * 0.032f);
                    or_ = lut_scurve_k(or_, 0.50f);
                    og = lut_scurve_k(og, 0.50f);
                    ob = lut_scurve_k(ob, 0.50f);
                } else if (!strcasecmp(lut->name, "fuji_reala_ace")) {
                    /* Fujifilm Reala Ace: clean faithful color with modern punch */
                    or_ = lut_scurve_k(clamp_01(lum + cr * 1.05f), 0.62f);
                    og = lut_scurve_k(clamp_01(lum + cg * 1.05f), 0.62f);
                    ob = lut_scurve_k(clamp_01(lum + cb * 1.05f), 0.62f);
                } else if (!strcasecmp(lut->name, "fuji_acros")) {
                    /* Fujifilm Acros: smooth grain-friendly B&W with red-filter sky separation */
                    float ml = clamp_01(0.38f * fr + 0.52f * fg + 0.10f * fb);
                    or_ = og = ob = lut_scurve_k(ml, 0.60f);
                }
                size_t idx = ((size_t)(b * N + g) * N + r) * 3;
                lut->data[idx + 0] = clamp_01(or_);
                lut->data[idx + 1] = clamp_01(og);
                lut->data[idx + 2] = clamp_01(ob);
            }
        }
    }
    if (nx7_lut_build_u8(lut) < 0) { nx7_lut_free(lut); return -1; }
    return 0;
}

int nx7_lut_load_cube(nx7_lut3d_t *lut, const char *path)
{
    FILE *f;
    char line[256];
    int size = 0;
    size_t count = 0, expect = 0;

    if (!path || !*path) return -1;
    if (!strncmp(path, "builtin:", 8)) return nx7_lut_builtin(lut, path + 8);

    memset(lut, 0, sizeof *lut);
    f = fopen(path, "r");
    if (!f) return -1;
    snprintf(lut->name, sizeof lut->name, "%s", strrchr(path, '/') ? strrchr(path, '/') + 1 : path);

    while (fgets(line, sizeof line, f)) {
        char *s = line;
        while (*s == ' ' || *s == '\t') s++;
        if (*s == 0 || *s == '#' || *s == '\n' || *s == '\r') continue;
        if (!strncmp(s, "LUT_3D_SIZE", 11)) {
            size = atoi(s + 11);
            if (size < 2 || size > 65) { fclose(f); nx7_lut_free(lut); return -1; }
            expect = (size_t)size * (size_t)size * (size_t)size;
            lut->size = size;
            lut->data = (float *)malloc(expect * 3 * sizeof(float));
            if (!lut->data) { fclose(f); return -1; }
            continue;
        }
        if (!strncmp(s, "TITLE", 5) || !strncmp(s, "DOMAIN_", 7) || !strncmp(s, "LUT_1D_", 7))
            continue;
        float r, g, b;
        if (sscanf(s, "%f %f %f", &r, &g, &b) == 3) {
            if (!lut->data || count >= expect) continue;
            lut->data[count * 3 + 0] = clamp_01(r);
            lut->data[count * 3 + 1] = clamp_01(g);
            lut->data[count * 3 + 2] = clamp_01(b);
            count++;
        }
    }
    fclose(f);
    if (!lut->data || count != expect) { nx7_lut_free(lut); return -1; }
    if (nx7_lut_build_u8(lut) < 0) { nx7_lut_free(lut); return -1; }
    return 0;
}

static inline void lut_sample(const nx7_lut3d_t *lut, uint8_t ri, uint8_t gi, uint8_t bi,
                              uint8_t *ro, uint8_t *go, uint8_t *bo)
{
    int N = lut->size;
    int nm1 = N - 1;
    uint32_t sx = ((uint32_t)ri * (uint32_t)nm1 * 256U) / 255U;
    uint32_t sy = ((uint32_t)gi * (uint32_t)nm1 * 256U) / 255U;
    uint32_t sz = ((uint32_t)bi * (uint32_t)nm1 * 256U) / 255U;
    int x0 = (int)(sx >> 8), y0 = (int)(sy >> 8), z0 = (int)(sz >> 8);
    int x1 = (x0 + 1 < N) ? x0 + 1 : x0;
    int y1 = (y0 + 1 < N) ? y0 + 1 : y0;
    int z1 = (z0 + 1 < N) ? z0 + 1 : z0;
    uint32_t fx = sx & 0xFFU, fy = sy & 0xFFU, fz = sz & 0xFFU;
    uint32_t fx1 = 256U - fx, fy1 = 256U - fy, fz1 = 256U - fz;
    const uint8_t *du = lut->data_u8;
    size_t i000 = ((size_t)(z0 * N + y0) * N + x0) * 3;
    size_t i100 = ((size_t)(z0 * N + y0) * N + x1) * 3;
    size_t i010 = ((size_t)(z0 * N + y1) * N + x0) * 3;
    size_t i110 = ((size_t)(z0 * N + y1) * N + x1) * 3;
    size_t i001 = ((size_t)(z1 * N + y0) * N + x0) * 3;
    size_t i101 = ((size_t)(z1 * N + y0) * N + x1) * 3;
    size_t i011 = ((size_t)(z1 * N + y1) * N + x0) * 3;
    size_t i111 = ((size_t)(z1 * N + y1) * N + x1) * 3;

    if (du) {
        int ch;
        uint8_t *out[3] = { ro, go, bo };
        for (ch = 0; ch < 3; ch++) {
            uint32_t c00 = (uint32_t)du[i000 + ch] * fx1 + (uint32_t)du[i100 + ch] * fx;
            uint32_t c10 = (uint32_t)du[i010 + ch] * fx1 + (uint32_t)du[i110 + ch] * fx;
            uint32_t c01 = (uint32_t)du[i001 + ch] * fx1 + (uint32_t)du[i101 + ch] * fx;
            uint32_t c11 = (uint32_t)du[i011 + ch] * fx1 + (uint32_t)du[i111 + ch] * fx;
            uint32_t c0  = (c00 * fy1 + c10 * fy + 128U) >> 8;
            uint32_t c1  = (c01 * fy1 + c11 * fy + 128U) >> 8;
            uint32_t v   = (c0 * fz1 + c1 * fz + 32768U) >> 16;
            *out[ch] = (uint8_t)(v > 255U ? 255U : v);
        }
    } else {
        const float *d = lut->data;
        float fxf = (float)fx * (1.0f / 256.0f), fyf = (float)fy * (1.0f / 256.0f), fzf = (float)fz * (1.0f / 256.0f);
        int ch;
        uint8_t *out[3] = { ro, go, bo };
        for (ch = 0; ch < 3; ch++) {
            float c00 = d[i000 + ch] * (1.0f - fxf) + d[i100 + ch] * fxf;
            float c10 = d[i010 + ch] * (1.0f - fxf) + d[i110 + ch] * fxf;
            float c01 = d[i001 + ch] * (1.0f - fxf) + d[i101 + ch] * fxf;
            float c11 = d[i011 + ch] * (1.0f - fxf) + d[i111 + ch] * fxf;
            float c0 = c00 * (1.0f - fyf) + c10 * fyf;
            float c1 = c01 * (1.0f - fyf) + c11 * fyf;
            float v = c0 * (1.0f - fzf) + c1 * fzf;
            *out[ch] = clamp_u8((int)(v * 255.0f + 0.5f));
        }
    }
}

void nx7_lut_apply_rgb(const nx7_lut3d_t *lut, uint8_t *rgb, size_t npixels)
{
    size_t i;
    if (!lut || (!lut->data_u8 && !lut->data) || lut->size < 2) return;
    for (i = 0; i < npixels; i++) {
        uint8_t *p = rgb + i * 3;
        lut_sample(lut, p[0], p[1], p[2], &p[0], &p[1], &p[2]);
    }
}

/* ---------------- Scopes & Overlays Renderer (ARGB8888) ---------------- */
static inline uint32_t argb_px(uint8_t a, uint8_t r, uint8_t g, uint8_t b)
{
    return ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static void falsecolor_ire(uint8_t y, uint8_t *r, uint8_t *g, uint8_t *b)
{
    /* Industry-standard 12-band cinema false color map (Purple=clip black -> Blue -> Gray -> Green 45 -> Pink 55 -> Yellow -> Red >=98 IRE) */
    if (y <= 10)       { *r = 95;  *g = 0;   *b = 140; } /* crushed shadows */
    else if (y <= 32)  { *r = 25;  *g = 75;  *b = 220; } /* deep shadows */
    else if (y <= 58)  { *r = 50;  *g = 180; *b = 220; } /* shadow transition */
    else if (y <= 106) { *r = y;   *g = y;   *b = y;   } /* neutral midtone gray */
    else if (y <= 122) { *r = 45;  *g = 210; *b = 65;  } /* 18% middle gray (~42-48 IRE) */
    else if (y <= 145) { *r = 240; *g = 155; *b = 180; } /* skin tones (~52-58 IRE) */
    else if (y <= 212) { *r = y;   *g = y;   *b = y;   } /* clean highlights */
    else if (y <= 238) { *r = 245; *g = 215; *b = 35;  } /* high key warning (~85-93 IRE) */
    else               { *r = 245; *g = 35;  *b = 35;  } /* highlight clipping (>=94 IRE) */
}

int nx7_render_scope(const nx7_lv_frame_t *f, nx7_scope_mode_t mode, int param,
                     const nx7_lut3d_t *lut, uint32_t *argb_out, int out_w, int out_h)
{
    int x, y;
    int fw = f->width, fh = f->height;
    int is_nv16 = (f->fmt == NX7_LV_NV16);

    if (!f || !f->y || !f->uv || !argb_out || out_w <= 0 || out_h <= 0) return -1;

    if (mode == NX7_SCOPE_WAVEFORM || mode == NX7_SCOPE_PARADE) {
        int col, row;
        uint16_t *acc_y = NULL, *acc_r = NULL, *acc_g = NULL, *acc_b = NULL;
        memset(argb_out, 0, (size_t)out_w * (size_t)out_h * sizeof(uint32_t));
        /* Translucent dark scope background + 25/50/75/100 IRE graticules */
        for (row = 0; row < out_h; row++) {
            uint32_t bg = (row == out_h / 4 || row == out_h / 2 || row == (3 * out_h) / 4)
                          ? argb_px(210, 58, 72, 86) : argb_px(185, 10, 14, 19);
            for (col = 0; col < out_w; col++) argb_out[row * out_w + col] = bg;
        }
        if (mode == NX7_SCOPE_WAVEFORM) {
            acc_y = (uint16_t *)calloc((size_t)out_w * out_h, sizeof(uint16_t));
            if (!acc_y) return -1;
            for (y = 0; y < fh; y += 2) {
                const uint8_t *yp = f->y + (size_t)y * fw;
                for (x = 0; x < fw; x++) {
                    int ox = (x * out_w) / fw;
                    int oy = out_h - 1 - ((yp[x] * (out_h - 1)) / 255);
                    if (ox >= 0 && ox < out_w && oy >= 0 && oy < out_h && acc_y[oy * out_w + ox] < 65535)
                        acc_y[oy * out_w + ox]++;
                }
            }
            for (row = 0; row < out_h; row++) {
                for (col = 0; col < out_w; col++) {
                    uint16_t c = acc_y[row * out_w + col];
                    if (c) {
                        int g = 110 + (c * 24);
                        int r = c > 4 ? 120 + (c * 14) : 40;
                        int b = 90 + (c * 16);
                        argb_out[row * out_w + col] = argb_px(240, clamp_u8(r), clamp_u8(g), clamp_u8(b));
                    }
                }
            }
            free(acc_y);
        } else {
            int third = out_w / 3;
            acc_r = (uint16_t *)calloc((size_t)out_w * out_h, sizeof(uint16_t));
            acc_g = (uint16_t *)calloc((size_t)out_w * out_h, sizeof(uint16_t));
            acc_b = (uint16_t *)calloc((size_t)out_w * out_h, sizeof(uint16_t));
            if (!acc_r || !acc_g || !acc_b) { free(acc_r); free(acc_g); free(acc_b); return -1; }
            for (y = 0; y < fh; y += 2) {
                const uint8_t *yp = f->y + (size_t)y * fw;
                const uint8_t *uvp = f->uv + (size_t)(is_nv16 ? y : (y >> 1)) * fw;
                for (x = 0; x < fw; x += 2) {
                    uint8_t r, g, b;
                    yuv_to_rgb(yp[x], uvp[x], uvp[x + 1], &r, &g, &b);
                    int ox0 = (x * (third - 2)) / fw;
                    int oy_r = out_h - 1 - ((r * (out_h - 1)) / 255);
                    int oy_g = out_h - 1 - ((g * (out_h - 1)) / 255);
                    int oy_b = out_h - 1 - ((b * (out_h - 1)) / 255);
                    acc_r[oy_r * out_w + ox0]++;
                    acc_g[oy_g * out_w + third + ox0]++;
                    acc_b[oy_b * out_w + 2 * third + ox0]++;
                }
            }
            for (row = 0; row < out_h; row++) {
                for (col = 0; col < out_w; col++) {
                    size_t i = (size_t)row * out_w + col;
                    if (acc_r[i]) argb_out[i] = argb_px(240, clamp_u8(150 + acc_r[i] * 25), 55, 55);
                    else if (acc_g[i]) argb_out[i] = argb_px(240, 55, clamp_u8(150 + acc_g[i] * 25), 75);
                    else if (acc_b[i]) argb_out[i] = argb_px(240, 65, 130, clamp_u8(165 + acc_b[i] * 25));
                }
            }
            free(acc_r); free(acc_g); free(acc_b);
        }
        return 0;
    }

    if (mode == NX7_SCOPE_HISTOGRAM) {
        nx7_hist_t h;
        uint32_t maxb = 1;
        int i, col, row;
        nx7_lv_hist(f, &h);
        for (i = 2; i < 254; i++) if (h.bins_y[i] > maxb) maxb = h.bins_y[i];
        for (row = 0; row < out_h; row++) {
            for (col = 0; col < out_w; col++) {
                int bin = (col * 255) / (out_w > 1 ? out_w - 1 : 1);
                int bh = (int)((h.bins_y[bin] * (uint64_t)(out_h - 4)) / maxb);
                if (bh > out_h - 2) bh = out_h - 2;
                int from_bot = out_h - 1 - row;
                if (from_bot <= bh)
                    argb_out[row * out_w + col] = (bin >= 248) ? argb_px(230, 245, 70, 70)
                                                               : argb_px(225, 40, 215, 240);
                else
                    argb_out[row * out_w + col] = argb_px(180, 12, 16, 22);
            }
        }
        return 0;
    }

    /* Full-frame per-pixel overlay modes: False Color, Zebra, Focus Peaking, Monitor LUT */
    int thresh = param > 0 ? param : 95;
    uint64_t pk_sum = 0;
    uint32_t pk_cnt = 0;
    for (y = 0; y < out_h; y++) {
        int fy = (y * fh) / out_h;
        const uint8_t *yp = f->y + (size_t)fy * fw;
        const uint8_t *yp_u = (fy > 0) ? yp - fw : yp;
        const uint8_t *yp_d = (fy + 1 < fh) ? yp + fw : yp;
        const uint8_t *uvp = f->uv + (size_t)(is_nv16 ? fy : (fy >> 1)) * fw;
        for (x = 0; x < out_w; x++) {
            int fx = (x * fw) / out_w;
            int uvx = fx & ~1;
            uint8_t yy = yp[fx];
            if (mode == NX7_SCOPE_FALSECOLOR) {
                uint8_t r, g, b;
                falsecolor_ire(yy, &r, &g, &b);
                argb_out[y * out_w + x] = argb_px(210, r, g, b);
            } else if (mode == NX7_SCOPE_ZEBRA) {
                int ire = (yy * 100) / 255;
                if (ire >= thresh && ((x + y) & 7) < 4)
                    argb_out[y * out_w + x] = argb_px(235, 250, 50, 50);
                else
                    argb_out[y * out_w + x] = argb_px(0, 0, 0, 0);
            } else if (mode == NX7_SCOPE_PEAKING) {
                int xl = fx > 0 ? fx - 1 : fx;
                int xr = fx + 1 < fw ? fx + 1 : fx;
                int gx = (yp_u[xr] + 2 * yp[xr] + yp_d[xr]) - (yp_u[xl] + 2 * yp[xl] + yp_d[xl]);
                int gy = (yp_d[xl] + 2 * yp_d[fx] + yp_d[xr]) - (yp_u[xl] + 2 * yp_u[fx] + yp_u[xr]);
                int mag = abs(gx) + abs(gy);
                int edge_th = param > 0 ? param : 180;
                if (fx >= fw / 4 && fx <= (3 * fw) / 4 && fy >= fh / 4 && fy <= (3 * fh) / 4) {
                    pk_sum += (uint64_t)mag;
                    pk_cnt++;
                }
                if (mag >= edge_th * 2)
                    argb_out[y * out_w + x] = argb_px(245, 255, 42, 133);   /* Peak focal-plane core: hot magenta */
                else if (mag >= edge_th)
                    argb_out[y * out_w + x] = argb_px(220, 34, 240, 210);   /* Sharp edge band: cyan */
                else
                    argb_out[y * out_w + x] = argb_px(0, 0, 0, 0);
            } else if (mode == NX7_SCOPE_LUT) {
                uint8_t r, g, b;
                yuv_to_rgb(yy, uvp[uvx], uvp[uvx + 1], &r, &g, &b);
                if (lut && lut->data) lut_sample(lut, r, g, b, &r, &g, &b);
                argb_out[y * out_w + x] = argb_px(255, r, g, b);
            }
        }
    }
    /* Bottom-center Live Focus Sharpness Gauge + Peak-Hold Marker for NX7_SCOPE_PEAKING */
    if (mode == NX7_SCOPE_PEAKING && out_w >= 320 && out_h >= 240) {
        static int peak_pct = 0;
        int avg_mag = pk_cnt ? (int)(pk_sum / pk_cnt) : 0;
        int pct = (avg_mag * 100) / 140;
        if (pct > 100) pct = 100;
        if (pct < 0) pct = 0;
        if (pct >= peak_pct) peak_pct = pct;
        else if (peak_pct > 0) peak_pct--;
        int gx = (out_w - 280) / 2, gy = out_h - 26, gw = 280, gh = 16;
        int fill_w = ((gw - 8) * pct) / 100;
        int pk_x = gx + 4 + ((gw - 8) * peak_pct) / 100;
        int by, bx;
        for (by = 0; by < gh; by++) {
            for (bx = 0; bx < gw; bx++) {
                int border = (by == 0 || by == gh - 1 || bx == 0 || bx == gw - 1);
                if (border) {
                    argb_out[(gy + by) * out_w + (gx + bx)] = argb_px(230, 51, 199, 244);
                } else if (by >= 3 && by <= gh - 4 && bx >= 4 && bx < 4 + fill_w) {
                    int pos = bx - 4;
                    int r_c = (pos < 136) ? (34 + (pos * 211) / 136) : 255;
                    int g_c = (pos < 136) ? (240 - (pos * 74) / 136) : (166 - ((pos - 136) * 124) / 136);
                    int b_c = (pos < 136) ? (210 - (pos * 175) / 136) : (35 + ((pos - 136) * 98) / 136);
                    argb_out[(gy + by) * out_w + (gx + bx)] = argb_px(240, clamp_u8(r_c), clamp_u8(g_c), clamp_u8(b_c));
                } else {
                    argb_out[(gy + by) * out_w + (gx + bx)] = argb_px(210, 14, 18, 26);
                }
            }
        }
        if (pk_x >= gx + 2 && pk_x < gx + gw - 3) {
            for (by = 2; by < gh - 2; by++) {
                argb_out[(gy + by) * out_w + pk_x] = argb_px(255, 255, 255, 255);
                argb_out[(gy + by) * out_w + pk_x + 1] = argb_px(255, 255, 255, 255);
            }
        }
    }
    return 0;
}

void nx7_argb_premultiply(uint32_t *argb, size_t npixels)
{
    size_t i;
    if (!argb) return;
    for (i = 0; i < npixels; i++) {
        uint32_t p = argb[i];
        uint32_t a = p >> 24;
        if (a == 255U) continue;
        if (a == 0U) {
            argb[i] = 0U;
            continue;
        }
        uint32_t r = (((p >> 16) & 0xFFU) * a + 127U) / 255U;
        uint32_t g = (((p >> 8)  & 0xFFU) * a + 127U) / 255U;
        uint32_t b = ((p         & 0xFFU) * a + 127U) / 255U;
        argb[i] = (a << 24) | (r << 16) | (g << 8) | b;
    }
}

int nx7_write_ppm_rgb(const char *path, const uint8_t *rgb, int w, int h)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    size_t sz = (size_t)w * (size_t)h * 3;
    int ok = (fwrite(rgb, 1, sz, f) == sz) ? 0 : -1;
    fclose(f);
    return ok;
}

int nx7_write_ppm_argb(const char *path, const uint32_t *argb, int w, int h)
{
    size_t i, npix = (size_t)w * (size_t)h;
    uint8_t *rgb = (uint8_t *)malloc(npix * 3);
    int r;
    if (!rgb) return -1;
    for (i = 0; i < npix; i++) {
        uint32_t p = argb[i];
        uint8_t a = (uint8_t)(p >> 24);
        /* Premultiply over dark slate (12, 16, 22) for readable verification output */
        rgb[i * 3 + 0] = (uint8_t)(((uint32_t)((p >> 16) & 0xFF) * a + 12 * (255 - a)) / 255);
        rgb[i * 3 + 1] = (uint8_t)(((uint32_t)((p >> 8)  & 0xFF) * a + 16 * (255 - a)) / 255);
        rgb[i * 3 + 2] = (uint8_t)(((uint32_t)(p & 0xFF)         * a + 22 * (255 - a)) / 255);
    }
    r = nx7_write_ppm_rgb(path, rgb, w, h);
    free(rgb);
    return r;
}

/* ---------------- Compact Pure-C Baseline JPEG Encoder (YCbCr 4:4:4 blocks) ---------------- */
/* Minimal public-domain / clean-room standard ITU-T.81 baseline encoder (zero deps, fits static 7h-vision). */
static const uint8_t STD_Q_LUM[64] = {
    16,11,10,16,24,40,51,61, 12,12,14,19,26,58,60,55, 14,13,16,24,40,57,69,56, 14,17,22,29,51,87,80,62,
    18,22,37,56,68,109,103,77, 24,35,55,64,81,104,113,92, 49,64,78,87,103,121,120,101, 72,92,95,98,112,100,103,99
};
static const uint8_t STD_Q_CHR[64] = {
    17,18,24,47,99,99,99,99, 18,21,26,66,99,99,99,99, 24,26,56,99,99,99,99,99, 47,66,99,99,99,99,99,99,
    99,99,99,99,99,99,99,99, 99,99,99,99,99,99,99,99, 99,99,99,99,99,99,99,99, 99,99,99,99,99,99,99,99
};
static const uint8_t ZIGZAG[64] = {
     0, 1, 5, 6,14,15,27,28,  2, 4, 7,13,16,26,29,42,  3, 8,12,17,25,30,41,43,  9,11,18,24,31,40,44,53,
    10,19,23,32,39,45,52,54, 20,22,33,38,46,51,55,60, 21,34,37,47,50,56,59,61, 35,36,48,49,57,58,62,63
};
static const uint8_t DC_LUM_NRC[17] = {0,0,1,5,1,1,1,1,1,1,0,0,0,0,0,0,0};
static const uint8_t DC_LUM_VAL[12] = {0,1,2,3,4,5,6,7,8,9,10,11};
static const uint8_t AC_LUM_NRC[17] = {0,0,2,1,3,3,2,4,3,5,5,4,4,0,0,1,0x7d};
static const uint8_t AC_LUM_VAL[162] = {
    0x01,0x02,0x03,0x00,0x04,0x11,0x05,0x12,0x21,0x31,0x41,0x06,0x13,0x51,0x61,0x07,0x22,0x71,0x14,0x32,
    0x81,0x91,0xa1,0x08,0x23,0x42,0xb1,0xc1,0x15,0x52,0xd1,0xf0,0x24,0x33,0x62,0x72,0x82,0x09,0x0a,0x16,
    0x17,0x18,0x19,0x1a,0x25,0x26,0x27,0x28,0x29,0x2a,0x34,0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,
    0x46,0x47,0x48,0x49,0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,0x69,
    0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x83,0x84,0x85,0x86,0x87,0x88,0x89,0x8a,0x92,0x93,0x94,
    0x95,0x96,0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,
    0xb7,0xb8,0xb9,0xba,0xc2,0xc3,0xc4,0xc5,0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,
    0xd9,0xda,0xe1,0xe2,0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf1,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,
    0xf9,0xfa
};
static const uint8_t DC_CHR_NRC[17] = {0,0,3,1,1,1,1,1,1,1,1,1,0,0,0,0,0};
static const uint8_t DC_CHR_VAL[12] = {0,1,2,3,4,5,6,7,8,9,10,11};
static const uint8_t AC_CHR_NRC[17] = {0,0,2,1,2,4,4,3,4,7,5,4,4,0,1,2,0x77};
static const uint8_t AC_CHR_VAL[162] = {
    0x00,0x01,0x02,0x03,0x11,0x04,0x05,0x21,0x31,0x06,0x12,0x41,0x51,0x07,0x61,0x71,0x13,0x22,0x32,0x81,
    0x08,0x14,0x42,0x91,0xa1,0xb1,0xc1,0x09,0x23,0x33,0x52,0xf0,0x15,0x62,0x72,0xd1,0x0a,0x16,0x24,0x34,
    0xe1,0x25,0xf1,0x17,0x18,0x19,0x1a,0x26,0x27,0x28,0x29,0x2a,0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,
    0x45,0x46,0x47,0x48,0x49,0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,
    0x69,0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x82,0x83,0x84,0x85,0x86,0x87,0x88,0x89,0x8a,0x92,
    0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,
    0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,0xc4,0xc5,0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,
    0xd7,0xd8,0xd9,0xda,0xe2,0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,
    0xf9,0xfa
};

typedef struct { uint16_t code; uint8_t len; } huff_sym_t;
typedef struct {
    uint8_t *buf;
    size_t len, cap;
    uint32_t bitbuf;
    int bitcnt;
    int oom;
} jbw_t;

static void jbw_put(jbw_t *j, uint8_t b)
{
    if (j->oom) return;
    if (j->len >= j->cap) {
        size_t ncap = j->cap ? j->cap * 2 : 65536;
        uint8_t *nb = (uint8_t *)realloc(j->buf, ncap);
        if (!nb) { j->oom = 1; return; }
        j->buf = nb; j->cap = ncap;
    }
    j->buf[j->len++] = b;
}

static void jbw_put_bits(jbw_t *j, uint32_t bits, int nbits)
{
    j->bitbuf = (j->bitbuf << nbits) | (bits & ((1U << nbits) - 1U));
    j->bitcnt += nbits;
    while (j->bitcnt >= 8) {
        uint8_t byte = (uint8_t)(j->bitbuf >> (j->bitcnt - 8));
        j->bitcnt -= 8;
        jbw_put(j, byte);
        if (byte == 0xFF) jbw_put(j, 0x00);
    }
}

static void huff_build(const uint8_t *nrc, const uint8_t *val, huff_sym_t *tbl)
{
    int i, k, p = 0;
    uint16_t code = 0;
    for (k = 1; k <= 16; k++) {
        for (i = 0; i < nrc[k]; i++) {
            uint8_t v = val[p++];
            tbl[v].code = code++;
            tbl[v].len = (uint8_t)k;
        }
        code <<= 1;
    }
}

static void fdct_8x8(float *data)
{
    int i;
    for (i = 0; i < 8; i++) {
        float *r = data + i * 8;
        float t0 = r[0] + r[7], t7 = r[0] - r[7];
        float t1 = r[1] + r[6], t6 = r[1] - r[6];
        float t2 = r[2] + r[5], t5 = r[2] - r[5];
        float t3 = r[3] + r[4], t4 = r[3] - r[4];
        float t10 = t0 + t3, t13 = t0 - t3, t11 = t1 + t2, t12 = t1 - t2;
        r[0] = t10 + t11; r[4] = t10 - t11;
        float z1 = (t12 + t13) * 0.707106781f;
        r[2] = t13 + z1; r[6] = t13 - z1;
        t10 = t4 + t5; t11 = t5 + t6; t12 = t6 + t7;
        float z5 = (t10 - t12) * 0.382683433f;
        float z2 = 0.541196100f * t10 + z5;
        float z4 = 1.306562965f * t12 + z5;
        float z3 = t11 * 0.707106781f;
        float z11 = t7 + z3, z13 = t7 - z3;
        r[5] = z13 + z2; r[3] = z13 - z2; r[1] = z11 + z4; r[7] = z11 - z4;
    }
    for (i = 0; i < 8; i++) {
        float *c = data + i;
        float t0 = c[0*8] + c[7*8], t7 = c[0*8] - c[7*8];
        float t1 = c[1*8] + c[6*8], t6 = c[1*8] - c[6*8];
        float t2 = c[2*8] + c[5*8], t5 = c[2*8] - c[5*8];
        float t3 = c[3*8] + c[4*8], t4 = c[3*8] - c[4*8];
        float t10 = t0 + t3, t13 = t0 - t3, t11 = t1 + t2, t12 = t1 - t2;
        c[0*8] = t10 + t11; c[4*8] = t10 - t11;
        float z1 = (t12 + t13) * 0.707106781f;
        c[2*8] = t13 + z1; c[6*8] = t13 - z1;
        t10 = t4 + t5; t11 = t5 + t6; t12 = t6 + t7;
        float z5 = (t10 - t12) * 0.382683433f;
        float z2 = 0.541196100f * t10 + z5;
        float z4 = 1.306562965f * t12 + z5;
        float z3 = t11 * 0.707106781f;
        float z11 = t7 + z3, z13 = t7 - z3;
        c[5*8] = z13 + z2; c[3*8] = z13 - z2; c[1*8] = z11 + z4; c[7*8] = z11 - z4;
    }
}

static int j_bitsize(int v)
{
    int a = v < 0 ? -v : v, n = 0;
    while (a > 0) { a >>= 1; n++; }
    return n;
}

static void j_encode_du(jbw_t *j, float *cdu, const float *fdtbl, const huff_sym_t *dc, const huff_sym_t *ac, int *prev_dc)
{
    int i, du[64];
    fdct_8x8(cdu);
    for (i = 0; i < 64; i++) {
        float q = cdu[i] * fdtbl[i];
        du[ZIGZAG[i]] = (int)(q >= 0 ? q + 0.5f : q - 0.5f);
    }
    int diff = du[0] - *prev_dc;
    if (diff > 2047) diff = 2047;
    if (diff < -2047) diff = -2047;
    *prev_dc = du[0];
    if (diff == 0) {
        jbw_put_bits(j, dc[0].code, dc[0].len);
    } else {
        int b = j_bitsize(diff);
        if (b > 11) b = 11;
        uint32_t bits = (uint32_t)(diff < 0 ? diff + (1 << b) - 1 : diff);
        jbw_put_bits(j, dc[b].code, dc[b].len);
        jbw_put_bits(j, bits, b);
    }
    for (i = 1; i < 64; i++) {
        if (du[i] > 1023) du[i] = 1023;
        if (du[i] < -1023) du[i] = -1023;
    }
    int end0pos = 63;
    while (end0pos > 0 && du[end0pos] == 0) end0pos--;
    if (end0pos == 0) { jbw_put_bits(j, ac[0].code, ac[0].len); return; }
    for (i = 1; i <= end0pos; i++) {
        int start = i;
        while (du[i] == 0 && i <= end0pos) i++;
        int z = i - start;
        while (z >= 16) { jbw_put_bits(j, ac[0xF0].code, ac[0xF0].len); z -= 16; }
        int b = j_bitsize(du[i]);
        if (b > 10) b = 10;
        uint32_t bits = (uint32_t)(du[i] < 0 ? du[i] + (1 << b) - 1 : du[i]);
        int sym = (z << 4) | b;
        if (ac[sym].len > 0) {
            jbw_put_bits(j, ac[sym].code, ac[sym].len);
            jbw_put_bits(j, bits, b);
        }
    }
    if (end0pos != 63) jbw_put_bits(j, ac[0].code, ac[0].len);
}

static int encode_jpeg_mem_common(const uint8_t *rgb, const nx7_lv_frame_t *lv, int w, int h, int quality,
                                  uint8_t **out_buf, size_t *out_len)
{
    static const float AAN[8] = {1.0f,1.387039845f,1.306562965f,1.175875602f,1.0f,0.785694958f,0.541196100f,0.275899379f};
    uint8_t qy[64], qc[64];
    float fqy[64], fqc[64];
    huff_sym_t dcy[12], acy[256], dcc[12], acc[256];
    jbw_t j = {0};
    int qscale, i, x, y, by, bx;
    int prev_y = 0, prev_cb = 0, prev_cr = 0;

    if (quality < 10) quality = 10;
    if (quality > 100) quality = 100;
    qscale = quality < 50 ? 5000 / quality : 200 - quality * 2;
    for (i = 0; i < 64; i++) {
        int vy = (STD_Q_LUM[i] * qscale + 50) / 100;
        int vc = (STD_Q_CHR[i] * qscale + 50) / 100;
        qy[ZIGZAG[i]] = (uint8_t)(vy < 1 ? 1 : (vy > 255 ? 255 : vy));
        qc[ZIGZAG[i]] = (uint8_t)(vc < 1 ? 1 : (vc > 255 ? 255 : vc));
    }
    for (y = 0; y < 8; y++) for (x = 0; x < 8; x++) {
        int idx = y * 8 + x;
        float denom = 8.0f * AAN[y] * AAN[x];
        fqy[idx] = 1.0f / (qy[ZIGZAG[idx]] * denom);
        fqc[idx] = 1.0f / (qc[ZIGZAG[idx]] * denom);
    }
    memset(dcy, 0, sizeof dcy);
    memset(acy, 0, sizeof acy);
    memset(dcc, 0, sizeof dcc);
    memset(acc, 0, sizeof acc);
    huff_build(DC_LUM_NRC, DC_LUM_VAL, dcy);
    huff_build(AC_LUM_NRC, AC_LUM_VAL, acy);
    huff_build(DC_CHR_NRC, DC_CHR_VAL, dcc);
    huff_build(AC_CHR_NRC, AC_CHR_VAL, acc);

    /* SOI + APP0 + DQT + SOF0 + DHT + SOS */
    jbw_put(&j, 0xFF); jbw_put(&j, 0xD8);
    uint8_t app0[] = {0xFF,0xE0,0,16,'J','F','I','F',0,1,1,0,0,1,0,1,0,0};
    for (i = 0; i < (int)sizeof app0; i++) jbw_put(&j, app0[i]);
    jbw_put(&j, 0xFF); jbw_put(&j, 0xDB); jbw_put(&j, 0); jbw_put(&j, 132);
    jbw_put(&j, 0); for (i = 0; i < 64; i++) jbw_put(&j, qy[i]);
    jbw_put(&j, 1); for (i = 0; i < 64; i++) jbw_put(&j, qc[i]);
    uint8_t sof0[] = {0xFF,0xC0,0,17,8,(uint8_t)(h>>8),(uint8_t)h,(uint8_t)(w>>8),(uint8_t)w,3, 1,0x11,0, 2,0x11,1, 3,0x11,1};
    for (i = 0; i < (int)sizeof sof0; i++) jbw_put(&j, sof0[i]);

    #define PUT_DHT(cls, id, nrc, val, vlen) do { \
        jbw_put(&j, 0xFF); jbw_put(&j, 0xC4); \
        int tot = 3 + 16 + (vlen); jbw_put(&j, (uint8_t)(tot>>8)); jbw_put(&j, (uint8_t)tot); \
        jbw_put(&j, (uint8_t)(((cls)<<4)|(id))); \
        for (i=1;i<=16;i++) jbw_put(&j, nrc[i]); \
        for (i=0;i<(vlen);i++) jbw_put(&j, val[i]); \
    } while(0)
    PUT_DHT(0, 0, DC_LUM_NRC, DC_LUM_VAL, 12);
    PUT_DHT(1, 0, AC_LUM_NRC, AC_LUM_VAL, 162);
    PUT_DHT(0, 1, DC_CHR_NRC, DC_CHR_VAL, 12);
    PUT_DHT(1, 1, AC_CHR_NRC, AC_CHR_VAL, 162);
    #undef PUT_DHT

    uint8_t sos[] = {0xFF,0xDA,0,12,3, 1,0, 2,0x11, 3,0x11, 0,63,0};
    for (i = 0; i < (int)sizeof sos; i++) jbw_put(&j, sos[i]);

    for (by = 0; by < h; by += 8) {
        for (bx = 0; bx < w; bx += 8) {
            float ydu[64], cbdu[64], crdu[64];
            for (y = 0; y < 8; y++) {
                int sy = (by + y < h) ? by + y : h - 1;
                for (x = 0; x < 8; x++) {
                    int sx = (bx + x < w) ? bx + x : w - 1;
                    int di = y * 8 + x;
                    if (lv) {
                        int is_nv16 = (lv->fmt == NX7_LV_NV16);
                        int yy = lv->y[sy * w + sx];
                        const uint8_t *uv = lv->uv + (size_t)(is_nv16 ? sy : (sy >> 1)) * w + (sx & ~1);
                        ydu[di]  = (float)yy - 128.0f;
                        cbdu[di] = (float)uv[0] - 128.0f;
                        crdu[di] = (float)uv[1] - 128.0f;
                    } else {
                        const uint8_t *p = rgb + ((size_t)sy * w + sx) * 3;
                        float r = p[0], g = p[1], b = p[2];
                        ydu[di]  =  0.299f * r + 0.587f * g + 0.114f * b - 128.0f;
                        cbdu[di] = -0.16874f * r - 0.33126f * g + 0.5f * b;
                        crdu[di] =  0.5f * r - 0.41869f * g - 0.08131f * b;
                    }
                }
            }
            j_encode_du(&j, ydu,  fqy, &dcy[0], &acy[0], &prev_y);
            j_encode_du(&j, cbdu, fqc, &dcc[0], &acc[0], &prev_cb);
            j_encode_du(&j, crdu, fqc, &dcc[0], &acc[0], &prev_cr);
        }
    }
    if (j.bitcnt > 0) jbw_put_bits(&j, 0x7F, 8 - j.bitcnt);
    jbw_put(&j, 0xFF); jbw_put(&j, 0xD9);
    if (j.oom || !j.buf) { free(j.buf); return -1; }
    *out_buf = j.buf;
    *out_len = j.len;
    return 0;
}

int nx7_jpeg_encode_lv_mem(const nx7_lv_frame_t *f, int quality, uint8_t **out_buf, size_t *out_len)
{
    if (!f || !f->y || !f->uv || !out_buf || !out_len) return -1;
    return encode_jpeg_mem_common(NULL, f, f->width, f->height, quality, out_buf, out_len);
}

int nx7_jpeg_write_lv_file(const char *path, const nx7_lv_frame_t *f, int quality)
{
    uint8_t *buf = NULL;
    size_t len = 0;
    FILE *fp;
    if (nx7_jpeg_encode_lv_mem(f, quality, &buf, &len) < 0) return -1;
    fp = fopen(path, "wb");
    if (!fp) { free(buf); return -1; }
    int ok = (fwrite(buf, 1, len, fp) == len) ? 0 : -1;
    fclose(fp);
    free(buf);
    return ok;
}

int nx7_jpeg_write_file(const char *path, const uint8_t *rgb, int w, int h, int quality)
{
    uint8_t *buf = NULL;
    size_t len = 0;
    FILE *fp;
    if (!rgb || w <= 0 || h <= 0) return -1;
    if (encode_jpeg_mem_common(rgb, NULL, w, h, quality, &buf, &len) < 0) return -1;
    fp = fopen(path, "wb");
    if (!fp) { free(buf); return -1; }
    int ok = (fwrite(buf, 1, len, fp) == len) ? 0 : -1;
    fclose(fp);
    free(buf);
    return ok;
}
