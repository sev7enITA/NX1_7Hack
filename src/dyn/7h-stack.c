/*
 * 7h-stack - Streaming Computational Photography Engine for Samsung NX1 · 7Hack v1.0.0
 * Dynamically linked against the camera's own libjpeg.so.8 (LIBJPEG_8.0, v80) + glibc 2.13 via crt0-dyn.S.
 * Operates strictly SCANLINE-BY-SCANLINE (< 12 MB RAM even on 28 MP 6480x4320 NX1 JPEGs!).
 *
 * Subcommands:
 *   7h-stack composite <out.jpg> <in1.jpg> <in2.jpg> [...]       (Lighten max blend - Star Trails / Light Painting)
 *   7h-stack nd <out.jpg> <in1.jpg> <in2.jpg> [...]              (Live ND multi-frame exposure averaging)
 *   7h-stack gnd <horizon_pct> <feather_pct> <out.jpg> <bright.jpg> <dark.jpg>  (Digital Graduated ND)
 *   7h-stack astro <dark.jpg|none> <out.jpg> <light1.jpg> [...]  (Dark-frame subtraction + outlier-clipped mean)
 *   7h-stack focus-merge <out.jpg> <in1.jpg> <in2.jpg> [...]     (3x3 Laplacian focus-stack merge)
 *   7h-stack superres <scale> <out.jpg> <in1.jpg> <in2.jpg> [...]  (Sub-pixel burst Super-Resolution 1.0x/1.4x/2.0x)
 *   7h-stack lut <file.cube|builtin:name> <out.jpg> <in.jpg>     (3D LUT film simulation develop)
 *   7h-stack pano <xpan|219|square|portrait|story|wide> <out.jpg> <in.jpg> (Centered aspect copy)
 *   7h-stack recompress <none|low|med|high> <out.jpg> <in.jpg>   (Configurable JPEG quality & 4:4:4/4:2:2/4:2:0)
 */
#define _GNU_SOURCE
#include "nx7.h"
#include "nx7_lv.h"
#include "nx7_pano.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

/* Exact ABI layout verified by objdump on NX1 build/sysroot/usr/lib/libjpeg.so.8.0.2:
 *   JPEG_LIB_VERSION = 80
 *   sizeof(decompress) = 504, sizeof(compress) = 432 */
#define J_LIB_VER 80
#define J_DEC_SIZE 504
#define J_ENC_SIZE 432
#define JCS_RGB 2

typedef struct j_error {
    void (*error_exit)(void *);
    void (*emit_message)(void *, int);
    uint8_t private_data[248];
} j_err_t;

typedef struct {
    union {
        uint8_t raw[J_DEC_SIZE];
        struct {
            void *err;
            void *mem;
            void *progress;
            void *client_data;
            int is_decompressor;
            int global_state;
            void *src;
            unsigned int image_width;     /* +0x1c = 28 */
            unsigned int image_height;    /* +0x20 = 32 */
            int num_components;           /* +0x24 = 36 */
            int jpeg_color_space;         /* +0x28 = 40 */
            int out_color_space;          /* +0x2c = 44 */
            unsigned int scale_num;
            unsigned int scale_denom;
            uint8_t pad1[128 - 56];
            unsigned int output_width;    /* +0x80 = 128 */
            unsigned int output_height;   /* +0x84 = 132 */
            int out_color_components;     /* +0x88 = 136 */
            int output_components;        /* +0x8c = 140 */
            uint8_t pad2[156 - 144];
            unsigned int output_scanline; /* +0x9c = 156 */
        } f;
    } u;
} j_dec_t;

typedef struct {
    int component_id;      /* +0 */
    int component_index;   /* +4 */
    int h_samp_factor;     /* +8 */
    int v_samp_factor;     /* +12 */
    int quant_tbl_no;      /* +16 */
    int dc_tbl_no;         /* +20 */
    int ac_tbl_no;         /* +24 */
    uint8_t pad[88 - 28];  /* sizeof == 88 (0x58), verified on camera libjpeg.so.8.0.2 */
} j_comp_info_t;

typedef struct {
    union {
        uint8_t raw[J_ENC_SIZE];
        struct {
            void *err;
            void *mem;
            void *progress;
            void *client_data;
            int is_decompressor;
            int global_state;
            void *dest;
            unsigned int image_width;     /* +0x1c = 28 */
            unsigned int image_height;    /* +0x20 = 32 */
            int input_components;         /* +0x24 = 36 */
            int in_color_space;           /* +0x28 = 40 */
            uint8_t pad1[84 - 44];
            j_comp_info_t *comp_info;     /* +0x54 = 84 (verified objdump jpeg_set_colorspace) */
            uint8_t pad2[260 - 88];
            unsigned int next_scanline;   /* +0x104 = 260 */
        } f;
    } u;
} j_enc_t;

_Static_assert(sizeof(j_comp_info_t) == 88, "j_comp_info_t ABI stride must match libjpeg.so.8 (88B)");
_Static_assert(offsetof(j_enc_t, u.f.comp_info) == 84, "j_enc_t.comp_info offset must be 0x54 (84)");
_Static_assert(offsetof(j_enc_t, u.f.next_scanline) == 260, "j_enc_t.next_scanline offset must be 0x104 (260)");

void        *jpeg_std_error(j_err_t *err);
void         jpeg_CreateDecompress(j_dec_t *cinfo, int version, size_t structsize);
void         jpeg_stdio_src(j_dec_t *cinfo, FILE *infile);
int          jpeg_read_header(j_dec_t *cinfo, int require_image);
int          jpeg_start_decompress(j_dec_t *cinfo);
unsigned int jpeg_read_scanlines(j_dec_t *cinfo, uint8_t **scanlines, unsigned int max_lines);
int          jpeg_finish_decompress(j_dec_t *cinfo);
void         jpeg_destroy_decompress(j_dec_t *cinfo);

void         jpeg_CreateCompress(j_enc_t *cinfo, int version, size_t structsize);
void         jpeg_stdio_dest(j_enc_t *cinfo, FILE *outfile);
void         jpeg_set_defaults(j_enc_t *cinfo);
void         jpeg_set_quality(j_enc_t *cinfo, int quality, int force_baseline);
void         jpeg_start_compress(j_enc_t *cinfo, int write_all_tables);
void         jpeg_write_marker(j_enc_t *cinfo, int marker, const uint8_t *data, unsigned int length);
unsigned int jpeg_write_scanlines(j_enc_t *cinfo, uint8_t **scanlines, unsigned int num_lines);
void         jpeg_finish_compress(j_enc_t *cinfo);
void         jpeg_destroy_compress(j_enc_t *cinfo);

typedef struct {
    FILE *fp;
    j_dec_t dec;
    j_err_t jerr;
    int w, h;
} jreader_t;

typedef struct {
    FILE *fp;
    j_enc_t enc;
    j_err_t jerr;
    int w, h;
} jwriter_t;

static void jpeg_strict(void *info, int level)
{
    j_err_t *error = *(void **)info;
    if (level < 0) error->error_exit(info);
}

