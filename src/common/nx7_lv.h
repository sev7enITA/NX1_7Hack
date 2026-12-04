/*
 * nx7_lv.h - Live-View DP PPU tap (0x20830000), scopes, 3D LUTs (.cube) & pure-C JPEG encoder
 * for Samsung NX1 (DRIMe V, Tizen / glibc 2.13). Zero external dependencies.
 */
#ifndef NX7_LV_H
#define NX7_LV_H

#include <stddef.h>
#include <stdint.h>

#define NX7_LV_MAX_W 1280
#define NX7_LV_MAX_H 720
#define NX7_DP_PPU_PHYS 0x20830000UL

typedef enum {
    NX7_LV_NV12 = 1, /* Y plane (w*h) + interleaved UV plane (w * h/2) */
    NX7_LV_NV16 = 2  /* Y plane (w*h) + interleaved UV plane (w * h)   */
} nx7_lv_fmt_t;

typedef struct {
    int width;
    int height;
    nx7_lv_fmt_t fmt;
    uint32_t phys_y;
    uint32_t phys_c;
    uint8_t *y;   /* width * height */
    uint8_t *uv;  /* width * (fmt == NX7_LV_NV16 ? height : height/2) */
} nx7_lv_frame_t;

typedef struct {
    uint32_t bins_y[256];
    uint32_t bins_r[256];
    uint32_t bins_g[256];
    uint32_t bins_b[256];
    uint32_t total_px;
    double mean_y;
    double p50_y;
    double p95_y;
    double p99_5_y;
    double shadow_pct;    /* Y <= 8  */
    double clip_y_pct;    /* Y >= 250 */
    double clip_rgb_pct;  /* any R,G,B >= 252 */
    double ettr_ev_delta; /* stops to shift P99.5 to 242 (~95% IRE), clamped -4..+4 */
} nx7_hist_t;

typedef struct {
    int size;       /* 1..65 */
    float *data;    /* size^3 * 3 floats (R-fastest, then G, then B: idx = ((b*N + g)*N + r)*3) */
    uint8_t *data_u8; /* precomputed 0..255 LUT table for fast integer trilinear sampling */
    char name[64];
} nx7_lut3d_t;

typedef enum {
    NX7_SCOPE_WAVEFORM = 0,
    NX7_SCOPE_PARADE,
    NX7_SCOPE_FALSECOLOR,
    NX7_SCOPE_ZEBRA,
    NX7_SCOPE_PEAKING,
    NX7_SCOPE_LUT,
    NX7_SCOPE_HISTOGRAM
} nx7_scope_mode_t;

/* Decode DP PPU display registers into dimensions, Y/UV format and physical addresses.
 * Returns 0 if valid DDR addresses in [0x80000000, 0xC0000000), -1 otherwise. */
int  nx7_lv_decode_ppu(uint32_t mainctrl, uint32_t vpos, uint32_t y_pri, uint32_t y_sec,
                       uint32_t c_reg, int secondary, int *w_out, int *h_out,
                       nx7_lv_fmt_t *fmt_out, uint32_t *y_out, uint32_t *c_out);

/* Capture a single frame from SEVENH_LV_FILE (optional frame_index) or /dev/mem (O_RDONLY|O_SYNC).
 * Returns 0 on success, -1 on error. Caller must free via nx7_lv_free(). */
int  nx7_lv_grab(nx7_lv_frame_t *out, int secondary, int frame_index);
void nx7_lv_free(nx7_lv_frame_t *f);

/* Convert YUV pixel or full frame (BT.601 full-range clamp) -> RGB888 (3 bytes/px). */
void nx7_lv_to_rgb24(const nx7_lv_frame_t *f, uint8_t *rgb_out);

/* Histogram + Auto-ETTR headroom analysis. */
void nx7_lv_hist(const nx7_lv_frame_t *f, nx7_hist_t *h);

/* 3D LUT (.cube) loader & built-in presets ("rec709", "chrome", "cine", "portra", "tri-x"). */
int  nx7_lut_load_cube(nx7_lut3d_t *lut, const char *path);
int  nx7_lut_builtin(nx7_lut3d_t *lut, const char *name);
void nx7_lut_free(nx7_lut3d_t *lut);
void nx7_lut_apply_rgb(const nx7_lut3d_t *lut, uint8_t *rgb, size_t npixels);

/* Render scope/LUT into ARGB8888 canvas (Evas native endianness: 0xAARRGGBB on little-endian)
 * and convert ARGB8888 to RGB24 / write P6 PPM for verification & HUD overlays. */
int  nx7_render_scope(const nx7_lv_frame_t *f, nx7_scope_mode_t mode, int param,
                      const nx7_lut3d_t *lut, uint32_t *argb_out, int out_w, int out_h);
void nx7_argb_premultiply(uint32_t *argb, size_t npixels);
int  nx7_write_ppm_argb(const char *path, const uint32_t *argb, int w, int h);
int  nx7_write_ppm_rgb(const char *path, const uint8_t *rgb, int w, int h);

/* Compact baseline JPEG encoder (YCbCr 4:2:0 or grayscale, writes memory or file). */
int  nx7_jpeg_write_file(const char *path, const uint8_t *rgb, int w, int h, int quality);
int  nx7_jpeg_write_lv_file(const char *path, const nx7_lv_frame_t *f, int quality);
int  nx7_jpeg_encode_lv_mem(const nx7_lv_frame_t *f, int quality, uint8_t **out_buf, size_t *out_len);

#endif
