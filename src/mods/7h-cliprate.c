/*
 * 7h-cliprate - Whole-file MP4 data-rate calculator for Samsung NX1 (7Hack).
 * Parses ISO/IEC 14496-12 top-level 'moov' -> 'mvhd' (v0 32-bit & v1 64-bit)
 * and verifies that file size remained stable during parsing (rejects active REC).
 */
#define _FILE_OFFSET_BITS 64
#define _GNU_SOURCE
#include "nx7.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static uint32_t be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

static uint64_t be64(const uint8_t *p)
{
    return ((uint64_t)be32(p) << 32) | (uint64_t)be32(p + 4);
}

static double parse_mp4_duration(FILE *f, uint64_t start, uint64_t end, int in_moov)
{
    uint64_t pos = start;
    while (end >= pos && end - pos >= 8) {
        uint8_t hdr[32];
        if (fseeko(f, (off_t)pos, SEEK_SET) != 0) return 0.0;
        if (fread(hdr, 1, 8, f) != 8) return 0.0;

        uint32_t sz32 = be32(hdr);
        const uint8_t *type = hdr + 4;
        uint64_t box_sz = sz32;
        uint64_t hdr_len = 8;

        if (sz32 == 1) {
            uint8_t ext[8];
            if (fread(ext, 1, 8, f) != 8) return 0.0;
            box_sz = be64(ext);
            hdr_len = 16;
        } else if (sz32 == 0) {
            box_sz = end - pos;
        }

        if (box_sz < hdr_len || box_sz > end - pos) return 0.0;

        if (!in_moov && memcmp(type, "moov", 4) == 0) {
            return parse_mp4_duration(f, pos + hdr_len, pos + box_sz, 1);
        }
        if (in_moov && memcmp(type, "mvhd", 4) == 0) {
            uint64_t payload = box_sz - hdr_len;
            if (payload >= 20 && fread(hdr, 1, 20, f) == 20) {
                uint8_t ver = hdr[0];
                if (ver == 0) {
                    uint32_t scale = be32(hdr + 12);
                    uint32_t dur = be32(hdr + 16);
                    if (scale == 0 || dur == 0xFFFFFFFFU) return 0.0;
                    return (double)dur / (double)scale;
                }
                if (ver == 1 && payload >= 32) {
                    uint8_t tail[12];
                    if (fread(tail, 1, 12, f) != 12) return 0.0;
                    uint32_t scale = be32(tail);
                    uint64_t dur64 = be64(tail + 4);
                    if (scale == 0 || dur64 == 0xFFFFFFFFFFFFFFFFULL) return 0.0;
                    return (double)dur64 / (double)scale;
                }
                return 0.0;
            }
        }
        pos += box_sz;
    }
    return 0.0;
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "--version")) {
        printf("7h-cliprate %s\n", NX7_VERSION);
        return 0;
    }
    if (argc != 2) return 2;

    FILE *f = fopen(argv[1], "rb");
    if (!f) return 1;

    struct stat st1, st2;
    if (fstat(fileno(f), &st1) != 0 || !S_ISREG(st1.st_mode) || st1.st_size <= 0) {
        fclose(f);
        return 1;
    }

    double dur = parse_mp4_duration(f, 0, (uint64_t)st1.st_size, 0);
    if (dur <= 0.0 || fstat(fileno(f), &st2) != 0 || st2.st_size != st1.st_size) {
        fclose(f);
        return 1;
    }
    fclose(f);

    double mbps = ((double)st1.st_size * 8.0 / dur) / 1000000.0;
    printf("%.2f Mb/s average, %.1f s\n", mbps, dur);
    return 0;
}