static int jr_open_scaled(jreader_t *jr, const char *path, int preview)
{
    memset(jr, 0, sizeof *jr);
    jr->fp = fopen(path, "rb");
    if (!jr->fp) { perror(path); return -1; }
    jr->dec.u.f.err = jpeg_std_error(&jr->jerr);
    jr->jerr.emit_message = jpeg_strict;
    jpeg_CreateDecompress(&jr->dec, J_LIB_VER, J_DEC_SIZE);
    jpeg_stdio_src(&jr->dec, jr->fp);
    jpeg_read_header(&jr->dec, 1);
    jr->dec.u.f.out_color_space = JCS_RGB;
    if (preview > 0) {
        unsigned int w = jr->dec.u.f.image_width;
        unsigned int h = jr->dec.u.f.image_height;
        unsigned int denom = 1;
        while (denom < 8 && (w > 960 * denom || h > 720 * denom)) denom *= 2;
        jr->dec.u.f.scale_num = 1;
        jr->dec.u.f.scale_denom = denom;
    } else if (preview == -2) {
        jr->dec.u.f.scale_num = 1;
        jr->dec.u.f.scale_denom = 2;
    }
    jpeg_start_decompress(&jr->dec);
    jr->w = (int)jr->dec.u.f.output_width;
    jr->h = (int)jr->dec.u.f.output_height;
    return 0;
}

static int jr_open(jreader_t *jr, const char *path)
{
    return jr_open_scaled(jr, path, 0);
}

static void jr_close(jreader_t *jr)
{
    if (jr->fp) {
        jpeg_finish_decompress(&jr->dec);
        jpeg_destroy_decompress(&jr->dec);
        fclose(jr->fp);
        jr->fp = NULL;
    }
}

static void jr_abort_close(jreader_t *jr)
{
    if (jr->fp) {
        jpeg_destroy_decompress(&jr->dec);
        fclose(jr->fp);
        jr->fp = NULL;
    }
}

static int jpeg_match_profile(const char *s, const char **name_out,
                                int *qual_out, int *hs_out, int *vs_out, const char **sub_out)
{
    if (!s || !*s) return -1;
    if (!strcasecmp(s, "none") || !strcasecmp(s, "nulla") || !strcasecmp(s, "zero")) {
        *name_out = "none"; *qual_out = 100; *hs_out = 1; *vs_out = 1; *sub_out = "444";
        return 0;
    }
    if (!strcasecmp(s, "low") || !strcasecmp(s, "bassa")) {
        *name_out = "low"; *qual_out = 96; *hs_out = 1; *vs_out = 1; *sub_out = "444";
        return 0;
    }
    if (!strcasecmp(s, "med") || !strcasecmp(s, "medium") || !strcasecmp(s, "media")) {
        *name_out = "med"; *qual_out = 88; *hs_out = 2; *vs_out = 1; *sub_out = "422";
        return 0;
    }
    if (!strcasecmp(s, "high") || !strcasecmp(s, "alta")) {
        *name_out = "high"; *qual_out = 75; *hs_out = 2; *vs_out = 2; *sub_out = "420";
        return 0;
    }
    return -1;
}

static int jpeg_resolve_profile(const char *override, const char **name_out,
                                  int *qual_out, int *hs_out, int *vs_out, const char **sub_out)
{
    if (override && *override) {
        return jpeg_match_profile(override, name_out, qual_out, hs_out, vs_out, sub_out);
    }
    const char *env = getenv("NX7_JPEG_COMP");
    if (env && *env && jpeg_match_profile(env, name_out, qual_out, hs_out, vs_out, sub_out) == 0) {
        return 0;
    }
    const char *base = getenv("SEVENH_D");
    if (!base || !*base) base = "/opt/usr/7hack";
    char cfg_path[256];
    snprintf(cfg_path, sizeof cfg_path, "%s/config/jpeg_comp", base);
    FILE *fp = fopen(cfg_path, "r");
    if (fp) {
        char buf[64] = {0};
        if (fscanf(fp, "%63s", buf) == 1) {
            if (jpeg_match_profile(buf, name_out, qual_out, hs_out, vs_out, sub_out) == 0) {
                fclose(fp);
                return 0;
            }
        }
        fclose(fp);
    }
    /* Default profile: Low compression (Q96 + 4:4:4 full chroma) */
    return jpeg_match_profile("low", name_out, qual_out, hs_out, vs_out, sub_out);
}

static int jw_open(jwriter_t *jw, const char *path, int w, int h, const char *profile_override)
{
    const char *pname = "low", *sub = "444";
    int qual = 96, hs = 1, vs = 1;
    if (jpeg_resolve_profile(profile_override, &pname, &qual, &hs, &vs, &sub) < 0) {
        fprintf(stderr, "7h-stack: unknown JPEG compression mode '%s'\n", profile_override ? profile_override : "");
        return -1;
    }
    memset(jw, 0, sizeof *jw);
    jw->fp = fopen(path, "wb");
    if (!jw->fp) { perror(path); return -1; }
    jw->enc.u.f.err = jpeg_std_error(&jw->jerr);
    jpeg_CreateCompress(&jw->enc, J_LIB_VER, J_ENC_SIZE);
    jpeg_stdio_dest(&jw->enc, jw->fp);
    jw->enc.u.f.image_width = (unsigned int)w;
    jw->enc.u.f.image_height = (unsigned int)h;
    jw->enc.u.f.input_components = 3;
    jw->enc.u.f.in_color_space = JCS_RGB;
    jpeg_set_defaults(&jw->enc);
    jpeg_set_quality(&jw->enc, qual, 1);
    /* Apply chroma subsampling directly without optimize_coding to stay 1-pass scanline streaming (<12 MB RAM) */
    if (jw->enc.u.f.comp_info) {
        jw->enc.u.f.comp_info[0].h_samp_factor = hs;
        jw->enc.u.f.comp_info[0].v_samp_factor = vs;
        jw->enc.u.f.comp_info[1].h_samp_factor = 1;
        jw->enc.u.f.comp_info[1].v_samp_factor = 1;
        jw->enc.u.f.comp_info[2].h_samp_factor = 1;
        jw->enc.u.f.comp_info[2].v_samp_factor = 1;
    }
    jpeg_start_compress(&jw->enc, 1);
    jw->w = w; jw->h = h;
    return 0;
}

static void jw_close(jwriter_t *jw)
{
    if (jw->fp) {
        jpeg_finish_compress(&jw->enc);
        jpeg_destroy_compress(&jw->enc);
        int failed = fflush(jw->fp) || ferror(jw->fp) || fsync(fileno(jw->fp));
        if (fclose(jw->fp)) failed = 1;
        if (failed) {
            fprintf(stderr, "JPEG write incomplete\n");
            exit(1);
        }
        jw->fp = NULL;
    }
}

static unsigned int exif_number(const uint8_t *p, int bytes, int little)
{
    unsigned int n = 0;
    for (int i = 0; i < bytes; i++)
        n = (n << 8) | p[little ? bytes - 1 - i : i];
    return n;
}

static int exif_orientation(const uint8_t *p, size_t size)
{
    if (size < 14 || memcmp(p, "Exif\0\0", 6)) return 0;
    p += 6;
    size -= 6;
    int little = !memcmp(p, "II", 2);
    if ((!little && memcmp(p, "MM", 2)) || exif_number(p + 2, 2, little) != 42) return 0;
    size_t off = exif_number(p + 4, 4, little);
    if (off > size - 2) return 0;
    unsigned int count = exif_number(p + off, 2, little);
    off += 2;
    for (unsigned int i = 0; i < count && size - off >= 12; i++, off += 12) {
        const uint8_t *entry = p + off;
        if (exif_number(entry, 2, little) == 0x112 &&
            exif_number(entry + 2, 2, little) == 3 && exif_number(entry + 4, 4, little) == 1) {
            unsigned int value = exif_number(entry + 8, 2, little);
            return value >= 1 && value <= 8 ? (int)value : 0;
        }
    }
    return 0;
}

