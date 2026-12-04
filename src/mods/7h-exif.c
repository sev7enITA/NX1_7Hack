/*
 * 7h-exif - Lossless Streaming JPEG APP1 EXIF GPS Geotagger & Orientation Patcher (7Hack v1.3.1)
 * Pure C, zero JPEG re-encoding, < 160 KB RAM (streams scan data without loading whole file).
 * Preserves 100% of existing EXIF tags, Thumbnail IFD1, and Samsung MakerNote!
 *
 * Usage:
 *   7h-exif gps <file.jpg> <lat_deg> <lon_deg> [alt_m=0]
 *   7h-exif vertical <file.jpg> [orientation=6]   (1=normal, 6=90 CW portrait, 8=270 CW)
 */
#define _GNU_SOURCE
#include "nx7.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HDR_MAX_BYTES 70000U

static void put16e(uint8_t *p, uint16_t v, int le)
{
    if (le) { p[0] = (uint8_t)(v & 0xFFU); p[1] = (uint8_t)(v >> 8); }
    else    { p[0] = (uint8_t)(v >> 8);    p[1] = (uint8_t)(v & 0xFFU); }
}

static void put32e(uint8_t *p, uint32_t v, int le)
{
    if (le) {
        p[0] = (uint8_t)(v & 0xFFU); p[1] = (uint8_t)((v >> 8) & 0xFFU);
        p[2] = (uint8_t)((v >> 16) & 0xFFU); p[3] = (uint8_t)((v >> 24) & 0xFFU);
    } else {
        p[0] = (uint8_t)((v >> 24) & 0xFFU); p[1] = (uint8_t)((v >> 16) & 0xFFU);
        p[2] = (uint8_t)((v >> 8) & 0xFFU);  p[3] = (uint8_t)(v & 0xFFU);
    }
}