static int jpeg_orientation(FILE *fp)
{
    if (fgetc(fp) != 0xff || fgetc(fp) != 0xd8) return 1;
    while (fgetc(fp) == 0xff) {
        int marker;
        do { marker = fgetc(fp); } while (marker == 0xff);
        if (marker == 0x00 || marker == 0xda || marker == 0xd9 || marker == EOF) break;
        if (marker == 0x01 || (marker >= 0xd0 && marker <= 0xd7)) continue;
        int hi = fgetc(fp), lo = fgetc(fp);
        if (hi < 0 || lo < 0 || hi * 256 + lo < 2) break;
        size_t len = hi * 256 + lo - 2;
        if (marker == 0xe1 && len >= 14) {
            uint8_t *payload = malloc(len);
            if (!payload) return 0;
            int o = fread(payload, 1, len, fp) == len ? exif_orientation(payload, len) : 0;
            free(payload);
            if (o) return o;
        } else if (fseek(fp, (long)len, SEEK_CUR)) {
            break;
        }
    }
    return 1;
}

static void pano_exif(jwriter_t *jw)
{
    /* IFD0: width, height, orientation=1, and ExifIFD with actual pixel dimensions. */
    uint8_t exif[] = {
        'E','x','i','f',0,0,'I','I',42,0,8,0,0,0,4,0,
        0,1,4,0,1,0,0,0,0,0,0,0,
        1,1,4,0,1,0,0,0,0,0,0,0,
        0x12,1,3,0,1,0,0,0,1,0,0,0,
        0x69,0x87,4,0,1,0,0,0,62,0,0,0,
        0,0,0,0,2,0,
        2,0xa0,4,0,1,0,0,0,0,0,0,0,
        3,0xa0,4,0,1,0,0,0,0,0,0,0,0,0,0,0
    };
    exif[24] = exif[78] = jw->w & 255;
    exif[25] = exif[79] = jw->w >> 8;
    exif[36] = exif[90] = jw->h & 255;
    exif[37] = exif[91] = jw->h >> 8;
    jpeg_write_marker(&jw->enc, 0xe1, exif, sizeof exif);
}

static int cmd_pano(const char *preset, const char *out, const char *in)
{
    int rw, rh;
    if (!nx7_pano_ratio(preset, &rw, &rh)) return 2;
    FILE *source = fopen(in, "rb");
    if (!source) return 1;
    int orientation = jpeg_orientation(source);
    fclose(source);
    jreader_t jr;
    if (!orientation || jr_open_scaled(&jr, in, -1) < 0) return 1;
    const int transpose = orientation >= 5;
    nx7_rect crop = nx7_center_rect(transpose ? jr.h : jr.w, transpose ? jr.w : jr.h, rw, rh);
    /* Social crops on rotated 28 MP JPEGs (>64 MiB buffer) fall back to half-resolution DCT decoding. */
    if (orientation != 1 && (unsigned long long)crop.w * (unsigned long long)crop.h * 3ULL > (64ULL * 1024 * 1024) &&
        strcmp(preset, "xpan") != 0 && strcmp(preset, "219") != 0) {
        jr_abort_close(&jr);
        if (jr_open_scaled(&jr, in, -2) < 0) return 1;
        crop = nx7_center_rect(transpose ? jr.h : jr.w, transpose ? jr.w : jr.h, rw, rh);
    }
    int x0, y0, x1, y1;
    nx7_encoded_pixel(orientation, jr.w, jr.h, crop.x, crop.y, &x0, &y0);
    nx7_encoded_pixel(orientation, jr.w, jr.h, crop.x + crop.w - 1, crop.y + crop.h - 1, &x1, &y1);
    const int left = x0 < x1 ? x0 : x1, top = y0 < y1 ? y0 : y1;
    const int stored_w = transpose ? crop.h : crop.w, stored_h = transpose ? crop.w : crop.h;
    const size_t stride = (size_t)stored_w * 3;
    /* Upright files stream. Rotated/mirrored files retain only the crop, bounded to 64 MiB. */
    if (!crop.w || !crop.h || (orientation != 1 && stride > (64U * 1024 * 1024) / stored_h)) {
        jr_abort_close(&jr);
        return 1;
    }
    uint8_t *row = malloc((size_t)jr.w * 3);
    uint8_t *pixels = orientation == 1 ? NULL : malloc(stride * stored_h);
    uint8_t *outrow = orientation == 1 ? NULL : malloc((size_t)crop.w * 3);
    jwriter_t jw;
    if (!row || (orientation != 1 && (!pixels || !outrow)) ||
        jw_open(&jw, out, crop.w, crop.h, NULL) < 0) {
        free(row); free(pixels); free(outrow);
        jr_abort_close(&jr);
        return 1;
    }
    pano_exif(&jw);
    for (int y = 0; y < jr.h; y++) {
        jpeg_read_scanlines(&jr.dec, &row, 1);
        if (y < top || y >= top + stored_h) continue;
        uint8_t *part = row + (size_t)left * 3;
        if (pixels)
            memcpy(pixels + (size_t)(y - top) * stride, part, stride);
        else
            jpeg_write_scanlines(&jw.enc, &part, 1);
    }
    jr_close(&jr);
    if (pixels) {
        for (int y = 0; y < crop.h; y++) {
            for (int x = 0; x < crop.w; x++) {
                int u, v;
                nx7_encoded_pixel(orientation, jr.w, jr.h, crop.x + x, crop.y + y, &u, &v);
                memcpy(outrow + x * 3, pixels + (size_t)(v - top) * stride + (u - left) * 3, 3);
            }
            jpeg_write_scanlines(&jw.enc, &outrow, 1);
        }
    }
    free(row); free(pixels); free(outrow);
    jpeg_finish_compress(&jw.enc);
    jpeg_destroy_compress(&jw.enc);
    int failed = fflush(jw.fp) || fsync(fileno(jw.fp));
    if (fclose(jw.fp)) failed = 1;
    if (failed) { perror(out); return 1; }
    printf("pano_ok width=%d height=%d orientation=1\n", crop.w, crop.h);
    return 0;
}

static inline uint8_t clamp8(int v) { return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v)); }

/* ---------- Mode 1: composite (Lighten max blend) / Mode 2: nd (Mean average) ---------- */
static int cmd_composite_or_nd(int is_nd, const char *outp, int nfiles, char **files)
{
    if (nfiles < 1 || nfiles > 32) {
        fprintf(stderr, "7h-stack: need 1..32 input JPEGs\n");
        return 2;
    }
    jreader_t *rds = (jreader_t *)calloc((size_t)nfiles, sizeof(jreader_t));
    if (!rds) return 1;
    int i, w = 0, h = 0, y;
    for (i = 0; i < nfiles; i++) {
        if (jr_open(&rds[i], files[i]) < 0) { while (--i >= 0) jr_close(&rds[i]); free(rds); return 1; }
        if (i == 0) { w = rds[0].w; h = rds[0].h; }
        if (rds[i].w != w || rds[i].h != h) {
            fprintf(stderr, "7h-stack: dimension mismatch on %s\n", files[i]);
            for (int k = 0; k <= i; k++) jr_abort_close(&rds[k]);
            free(rds); return 1;
        }
    }

    jwriter_t jw;
    if (jw_open(&jw, outp, w, h, NULL) < 0) {
        for (i = 0; i < nfiles; i++) jr_abort_close(&rds[i]);
        free(rds); return 1;
    }

    size_t rbytes = (size_t)w * 3;
    uint8_t *row_in = (uint8_t *)malloc(rbytes);
    uint8_t *row_out = (uint8_t *)malloc(rbytes);
    uint32_t *acc = is_nd ? (uint32_t *)malloc(rbytes * sizeof(uint32_t)) : NULL;
    if (!row_in || !row_out || (is_nd && !acc)) {
        free(row_in); free(row_out); free(acc); jw_close(&jw);
        for (i = 0; i < nfiles; i++) jr_abort_close(&rds[i]);
        free(rds);
        return 1;
    }

    for (y = 0; y < h; y++) {
        size_t x;
        if (is_nd) memset(acc, 0, rbytes * sizeof(uint32_t));
        else       memset(row_out, 0, rbytes);

        for (i = 0; i < nfiles; i++) {
            uint8_t *ptrs[1] = { row_in };
            jpeg_read_scanlines(&rds[i].dec, ptrs, 1);
            if (is_nd) {
                for (x = 0; x < rbytes; x++) acc[x] += row_in[x];
            } else {
                for (x = 0; x < rbytes; x++) if (row_in[x] > row_out[x]) row_out[x] = row_in[x];
            }
        }
        if (is_nd) {
            for (x = 0; x < rbytes; x++) row_out[x] = (uint8_t)((acc[x] + (uint32_t)(nfiles / 2)) / (uint32_t)nfiles);
        }
        uint8_t *optrs[1] = { row_out };
        jpeg_write_scanlines(&jw.enc, optrs, 1);
    }

    free(row_in); free(row_out); free(acc);
    jw_close(&jw);
    for (i = 0; i < nfiles; i++) jr_close(&rds[i]);
    free(rds);
    printf("%s_ok width=%d height=%d frames=%d out=%s\n", is_nd ? "nd" : "composite", w, h, nfiles, outp);
    return 0;
}

/* ---------- Mode 3: Live GND (Graduated Neutral Density smooth blend) ---------- */
static int cmd_gnd(double horizon_pct, double feather_pct, const char *outp, const char *brightp, const char *darkp)
{
    jreader_t rb, rd;
    if (jr_open(&rb, brightp) < 0) return 1;
    if (jr_open(&rd, darkp) < 0) { jr_abort_close(&rb); return 1; }
    if (rb.w != rd.w || rb.h != rd.h) {
        fprintf(stderr, "7h-stack gnd: dimension mismatch\n");
        jr_abort_close(&rb); jr_abort_close(&rd); return 1;
    }
    int w = rb.w, h = rb.h, y;
    jwriter_t jw;
    if (jw_open(&jw, outp, w, h, NULL) < 0) { jr_abort_close(&rb); jr_abort_close(&rd); return 1; }

    size_t rbytes = (size_t)w * 3;
    uint8_t *r_b = (uint8_t *)malloc(rbytes), *r_d = (uint8_t *)malloc(rbytes), *r_o = (uint8_t *)malloc(rbytes);
    if (!r_b || !r_d || !r_o) {
        free(r_b); free(r_d); free(r_o);
        jw_close(&jw); jr_abort_close(&rb); jr_abort_close(&rd);
        return 1;
    }
    double hy = (horizon_pct / 100.0) * h;
    double half_f = ((feather_pct < 2.0 ? 2.0 : feather_pct) / 100.0) * h * 0.5;

    for (y = 0; y < h; y++) {
        uint8_t *pb[1] = { r_b }, *pd[1] = { r_d }, *po[1] = { r_o };
        jpeg_read_scanlines(&rb.dec, pb, 1);
        jpeg_read_scanlines(&rd.dec, pd, 1);
        /* Top of frame (y < horizon) prefers dark sky frame; bottom keeps bright foreground */
        double t = ((double)y - (hy - half_f)) / (2.0 * half_f);
        if (t < 0.0) t = 0.0;
        if (t > 1.0) t = 1.0;
        double w_bright = t * t * (3.0 - 2.0 * t); /* cubic Hermite */
        int wb = (int)(w_bright * 256.0 + 0.5);
        int wd = 256 - wb;
        size_t x;
        for (x = 0; x < rbytes; x++)
            r_o[x] = (uint8_t)((r_b[x] * wb + r_d[x] * wd + 128) >> 8);
        jpeg_write_scanlines(&jw.enc, po, 1);
    }

    free(r_b); free(r_d); free(r_o);
    jw_close(&jw); jr_close(&rb); jr_close(&rd);
    printf("gnd_ok width=%d height=%d horizon=%.1f%% out=%s\n", w, h, horizon_pct, outp);
    return 0;
}

/* ---------- Mode 4: Astro Stack + Dark-Frame Subtraction + Clipped Mean ---------- */
static int cmd_astro(const char *darkp, const char *outp, int nlights, char **lights)
{
    int has_dark = (strcmp(darkp, "none") != 0);
    if (nlights < 1 || nlights > 24) {
        fprintf(stderr, "7h-stack astro: need 1..24 light frames\n");
        return 2;
    }
    jreader_t rdark;
    if (has_dark && jr_open(&rdark, darkp) < 0) return 1;

    jreader_t *rls = (jreader_t *)calloc((size_t)nlights, sizeof(jreader_t));
    if (!rls) { if (has_dark) jr_abort_close(&rdark); return 1; }
    int i, w = 0, h = 0, y;
    for (i = 0; i < nlights; i++) {
        if (jr_open(&rls[i], lights[i]) < 0) {
            while (--i >= 0) jr_abort_close(&rls[i]);
            free(rls);
            if (has_dark) jr_abort_close(&rdark);
            return 1;
        }
        if (i == 0) { w = rls[0].w; h = rls[0].h; }
        if (rls[i].w != w || rls[i].h != h || (has_dark && (rdark.w != w || rdark.h != h))) {
            fprintf(stderr, "7h-stack astro: dimension mismatch\n");
            for (int k = 0; k <= i; k++) jr_abort_close(&rls[k]);
            free(rls);
            if (has_dark) jr_abort_close(&rdark);
            return 1;
        }
    }

    jwriter_t jw;
    if (jw_open(&jw, outp, w, h, NULL) < 0) {
        for (i = 0; i < nlights; i++) jr_abort_close(&rls[i]);
        free(rls);
        if (has_dark) jr_abort_close(&rdark);
        return 1;
    }

    size_t rbytes = (size_t)w * 3;
    uint8_t *dark_row = has_dark ? (uint8_t *)malloc(rbytes) : NULL;
    uint8_t **rows = (uint8_t **)calloc((size_t)nlights, sizeof(uint8_t *));
    uint8_t *out_row = (uint8_t *)malloc(rbytes);
    int alloc_ok = (!has_dark || dark_row != NULL) && rows != NULL && out_row != NULL;
    if (alloc_ok) {
        for (i = 0; i < nlights; i++) {
            rows[i] = (uint8_t *)malloc(rbytes);
            if (!rows[i]) alloc_ok = 0;
        }
    }
    if (!alloc_ok) {
        if (rows) for (i = 0; i < nlights; i++) free(rows[i]);
        free(rows); free(out_row); free(dark_row);
        jw_close(&jw);
        for (i = 0; i < nlights; i++) jr_abort_close(&rls[i]);
        free(rls);
        if (has_dark) jr_abort_close(&rdark);
        return 1;
    }

    for (y = 0; y < h; y++) {
        if (has_dark) { uint8_t *pd[1] = { dark_row }; jpeg_read_scanlines(&rdark.dec, pd, 1); }
        for (i = 0; i < nlights; i++) { uint8_t *pl[1] = { rows[i] }; jpeg_read_scanlines(&rls[i].dec, pl, 1); }

        size_t x;
        for (x = 0; x < rbytes; x++) {
            int d = has_dark ? dark_row[x] : 0;
            if (nlights <= 2) {
                int sum = 0;
                for (i = 0; i < nlights; i++) { int v = (int)rows[i][x] - d; sum += (v > 0 ? v : 0); }
                out_row[x] = clamp8(sum / nlights);
            } else {
                /* Reject single brightest outlier (satellite trail / cosmic ray / hot pixel) */
                int sum = 0, mx = -1;
                for (i = 0; i < nlights; i++) {
                    int v = (int)rows[i][x] - d;
                    if (v < 0) v = 0;
                    sum += v;
                    if (v > mx) mx = v;
                }
                out_row[x] = clamp8((sum - mx + (nlights - 1) / 2) / (nlights - 1));
            }
        }
        uint8_t *po[1] = { out_row };
        jpeg_write_scanlines(&jw.enc, po, 1);
    }

    for (i = 0; i < nlights; i++) { free(rows[i]); jr_close(&rls[i]); }
    free(rows); free(rls); free(out_row); free(dark_row);
    jw_close(&jw);
    if (has_dark) jr_close(&rdark);
    printf("astro_ok width=%d height=%d lights=%d dark=%d out=%s\n", w, h, nlights, has_dark, outp);
    return 0;
}