static uint16_t get16be(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }
static uint16_t get16e(const uint8_t *p, int le)
{
    return le ? (uint16_t)(((uint16_t)p[1] << 8) | p[0])
              : (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}
static uint32_t get32e(const uint8_t *p, int le)
{
    return le ? ((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24))
              : (((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3]);
}

static void deg_to_dms(double deg, uint32_t out_dms[6])
{
    double a = fabs(deg);
    int d = (int)floor(a);
    double rem = (a - d) * 60.0;
    int m = (int)floor(rem);
    double s = (rem - m) * 60.0;
    uint32_t s_num = (uint32_t)(s * 1000.0 + 0.5);
    out_dms[0] = (uint32_t)d; out_dms[1] = 1U;
    out_dms[2] = (uint32_t)m; out_dms[3] = 1U;
    out_dms[4] = s_num;       out_dms[5] = 1000U;
}

typedef struct {
    uint8_t buf[HDR_MAX_BYTES];
    size_t len;
    size_t app1_off;       /* offset of FF E1 Exif\0\0 segment, or 0 if none */
    size_t app1_total_len; /* 2 + slen */
} hdr_scan_t;

static int read_jpeg_header(const char *path, hdr_scan_t *hs)
{
    FILE *f = fopen(path, "rb");
    size_t p = 2;
    if (!f) { perror(path); return -1; }
    memset(hs, 0, sizeof *hs);
    hs->len = fread(hs->buf, 1, sizeof hs->buf, f);
    fclose(f);
    if (hs->len < 4 || hs->buf[0] != 0xFF || hs->buf[1] != 0xD8) {
        fprintf(stderr, "7h-exif: not a JPEG file: %s\n", path);
        return -1;
    }
    while (p + 4 <= hs->len && hs->buf[p] == 0xFF) {
        uint8_t m = hs->buf[p + 1];
        if (m == 0xFF) { p++; continue; }
        if (m == 0xDA || m == 0xD9) break;
        if (m == 0xD8 || (m >= 0xD0 && m <= 0xD7)) { p += 2; continue; }
        uint16_t slen = get16be(hs->buf + p + 2);
        if (slen < 2 || p + 2 + slen > hs->len) break;
        if (m == 0xE1 && slen >= 16 && !memcmp(hs->buf + p + 4, "Exif\0\0", 6)) {
            hs->app1_off = p;
            hs->app1_total_len = (size_t)(2U + slen);
            break;
        }
        p += 2U + slen;
    }
    return 0;
}

static int write_stream_atomic(const char *path, const uint8_t *pre, size_t pre_len,
                               const uint8_t *mid, size_t mid_len, size_t skip_src_off)
{
    char tmp[512];
    FILE *fin, *fout;
    uint8_t chunk[16384];
    size_t n;
    int ok = 1;

    snprintf(tmp, sizeof tmp, "%s.7h-tmp", path);
    fin = fopen(path, "rb");
    if (!fin) { perror(path); return -1; }
    fout = fopen(tmp, "wb");
    if (!fout) { perror(tmp); fclose(fin); return -1; }

    if (pre && pre_len && fwrite(pre, 1, pre_len, fout) != pre_len) ok = 0;
    if (ok && mid && mid_len && fwrite(mid, 1, mid_len, fout) != mid_len) ok = 0;
    if (ok && fseeko(fin, (off_t)skip_src_off, SEEK_SET) != 0) ok = 0;
    while (ok && (n = fread(chunk, 1, sizeof chunk, fin)) > 0) {
        if (fwrite(chunk, 1, n, fout) != n) ok = 0;
    }
    if (ferror(fin)) ok = 0;
    fclose(fin);
    if (fclose(fout) != 0) ok = 0;
    if (!ok || rename(tmp, path) != 0) {
        remove(tmp);
        return -1;
    }
    return 0;
}

static void write_gps_ifd_block(uint8_t *tiff, size_t gps_ifd_off, int le,
                                double lat, double lon, double alt)
{
    const uint16_t n_gps = 7;
    uint8_t *gps_ent = tiff + gps_ifd_off + 2;
    size_t pos = gps_ifd_off + 2 + (size_t)n_gps * 12 + 4;
    uint32_t lat_dms[6], lon_dms[6];
    uint32_t lat_off, lon_off, alt_off, latref, lonref, vbytes;
    int k;

    put16e(tiff + gps_ifd_off, n_gps, le);
    put32e(tiff + gps_ifd_off + 2 + (size_t)n_gps * 12, 0U, le);

    deg_to_dms(lat, lat_dms);
    deg_to_dms(lon, lon_dms);

    lat_off = (uint32_t)pos;
    for (k = 0; k < 6; k++) { put32e(tiff + pos, lat_dms[k], le); pos += 4; }
    lon_off = (uint32_t)pos;
    for (k = 0; k < 6; k++) { put32e(tiff + pos, lon_dms[k], le); pos += 4; }
    alt_off = (uint32_t)pos;
    put32e(tiff + pos, (uint32_t)(fabs(alt) * 100.0 + 0.5), le); pos += 4;
    put32e(tiff + pos, 100U, le); pos += 4;

    /* Version bytes [2, 3, 0, 0] in memory; pack as 4 inline BYTEs */
    uint8_t vb[4] = {2, 3, 0, 0};
    uint8_t lr[4] = {(uint8_t)(lat >= 0.0 ? 'N' : 'S'), 0, 0, 0};
    uint8_t wr[4] = {(uint8_t)(lon >= 0.0 ? 'E' : 'W'), 0, 0, 0};
    uint8_t ar[4] = {(uint8_t)(alt < 0.0 ? 1 : 0), 0, 0, 0};
    (void)vbytes; (void)latref; (void)lonref;

    #define GPS_E(i, tg, tp, cn, offv) do { \
        uint8_t *ep = gps_ent + (i) * 12; \
        put16e(ep + 0, (tg), le); put16e(ep + 2, (tp), le); put32e(ep + 4, (cn), le); \
        put32e(ep + 8, (offv), le); \
    } while(0)

    GPS_E(0, 0x0000, 1, 4, 0); memcpy(gps_ent + 0 * 12 + 8, vb, 4);
    GPS_E(1, 0x0001, 2, 2, 0); memcpy(gps_ent + 1 * 12 + 8, lr, 4);
    GPS_E(2, 0x0002, 5, 3, lat_off);
    GPS_E(3, 0x0003, 2, 2, 0); memcpy(gps_ent + 3 * 12 + 8, wr, 4);
    GPS_E(4, 0x0004, 5, 3, lon_off);
    GPS_E(5, 0x0005, 1, 1, 0); memcpy(gps_ent + 5 * 12 + 8, ar, 4);
    GPS_E(6, 0x0006, 5, 1, alt_off);
    #undef GPS_E
}

/* Build a compact standard little-endian TIFF EXIF APP1 payload when JPEG has no Exif APP1 yet. */
static size_t build_fresh_app1(uint8_t *out, int orient, int has_gps, double lat, double lon, double alt)
{
    uint8_t *tiff = out + 10;
    size_t pos = 8;
    int n_ifd0 = 1 + (orient > 0 ? 1 : 0) + (has_gps ? 1 : 0);
    int ei = 0;

    tiff[0] = 'I'; tiff[1] = 'I'; put16e(tiff + 2, 42, 1); put32e(tiff + 4, 8, 1);
    put16e(tiff + pos, (uint16_t)n_ifd0, 1); pos += 2;
    size_t ifd0_entries = pos;
    pos += (size_t)n_ifd0 * 12;
    put32e(tiff + pos, 0, 1); pos += 4;

    #define SET_ENT(base, idx, tag, typ, cnt, val) do { \
        uint8_t *ep = (base) + (idx) * 12; \
        put16e(ep + 0, (tag), 1); put16e(ep + 2, (typ), 1); put32e(ep + 4, (cnt), 1); put32e(ep + 8, (val), 1); \
    } while(0)

    if (orient > 0) SET_ENT(tiff + ifd0_entries, ei++, 0x0112, 3, 1, (uint32_t)orient);
    {
        const char *sw = "Samsung NX1 7Hack";
        uint32_t sw_len = (uint32_t)strlen(sw) + 1;
        uint32_t sw_off = (uint32_t)pos;
        memcpy(tiff + pos, sw, sw_len);
        pos += (sw_len + 1U) & ~1U;
        SET_ENT(tiff + ifd0_entries, ei++, 0x0131, 2, sw_len, sw_off);
    }
    if (has_gps) {
        uint32_t gps_ifd_off = (uint32_t)pos;
        SET_ENT(tiff + ifd0_entries, ei++, 0x8825, 4, 1, gps_ifd_off);
        write_gps_ifd_block(tiff, gps_ifd_off, 1, lat, lon, alt);
        pos += 2U + 7U * 12U + 4U + 56U;
    }
    #undef SET_ENT

    out[0] = 0xFF; out[1] = 0xE1;
    uint16_t seg_len = (uint16_t)(2 + 6 + pos);
    out[2] = (uint8_t)(seg_len >> 8);
    out[3] = (uint8_t)(seg_len & 0xFF);
    memcpy(out + 4, "Exif\0\0", 6);
    return (size_t)seg_len + 2U;
}