/* ---------- Mode 5: In-Camera Focus-Stack Merge (3-row sliding Laplacian per frame) ---------- */
static inline int px_luma(const uint8_t *rgb, int x)
{
    const uint8_t *p = rgb + x * 3;
    return (p[0] * 77 + p[1] * 150 + p[2] * 29) >> 8;
}

static int cmd_focus_merge(const char *outp, int nfiles, char **files)
{
    if (nfiles < 2 || nfiles > 24) {
        fprintf(stderr, "7h-stack focus-merge: need 2..24 bracketed JPEGs\n");
        return 2;
    }
    jreader_t *rds = (jreader_t *)calloc((size_t)nfiles, sizeof(jreader_t));
    if (!rds) return 1;
    int i, w = 0, h = 0, y;
    for (i = 0; i < nfiles; i++) {
        if (jr_open(&rds[i], files[i]) < 0) { while (--i >= 0) jr_abort_close(&rds[i]); free(rds); return 1; }
        if (i == 0) { w = rds[0].w; h = rds[0].h; }
        else if (rds[i].w != w || rds[i].h != h) {
            for (int k = 0; k <= i; k++) jr_abort_close(&rds[k]);
            free(rds);
            return 1;
        }
    }
    jwriter_t jw;
    if (jw_open(&jw, outp, w, h, NULL) < 0) {
        for (i = 0; i < nfiles; i++) jr_abort_close(&rds[i]);
        free(rds);
        return 1;
    }

    size_t rbytes = (size_t)w * 3;
    /* 3-row ring [prev, cur, next] + 3-row Laplacian energy ring (eliminates single-pixel noise) */
    uint8_t **ring = (uint8_t **)calloc((size_t)nfiles * 3, sizeof(uint8_t *));
    int **lap = (int **)calloc((size_t)nfiles, sizeof(int *));
    uint8_t *out_row = (uint8_t *)malloc(rbytes);
    int alloc_ok = ring && lap && out_row;
    if (alloc_ok) {
        for (i = 0; i < nfiles * 3; i++) {
            ring[i] = (uint8_t *)malloc(rbytes);
            if (!ring[i]) alloc_ok = 0;
        }
        for (i = 0; i < nfiles; i++) {
            lap[i] = (int *)calloc((size_t)w, sizeof(int));
            if (!lap[i]) alloc_ok = 0;
        }
    }
    if (!alloc_ok) {
        if (ring) for (i = 0; i < nfiles * 3; i++) free(ring[i]);
        if (lap) for (i = 0; i < nfiles; i++) free(lap[i]);
        free(lap); free(ring); free(out_row);
        jw_close(&jw);
        for (i = 0; i < nfiles; i++) jr_abort_close(&rds[i]);
        free(rds);
        return 1;
    }

    /* Prime row 0 into slot 1 & 0 */
    for (i = 0; i < nfiles; i++) {
        uint8_t *p1[1] = { ring[i * 3 + 1] };
        jpeg_read_scanlines(&rds[i].dec, p1, 1);
        memcpy(ring[i * 3 + 0], ring[i * 3 + 1], rbytes);
    }

    for (y = 0; y < h; y++) {
        int x;
        for (i = 0; i < nfiles; i++) {
            if (y + 1 < h) {
                uint8_t *pnext[1] = { ring[i * 3 + 2] };
                jpeg_read_scanlines(&rds[i].dec, pnext, 1);
            } else {
                memcpy(ring[i * 3 + 2], ring[i * 3 + 1], rbytes);
            }
            const uint8_t *r0 = ring[i * 3 + 0];
            const uint8_t *r1 = ring[i * 3 + 1];
            const uint8_t *r2 = ring[i * 3 + 2];
            for (x = 0; x < w; x++) {
                int xl = x > 0 ? x - 1 : 0;
                int xr = x + 1 < w ? x + 1 : w - 1;
                lap[i][x] = abs(4 * px_luma(r1, x) - px_luma(r0, x) - px_luma(r2, x) - px_luma(r1, xl) - px_luma(r1, xr));
            }
        }
        for (x = 0; x < w; x++) {
            int xl = x > 0 ? x - 1 : 0;
            int xr = x + 1 < w ? x + 1 : w - 1;
            int best_i = 0;
            int best_sharp = -1;
            for (i = 0; i < nfiles; i++) {
                int energy = lap[i][xl] + 2 * lap[i][x] + lap[i][xr];
                if (energy > best_sharp) { best_sharp = energy; best_i = i; }
            }
            const uint8_t *src = ring[best_i * 3 + 1] + x * 3;
            out_row[x * 3 + 0] = src[0];
            out_row[x * 3 + 1] = src[1];
            out_row[x * 3 + 2] = src[2];
        }
        uint8_t *po[1] = { out_row };
        jpeg_write_scanlines(&jw.enc, po, 1);

        /* Rotate ring buffers for next row */
        for (i = 0; i < nfiles; i++) {
            uint8_t *tmp = ring[i * 3 + 0];
            ring[i * 3 + 0] = ring[i * 3 + 1];
            ring[i * 3 + 1] = ring[i * 3 + 2];
            ring[i * 3 + 2] = tmp;
        }
    }

    for (i = 0; i < nfiles * 3; i++) free(ring[i]);
    for (i = 0; i < nfiles; i++) free(lap[i]);
    free(lap); free(ring); free(out_row);
    jw_close(&jw);
    for (i = 0; i < nfiles; i++) jr_close(&rds[i]);
    free(rds);
    printf("focus_merge_ok width=%d height=%d frames=%d out=%s\n", w, h, nfiles, outp);
    return 0;
}