/* Append a relocated IFD0 + GPS IFD cleanly onto existing TIFF payload so every original
 * tag, ExifIFD, Thumbnail IFD1 and Samsung MakerNote offset stays 100% untouched! */
static int patch_existing_app1_gps(const uint8_t *orig_app1, size_t orig_total_len,
                                   uint8_t *out, size_t *out_len,
                                   double lat, double lon, double alt)
{
    if (orig_total_len < 20 || orig_app1[0] != 0xFF || orig_app1[1] != 0xE1 ||
        memcmp(orig_app1 + 4, "Exif\0\0", 6) != 0) {
        return -1;
    }
    size_t old_tiff_len = orig_total_len - 10;
    const uint8_t *otiff = orig_app1 + 10;
    int le = (otiff[0] == 'I' && otiff[1] == 'I');
    int be = (otiff[0] == 'M' && otiff[1] == 'M');
    if ((!le && !be) || get16e(otiff + 2, le) != 42U) return -1;

    uint32_t old_ifd0 = get32e(otiff + 4, le);
    if (old_ifd0 < 8U || (size_t)old_ifd0 + 6U > old_tiff_len) return -1;
    uint16_t cnt = get16e(otiff + old_ifd0, le);
    size_t old_ifd0_end = (size_t)old_ifd0 + 2U + (size_t)cnt * 12U + 4U;
    if (cnt == 0 || old_ifd0_end > old_tiff_len) return -1;

    int has_gps_tag = 0;
    for (uint16_t i = 0; i < cnt; i++) {
        uint16_t tag = get16e(otiff + old_ifd0 + 2U + (size_t)i * 12U, le);
        if (tag == 0x8825U) { has_gps_tag = 1; break; }
    }
    uint16_t new_cnt = has_gps_tag ? cnt : (uint16_t)(cnt + 1U);
    size_t new_ifd0_off = (old_tiff_len + 1U) & ~1U;
    size_t gps_ifd_off = new_ifd0_off + 2U + (size_t)new_cnt * 12U + 4U;
    size_t gps_data_sz = 2U + 7U * 12U + 4U + 56U;
    size_t new_tiff_len = gps_ifd_off + gps_data_sz;
    size_t new_seg_len = 2U + 6U + new_tiff_len;
    if (new_seg_len > 65533U) {
        fprintf(stderr, "7h-exif: APP1 segment too large to append GPS non-destructively (%zu bytes)\n", new_seg_len);
        return -1;
    }

    memcpy(out, orig_app1, orig_total_len);
    if (new_ifd0_off > old_tiff_len) out[10 + old_tiff_len] = 0;

    uint8_t *ntiff = out + 10;
    put32e(ntiff + 4, (uint32_t)new_ifd0_off, le);
    put16e(ntiff + new_ifd0_off, new_cnt, le);

    uint8_t *dst_ent = ntiff + new_ifd0_off + 2U;
    const uint8_t *src_ent = otiff + old_ifd0 + 2U;
    memcpy(dst_ent, src_ent, (size_t)cnt * 12U);
    if (has_gps_tag) {
        for (uint16_t i = 0; i < cnt; i++) {
            uint8_t *ep = dst_ent + (size_t)i * 12U;
            if (get16e(ep, le) == 0x8825U) {
                put16e(ep + 2, 4, le);
                put32e(ep + 4, 1, le);
                put32e(ep + 8, (uint32_t)gps_ifd_off, le);
            }
        }
    } else {
        uint8_t *ep = dst_ent + (size_t)cnt * 12U;
        put16e(ep + 0, 0x8825U, le);
        put16e(ep + 2, 4U, le);
        put32e(ep + 4, 1U, le);
        put32e(ep + 8, (uint32_t)gps_ifd_off, le);
    }
    /* Keep exact original next_ifd (IFD1 thumbnail pointer!) */
    memcpy(dst_ent + (size_t)new_cnt * 12U, src_ent + (size_t)cnt * 12U, 4);

    write_gps_ifd_block(ntiff, gps_ifd_off, le, lat, lon, alt);

    out[2] = (uint8_t)(new_seg_len >> 8);
    out[3] = (uint8_t)(new_seg_len & 0xFF);
    *out_len = new_seg_len + 2U;
    return 0;
}

static int patch_existing_orientation(uint8_t *app1, size_t app1_total_len, int orient)
{
    if (app1_total_len < 20) return -1;
    uint8_t *tiff = app1 + 10;
    size_t tsz = app1_total_len - 10;
    int le = (tiff[0] == 'I' && tiff[1] == 'I');
    int be = (tiff[0] == 'M' && tiff[1] == 'M');
    if (!le && !be) return -1;
    uint32_t ifd0 = get32e(tiff + 4, le);
    if (ifd0 + 2 > tsz) return -1;
    uint16_t cnt = get16e(tiff + ifd0, le);
    for (uint16_t i = 0; i < cnt && ifd0 + 2 + (size_t)(i + 1) * 12 <= tsz; i++) {
        uint8_t *ent = tiff + ifd0 + 2 + (size_t)i * 12;
        if (get16e(ent, le) == 0x0112U) {
            put16e(ent + 8, (uint16_t)orient, le);
            return 0;
        }
    }
    return -1;
}

int main(int argc, char **argv)
{
    hdr_scan_t hs;
    static uint8_t new_app1[HDR_MAX_BYTES];

    if (argc < 3) {
        fprintf(stderr, "7h-exif %s\nusage: 7h-exif gps <file.jpg> <lat> <lon> [alt=0] | vertical <file.jpg> [orient=6]\n", NX7_VERSION);
        return 2;
    }
    int is_gps = !strcmp(argv[1], "gps");
    int is_vert = !strcmp(argv[1], "vertical");
    if ((!is_gps && !is_vert) || (is_gps && argc < 5)) return 2;

    const char *path = argv[2];
    if (read_jpeg_header(path, &hs) < 0) return 1;

    if (is_vert) {
        int orient = (argc > 3) ? atoi(argv[3]) : 6;
        if (hs.app1_off > 0 &&
            patch_existing_orientation(hs.buf + hs.app1_off, hs.app1_total_len, orient) == 0) {
            int r = write_stream_atomic(path, hs.buf, hs.app1_off + hs.app1_total_len,
                                        NULL, 0, hs.app1_off + hs.app1_total_len);
            if (r == 0) printf("exif_ok mode=vertical_patch orient=%d file=%s\n", orient, path);
            return r < 0 ? 1 : 0;
        }
        size_t app1_len = build_fresh_app1(new_app1, orient, 0, 0, 0, 0);
        int r = write_stream_atomic(path, hs.buf, 2, new_app1, app1_len, 2);
        if (r == 0) printf("exif_ok mode=vertical_insert orient=%d file=%s\n", orient, path);
        return r < 0 ? 1 : 0;
    }

    double lat = atof(argv[3]), lon = atof(argv[4]), alt = (argc > 5) ? atof(argv[5]) : 0.0;
    if (hs.app1_off > 0) {
        size_t patched_len = 0;
        if (patch_existing_app1_gps(hs.buf + hs.app1_off, hs.app1_total_len,
                                    new_app1, &patched_len, lat, lon, alt) < 0) {
            fprintf(stderr, "7h-exif: refusing destructive EXIF overwrite on %s\n", path);
            return 1;
        }
        int r = write_stream_atomic(path, hs.buf, hs.app1_off,
                                    new_app1, patched_len, hs.app1_off + hs.app1_total_len);
        if (r == 0) printf("exif_ok mode=gps_preserve lat=%.6f lon=%.6f alt=%.1f file=%s\n", lat, lon, alt, path);
        return r < 0 ? 1 : 0;
    }

    size_t app1_len = build_fresh_app1(new_app1, 0, 1, lat, lon, alt);
    int r = write_stream_atomic(path, hs.buf, 2, new_app1, app1_len, 2);
    if (r == 0) printf("exif_ok mode=gps_insert lat=%.6f lon=%.6f alt=%.1f file=%s\n", lat, lon, alt, path);
    return r < 0 ? 1 : 0;
}