/* ---------- Mode 6: Streaming Sub-Pixel Super-Resolution (56MP / 112MP / 28MP Ultra-Clean) ---------- */
static double patch_sad(const uint8_t *p0, const uint8_t *pi, int pw, int ph, int margin, int sx, int sy, int stride)
{
    uint64_t sum = 0;
    uint32_t cnt = 0;
    int y, x;
    for (y = margin; y < ph - margin; y += stride) {
        const uint8_t *r0 = p0 + (size_t)y * (size_t)pw;
        const uint8_t *ri = pi + (size_t)(y + sy) * (size_t)pw;
        for (x = margin; x < pw - margin; x += stride) {
            int d = (int)r0[x] - (int)ri[x + sx];
            sum += (uint64_t)(d < 0 ? -d : d);
            cnt++;
        }
    }
    return cnt ? ((double)sum / (double)cnt) : 1e9;
}

static void sr_ensure_row(jreader_t *jr, uint8_t **ring_i, int ring_h, int w, int h, int *next_row, int target_row)
{
    (void)w;
    if (target_row < 0) target_row = 0;
    if (target_row >= h) target_row = h - 1;
    while (*next_row <= target_row && *next_row < h) {
        uint8_t *dst[1] = { ring_i[*next_row % ring_h] };
        jpeg_read_scanlines(&jr->dec, dst, 1);
        (*next_row)++;
    }
}

static void sr_sample_bilinear_q8(const uint8_t *r0, const uint8_t *r1, int x0, int x1,
                                  uint32_t fx, uint32_t fy, uint8_t out[3])
{
    uint32_t fx1 = 256U - fx;
    uint32_t fy1 = 256U - fy;
    uint32_t w00 = (fx1 * fy1) >> 8; /* sum of w00..w11 == 256 */
    uint32_t w10 = (fx  * fy1) >> 8;
    uint32_t w01 = (fx1 * fy)  >> 8;
    uint32_t w11 = 256U - w00 - w10 - w01;
    const uint8_t *p00 = r0 + (size_t)x0 * 3U;
    const uint8_t *p10 = r0 + (size_t)x1 * 3U;
    const uint8_t *p01 = r1 + (size_t)x0 * 3U;
    const uint8_t *p11 = r1 + (size_t)x1 * 3U;
    out[0] = (uint8_t)((p00[0] * w00 + p10[0] * w10 + p01[0] * w01 + p11[0] * w11 + 128U) >> 8);
    out[1] = (uint8_t)((p00[1] * w00 + p10[1] * w10 + p01[1] * w01 + p11[1] * w11 + 128U) >> 8);
    out[2] = (uint8_t)((p00[2] * w00 + p10[2] * w10 + p01[2] * w01 + p11[2] * w11 + 128U) >> 8);
}

static void sr_usm_write_row(jwriter_t *jw, const uint8_t *r0, const uint8_t *r1, const uint8_t *r2,
                             uint8_t *out, int out_w, int usm_q8)
{
    int x, ch;
    for (x = 0; x < out_w; x++) {
        int xl = x > 0 ? x - 1 : 0;
        int xr = x + 1 < out_w ? x + 1 : out_w - 1;
        for (ch = 0; ch < 3; ch++) {
            int cur = r1[x * 3 + ch];
            int blur = (4 * cur + 2 * (r0[x * 3 + ch] + r2[x * 3 + ch] + r1[xl * 3 + ch] + r1[xr * 3 + ch])
                        + r0[xl * 3 + ch] + r0[xr * 3 + ch] + r2[xl * 3 + ch] + r2[xr * 3 + ch]) >> 4;
            int det = cur - blur;
            if (det >= 4 || det <= -4) cur += (det * usm_q8) >> 8;
            out[x * 3 + ch] = clamp8(cur);
        }
    }
    {
        uint8_t *po[1] = { out };
        jpeg_write_scanlines(&jw->enc, po, 1);
    }
}

static int cmd_superres(double scale, const char *outp, int nfiles, char **files)
{
    if (scale < 1.0 || scale > 2.0 || nfiles < 2 || nfiles > 12) {
        fprintf(stderr, "7h-stack superres: scale must be 1.0..2.0 with 2..12 input JPEGs\n");
        return 2;
    }

    int w = 0, h = 0, i, pw = 0, ph = 0, px0 = 0, py0 = 0;
    uint8_t *patches[12] = {0};
    float dx[12] = {0}, dy[12] = {0};
    uint8_t *scan = NULL;

    /* Phase 1: centered 8-bit luma patch extraction (<= 256 KB/frame) + sub-pixel alignment */
    for (i = 0; i < nfiles; i++) {
        jreader_t jr;
        int y, x;
        if (jr_open(&jr, files[i]) < 0) {
            for (int k = 0; k < i; k++) free(patches[k]);
            free(scan);
            return 1;
        }
        if (i == 0) {
            w = jr.w; h = jr.h;
            pw = (w - 4 < 512) ? (w - 4) : 512;
            ph = (h - 4 < 512) ? (h - 4) : 512;
            if (pw < 24 || ph < 24) {
                fprintf(stderr, "7h-stack superres: image too small (%dx%d)\n", w, h);
                jr_abort_close(&jr);
                return 1;
            }
            px0 = (w - pw) / 2;
            py0 = (h - ph) / 2;
            scan = (uint8_t *)malloc((size_t)w * 3);
        } else if (jr.w != w || jr.h != h) {
            fprintf(stderr, "7h-stack superres: dimension mismatch on %s\n", files[i]);
            jr_abort_close(&jr);
            for (int k = 0; k < i; k++) free(patches[k]);
            free(scan);
            return 1;
        }
        patches[i] = (uint8_t *)malloc((size_t)pw * (size_t)ph);
        if (!scan || !patches[i]) {
            jr_abort_close(&jr);
            for (int k = 0; k <= i; k++) free(patches[k]);
            free(scan);
            return 1;
        }
        for (y = 0; y < py0 + ph; y++) {
            uint8_t *pt[1] = { scan };
            jpeg_read_scanlines(&jr.dec, pt, 1);
            if (y >= py0) {
                uint8_t *dst = patches[i] + (size_t)(y - py0) * (size_t)pw;
                const uint8_t *src = scan + (size_t)px0 * 3;
                for (x = 0; x < pw; x++)
                    dst[x] = (uint8_t)((src[x * 3 + 0] * 77 + src[x * 3 + 1] * 150 + src[x * 3 + 2] * 29) >> 8);
            }
        }
        jr_abort_close(&jr);
    }
    free(scan);

    {
        int max_shift = pw / 6;
        if (max_shift > 16) max_shift = 16;
        if (max_shift < 2) max_shift = 2;
        int margin = max_shift + 4;
        for (i = 1; i < nfiles; i++) {
            int cx = 0, cy = 0, bx = 0, by = 0, sx, sy;
            double best = 1e12;
            for (sy = -max_shift; sy <= max_shift; sy += 4) {
                for (sx = -max_shift; sx <= max_shift; sx += 4) {
                    double s = patch_sad(patches[0], patches[i], pw, ph, margin, sx, sy, 2);
                    if (s < best) { best = s; cx = sx; cy = sy; }
                }
            }
            best = 1e12;
            for (sy = cy - 3; sy <= cy + 3; sy++) {
                if (sy < -max_shift || sy > max_shift) continue;
                for (sx = cx - 3; sx <= cx + 3; sx++) {
                    if (sx < -max_shift || sx > max_shift) continue;
                    double s = patch_sad(patches[0], patches[i], pw, ph, margin, sx, sy, 1);
                    if (s < best) { best = s; bx = sx; by = sy; }
                }
            }
            double slx = patch_sad(patches[0], patches[i], pw, ph, margin, bx - 1, by, 1);
            double srx = patch_sad(patches[0], patches[i], pw, ph, margin, bx + 1, by, 1);
            double sly = patch_sad(patches[0], patches[i], pw, ph, margin, bx, by - 1, 1);
            double sry = patch_sad(patches[0], patches[i], pw, ph, margin, bx, by + 1, 1);
            double dx_sub = 0.0, dy_sub = 0.0;
            double dnx = slx - 2.0 * best + srx;
            double dny = sly - 2.0 * best + sry;
            if (dnx > 1e-6) { dx_sub = 0.5 * (slx - srx) / dnx; if (dx_sub < -0.5) dx_sub = -0.5; if (dx_sub > 0.5) dx_sub = 0.5; }
            if (dny > 1e-6) { dy_sub = 0.5 * (sly - sry) / dny; if (dy_sub < -0.5) dy_sub = -0.5; if (dy_sub > 0.5) dy_sub = 0.5; }
            dx[i] = (float)((double)bx + dx_sub);
            dy[i] = (float)((double)by + dy_sub);
            printf("align frame=%d dx=%+.2f dy=%+.2f sad=%.2f\n", i, dx[i], dy[i], best);
        }
    }
    for (i = 0; i < nfiles; i++) free(patches[i]);

    /* Phase 2: 4-row sliding-ring fixed-point Q8 streaming Super-Res + Ghost Guard + 3-row USM */
    const int RING_H = 4;
    int out_w = (int)(w * scale + 0.5);
    int out_h = (int)(h * scale + 0.5);
    if (out_w & 1) out_w++;
    if (out_h & 1) out_h++;

    jreader_t *rds = (jreader_t *)calloc((size_t)nfiles, sizeof(jreader_t));
    int *next_row = (int *)calloc((size_t)nfiles, sizeof(int));
    uint8_t **ring = (uint8_t **)calloc((size_t)nfiles * RING_H, sizeof(uint8_t *));
    uint8_t *sr_rows[3] = {0};
    uint8_t *out_row = (uint8_t *)malloc((size_t)out_w * 3);
    int *x0_tbl[12] = {0};
    int *x1_tbl[12] = {0};
    uint16_t *fx_tbl[12] = {0};
    jwriter_t jw;
    if (!rds || !next_row || !ring || !out_row) { free(rds); free(next_row); free(ring); free(out_row); return 1; }
    for (i = 0; i < nfiles; i++) {
        if (jr_open(&rds[i], files[i]) < 0) {
            for (int k = 0; k < i; k++) { jr_abort_close(&rds[k]); free(x0_tbl[k]); free(x1_tbl[k]); free(fx_tbl[k]); }
            free(rds); free(next_row); free(ring); free(out_row);
            return 1;
        }
        for (int r = 0; r < RING_H; r++) {
            ring[i * RING_H + r] = (uint8_t *)malloc((size_t)w * 3);
            if (!ring[i * RING_H + r]) {
                for (int k = 0; k <= i; k++) { jr_abort_close(&rds[k]); for (int rr = 0; rr < RING_H; rr++) free(ring[k * RING_H + rr]); free(x0_tbl[k]); free(x1_tbl[k]); free(fx_tbl[k]); }
                free(rds); free(next_row); free(ring); free(out_row);
                return 1;
            }
        }
        x0_tbl[i] = (int *)malloc((size_t)out_w * sizeof(int));
        x1_tbl[i] = (int *)malloc((size_t)out_w * sizeof(int));
        fx_tbl[i] = (uint16_t *)malloc((size_t)out_w * sizeof(uint16_t));
        if (!x0_tbl[i] || !x1_tbl[i] || !fx_tbl[i]) {
            for (int k = 0; k <= i; k++) { jr_abort_close(&rds[k]); for (int r = 0; r < RING_H; r++) free(ring[k * RING_H + r]); free(x0_tbl[k]); free(x1_tbl[k]); free(fx_tbl[k]); }
            free(rds); free(next_row); free(ring); free(out_row);
            return 1;
        }
        double inv_scale = 1.0 / scale;
        int ox_t;
        for (ox_t = 0; ox_t < out_w; ox_t++) {
            double fx = (double)ox_t * inv_scale + (double)dx[i];
            int ix = (int)floor(fx);
            int frac = (int)floor((fx - (double)ix) * 256.0 + 0.5);
            int ix1;
            if (frac >= 256) { ix++; frac -= 256; }
            if (frac < 0) frac = 0;
            if (ix < 0) { ix = 0; frac = 0; }
            if (ix >= w - 1) { ix = w - 1; ix1 = w - 1; frac = 0; }
            else ix1 = ix + 1;
            x0_tbl[i][ox_t] = ix;
            x1_tbl[i][ox_t] = ix1;
            fx_tbl[i][ox_t] = (uint16_t)frac;
        }
    }
    for (i = 0; i < 3; i++) sr_rows[i] = (uint8_t *)malloc((size_t)out_w * 3);
    if (!sr_rows[0] || !sr_rows[1] || !sr_rows[2] || jw_open(&jw, outp, out_w, out_h, NULL) < 0) {
        for (i = 0; i < nfiles; i++) { jr_abort_close(&rds[i]); for (int r = 0; r < RING_H; r++) free(ring[i * RING_H + r]); free(x0_tbl[i]); free(x1_tbl[i]); free(fx_tbl[i]); }
        for (i = 0; i < 3; i++) free(sr_rows[i]);
        free(rds); free(next_row); free(ring); free(out_row);
        return 1;
    }

    int usm_q8 = (scale <= 1.05) ? 90 : ((scale <= 1.50) ? 115 : 141);
    double inv_scale = 1.0 / scale;
    int oy, ox;
    for (oy = 0; oy < out_h; oy++) {
        double sy0 = (double)oy * inv_scale;
        uint8_t *dst_row = sr_rows[oy % 3];
        const uint8_t *r0_i[12], *r1_i[12];
        uint32_t fy_i[12];
        for (i = 0; i < nfiles; i++) {
            double sy = sy0 + (double)dy[i];
            int iy0 = (int)floor(sy);
            int frac_y = (int)floor((sy - (double)iy0) * 256.0 + 0.5);
            int iy1;
            if (frac_y >= 256) { iy0++; frac_y -= 256; }
            if (frac_y < 0) frac_y = 0;
            if (iy0 < 0) { iy0 = 0; frac_y = 0; }
            if (iy0 >= h - 1) { iy0 = h - 1; iy1 = h - 1; frac_y = 0; }
            else iy1 = iy0 + 1;
            sr_ensure_row(&rds[i], &ring[i * RING_H], RING_H, w, h, &next_row[i], iy1);
            r0_i[i] = ring[i * RING_H + (iy0 % RING_H)];
            r1_i[i] = ring[i * RING_H + (iy1 % RING_H)];
            fy_i[i] = (uint32_t)frac_y;
        }
        for (ox = 0; ox < out_w; ox++) {
            uint8_t ref[3];
            uint32_t acc0, acc1, acc2, wsum = 64U;
            sr_sample_bilinear_q8(r0_i[0], r1_i[0], x0_tbl[0][ox], x1_tbl[0][ox], fx_tbl[0][ox], fy_i[0], ref);
            acc0 = (uint32_t)ref[0] * 64U;
            acc1 = (uint32_t)ref[1] * 64U;
            acc2 = (uint32_t)ref[2] * 64U;
            for (i = 1; i < nfiles; i++) {
                uint8_t smp[3];
                int diff;
                uint32_t wt;
                sr_sample_bilinear_q8(r0_i[i], r1_i[i], x0_tbl[i][ox], x1_tbl[i][ox], fx_tbl[i][ox], fy_i[i], smp);
                diff = abs((int)smp[0] - (int)ref[0]) + abs((int)smp[1] - (int)ref[1]) + abs((int)smp[2] - (int)ref[2]);
                if (diff <= 36) wt = 64U;
                else if (diff >= 96) wt = 0U;
                else wt = (uint32_t)(((96 - diff) * 64 + 30) / 60);
                acc0 += wt * (uint32_t)smp[0];
                acc1 += wt * (uint32_t)smp[1];
                acc2 += wt * (uint32_t)smp[2];
                wsum += wt;
            }
            dst_row[ox * 3 + 0] = (uint8_t)((acc0 + (wsum >> 1)) / wsum);
            dst_row[ox * 3 + 1] = (uint8_t)((acc1 + (wsum >> 1)) / wsum);
            dst_row[ox * 3 + 2] = (uint8_t)((acc2 + (wsum >> 1)) / wsum);
        }
        if (oy == 1) {
            sr_usm_write_row(&jw, sr_rows[0], sr_rows[0], sr_rows[1], out_row, out_w, usm_q8);
        } else if (oy >= 2) {
            sr_usm_write_row(&jw, sr_rows[(oy - 2) % 3], sr_rows[(oy - 1) % 3], sr_rows[oy % 3], out_row, out_w, usm_q8);
        }
    }
    if (out_h == 1) {
        sr_usm_write_row(&jw, sr_rows[0], sr_rows[0], sr_rows[0], out_row, out_w, usm_q8);
    } else {
        sr_usm_write_row(&jw, sr_rows[(out_h - 2) % 3], sr_rows[(out_h - 1) % 3], sr_rows[(out_h - 1) % 3], out_row, out_w, usm_q8);
    }

    jw_close(&jw);
    for (i = 0; i < nfiles; i++) {
        jr_abort_close(&rds[i]);
        for (int r = 0; r < RING_H; r++) free(ring[i * RING_H + r]);
        free(x0_tbl[i]); free(x1_tbl[i]); free(fx_tbl[i]);
    }
    for (i = 0; i < 3; i++) free(sr_rows[i]);
    free(rds); free(next_row); free(ring); free(out_row);
    printf("superres_ok in=%dx%d out=%dx%d scale=%.2f frames=%d out=%s\n", w, h, out_w, out_h, scale, nfiles, outp);
    return 0;
}

/* ---------- Mode 6: Stills 3D-LUT / Film-Simulation Develop ---------- */
static int cmd_lut(const char *lutspec, const char *outp, const char *inp, int preview)
{
    nx7_lut3d_t lut;
    if (nx7_lut_load_cube(&lut, lutspec) < 0 && nx7_lut_builtin(&lut, lutspec) < 0) {
        fprintf(stderr, "7h-stack lut: cannot load LUT '%s'\n", lutspec);
        return 1;
    }
    jreader_t jr;
    if (jr_open_scaled(&jr, inp, preview) < 0) { nx7_lut_free(&lut); return 1; }
    jwriter_t jw;
    if (jw_open(&jw, outp, jr.w, jr.h, NULL) < 0) { jr_abort_close(&jr); nx7_lut_free(&lut); return 1; }

    size_t rbytes = (size_t)jr.w * 3;
    uint8_t *row = (uint8_t *)malloc(rbytes);
    if (!row) { jw_close(&jw); jr_abort_close(&jr); nx7_lut_free(&lut); return 1; }
    int y;
    for (y = 0; y < jr.h; y++) {
        uint8_t *p[1] = { row };
        jpeg_read_scanlines(&jr.dec, p, 1);
        nx7_lut_apply_rgb(&lut, row, (size_t)jr.w);
        jpeg_write_scanlines(&jw.enc, p, 1);
    }
    free(row);
    jw_close(&jw);
    jr_close(&jr);
    printf("lut_ok width=%d height=%d lut=%s out=%s\n", jr.w, jr.h, lut.name, outp);
    nx7_lut_free(&lut);
    return 0;
}

/* ---------- Mode 7: Streaming JPEG Recompression (none/low/med/high) ---------- */
static int cmd_recompress(const char *mode, const char *outp, const char *inp)
{
    const char *pname = NULL, *sub = NULL;
    int qual = 0, hs = 1, vs = 1;
    if (jpeg_resolve_profile(mode, &pname, &qual, &hs, &vs, &sub) < 0) {
        fprintf(stderr, "7h-stack recompress: invalid mode '%s' (use none|low|med|high)\n", mode);
        return 2;
    }
    jreader_t jr;
    if (jr_open(&jr, inp) < 0) return 1;
    jwriter_t jw;
    if (jw_open(&jw, outp, jr.w, jr.h, pname) < 0) {
        jr_abort_close(&jr);
        return 1;
    }
    size_t rbytes = (size_t)jr.w * 3;
    uint8_t *row = (uint8_t *)malloc(rbytes);
    if (!row) {
        jw_close(&jw);
        jr_abort_close(&jr);
        return 1;
    }
    for (int y = 0; y < jr.h; y++) {
        uint8_t *p[1] = { row };
        jpeg_read_scanlines(&jr.dec, p, 1);
        jpeg_write_scanlines(&jw.enc, p, 1);
    }
    free(row);
    jw_close(&jw);
    jr_close(&jr);
    printf("recompress_ok mode=%s q=%d sub=%s width=%d height=%d out=%s\n", pname, qual, sub, jr.w, jr.h, outp);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "7h-stack %s\nusage: 7h-stack composite|nd|gnd|astro|focus-merge|superres|lut|lut-preview|pano|recompress ...\n", NX7_VERSION);
        return 2;
    }
    if (!strcmp(argv[1], "composite") && argc >= 4)   return cmd_composite_or_nd(0, argv[2], argc - 3, argv + 3);
    if (!strcmp(argv[1], "nd") && argc >= 4)          return cmd_composite_or_nd(1, argv[2], argc - 3, argv + 3);
    if (!strcmp(argv[1], "gnd") && argc == 7)         return cmd_gnd(atof(argv[2]), atof(argv[3]), argv[4], argv[5], argv[6]);
    if (!strcmp(argv[1], "astro") && argc >= 5)       return cmd_astro(argv[2], argv[3], argc - 4, argv + 4);
    if (!strcmp(argv[1], "focus-merge") && argc >= 5) return cmd_focus_merge(argv[2], argc - 3, argv + 3);
    if (!strcmp(argv[1], "superres") && argc >= 6)    return cmd_superres(atof(argv[2]), argv[3], argc - 4, argv + 4);
    if (!strcmp(argv[1], "lut") && argc == 5)         return cmd_lut(argv[2], argv[3], argv[4], 0);
    if (!strcmp(argv[1], "lut-preview") && argc == 5) return cmd_lut(argv[2], argv[3], argv[4], 1);
    if (!strcmp(argv[1], "pano") && argc == 5)         return cmd_pano(argv[2], argv[3], argv[4]);
    if (!strcmp(argv[1], "recompress") && argc == 5)  return cmd_recompress(argv[2], argv[3], argv[4]);
    fprintf(stderr, "7h-stack: invalid command or arguments\n");
    return 2;
}
