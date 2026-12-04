#ifndef NX7_UI_H
#define NX7_UI_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include "nx7_font_aa.h"

#ifndef CLOCK_BOOTTIME
#define CLOCK_BOOTTIME 7
#endif

static inline void ui_premultiply_fb(uint32_t *fb, size_t npixels)
{
    size_t i;
    if (!fb) return;
    for (i = 0; i < npixels; i++) {
        uint32_t p = fb[i];
        uint32_t a = p >> 24;
        if (a == 255U) continue;
        if (a == 0U) { fb[i] = 0U; continue; }
        uint32_t r = (((p >> 16) & 0xFFU) * a + 127U) / 255U;
        uint32_t g = (((p >> 8)  & 0xFFU) * a + 127U) / 255U;
        uint32_t b = ((p         & 0xFFU) * a + 127U) / 255U;
        fb[i] = (a << 24) | (r << 16) | (g << 8) | b;
    }
}

/* Suspend duration detection immune to wall-clock NTP/WebRemote changes (CLOCK_BOOTTIME - CLOCK_MONOTONIC). */
static inline int ui_woke_from_suspend(long *prev_delta_ms)
{
    struct timespec bt, mt;
    if (syscall(SYS_clock_gettime, CLOCK_BOOTTIME, &bt) != 0 || syscall(SYS_clock_gettime, CLOCK_MONOTONIC, &mt) != 0)
        return 0;
    long delta = (bt.tv_sec - mt.tv_sec) * 1000L + (bt.tv_nsec - mt.tv_nsec) / 1000000L;
    int woke = (*prev_delta_ms >= 0 && (delta - *prev_delta_ms) > 3000L);
    *prev_delta_ms = delta;
    return woke;
}

/* Sony Alpha inspired dark UI palette (ARGB8888, 0xAARRGGBB) */
#define UI_COL_BG          0xF0101216U
#define UI_COL_TOPBAR      0xFF181C22U
#define UI_COL_RAIL        0xFF14171CU
#define UI_COL_SUBCOL      0xFF1A1E25U
#define UI_COL_PANEL       0xFF1E232BU
#define UI_COL_ROW_ALT     0xFF222831U
#define UI_COL_SEL         0xFFD94E0FU
#define UI_COL_SEL_BORDER  0xFFFF7A33U
#define UI_COL_BORDER      0xFF2F3744U
#define UI_COL_TEXT        0xFFF3F6FAU
#define UI_COL_MUTED       0xFF8C97A8U
#define UI_COL_AMBER       0xFFF5A623U
#define UI_COL_CYAN        0xFF33C7F4U
#define UI_COL_ON_BG       0xFF14522EU
#define UI_COL_ON_FG       0xFF5CF096U
#define UI_COL_OFF_BG      0xFF282F3AU
#define UI_COL_OFF_FG      0xFF9AA5B5U

/* Category accent colors */
#define UI_CAT_MODS        0xFF33C7F4U
#define UI_CAT_SHOOT       0xFFE53935U
#define UI_CAT_VIDEO       0xFFD84315U
#define UI_CAT_FOCUS       0xFF7E57C2U
#define UI_CAT_LOOK        0xFFE09F3EU
#define UI_CAT_DISP        0xFF1E88E5U
#define UI_CAT_CONN        0xFF2E9E60U
#define UI_CAT_SYS         0xFF8D6E63U

/* Crisp 8x8 monochrome bitmap font covering ASCII 0x20..0x7E (8 bytes/glyph, MSB=left) */
static const uint8_t nx7_font8x8[95][8] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* 0x20 ' ' */
    {0x18,0x18,0x18,0x18,0x18,0x00,0x18,0x00}, /* 0x21 '!' */
    {0x66,0x66,0x24,0x00,0x00,0x00,0x00,0x00}, /* 0x22 '"' */
    {0x24,0x7E,0x24,0x24,0x7E,0x24,0x00,0x00}, /* 0x23 '#' */
    {0x18,0x3E,0x58,0x3C,0x1A,0x7C,0x18,0x00}, /* 0x24 '$' */
    {0x62,0x64,0x08,0x10,0x26,0x46,0x00,0x00}, /* 0x25 '%' */
    {0x38,0x44,0x38,0x52,0x4C,0x36,0x00,0x00}, /* 0x26 '&' */
    {0x18,0x18,0x30,0x00,0x00,0x00,0x00,0x00}, /* 0x27 '\'' */
    {0x0C,0x18,0x30,0x30,0x30,0x18,0x0C,0x00}, /* 0x28 '(' */
    {0x30,0x18,0x0C,0x0C,0x0C,0x18,0x30,0x00}, /* 0x29 ')' */
    {0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00}, /* 0x2A '*' */
    {0x00,0x18,0x18,0x7E,0x18,0x18,0x00,0x00}, /* 0x2B '+' */
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x30}, /* 0x2C ',' */
    {0x00,0x00,0x00,0x7E,0x00,0x00,0x00,0x00}, /* 0x2D '-' */
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00}, /* 0x2E '.' */
    {0x02,0x04,0x08,0x10,0x20,0x40,0x80,0x00}, /* 0x2F '/' */
    {0x3C,0x66,0x6E,0x76,0x66,0x66,0x3C,0x00}, /* 0x30 '0' */
    {0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0x00}, /* 0x31 '1' */
    {0x3C,0x66,0x06,0x1C,0x30,0x60,0x7E,0x00}, /* 0x32 '2' */
    {0x3C,0x66,0x06,0x1C,0x06,0x66,0x3C,0x00}, /* 0x33 '3' */
    {0x0C,0x1C,0x3C,0x6C,0x7E,0x0C,0x0C,0x00}, /* 0x34 '4' */
    {0x7E,0x60,0x7C,0x06,0x06,0x66,0x3C,0x00}, /* 0x35 '5' */
    {0x3C,0x60,0x7C,0x66,0x66,0x66,0x3C,0x00}, /* 0x36 '6' */
    {0x7E,0x06,0x0C,0x18,0x30,0x30,0x30,0x00}, /* 0x37 '7' */
    {0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0x00}, /* 0x38 '8' */
    {0x3C,0x66,0x66,0x3E,0x06,0x0C,0x38,0x00}, /* 0x39 '9' */
    {0x00,0x18,0x18,0x00,0x18,0x18,0x00,0x00}, /* 0x3A ':' */
    {0x00,0x18,0x18,0x00,0x18,0x18,0x30,0x00}, /* 0x3B ';' */
    {0x06,0x0C,0x18,0x30,0x18,0x0C,0x06,0x00}, /* 0x3C '<' */
    {0x00,0x00,0x7E,0x00,0x7E,0x00,0x00,0x00}, /* 0x3D '=' */
    {0x60,0x30,0x18,0x0C,0x18,0x30,0x60,0x00}, /* 0x3E '>' */
    {0x3C,0x66,0x06,0x1C,0x18,0x00,0x18,0x00}, /* 0x3F '?' */
    {0x3C,0x66,0x6E,0x6E,0x60,0x62,0x3C,0x00}, /* 0x40 '@' */
    {0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0x00}, /* 0x41 'A' */
    {0x7C,0x66,0x66,0x7C,0x66,0x66,0x7C,0x00}, /* 0x42 'B' */
    {0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0x00}, /* 0x43 'C' */
    {0x78,0x6C,0x66,0x66,0x66,0x6C,0x78,0x00}, /* 0x44 'D' */
    {0x7E,0x60,0x60,0x7C,0x60,0x60,0x7E,0x00}, /* 0x45 'E' */
    {0x7E,0x60,0x60,0x7C,0x60,0x60,0x60,0x00}, /* 0x46 'F' */
    {0x3C,0x66,0x60,0x6E,0x66,0x66,0x3E,0x00}, /* 0x47 'G' */
    {0x66,0x66,0x66,0x7E,0x66,0x66,0x66,0x00}, /* 0x48 'H' */
    {0x3C,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}, /* 0x49 'I' */
    {0x1E,0x0C,0x0C,0x0C,0x6C,0x6C,0x38,0x00}, /* 0x4A 'J' */
    {0x66,0x6C,0x78,0x70,0x78,0x6C,0x66,0x00}, /* 0x4B 'K' */
    {0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0x00}, /* 0x4C 'L' */
    {0xC6,0xEE,0xFE,0xD6,0xC6,0xC6,0xC6,0x00}, /* 0x4D 'M' */
    {0x66,0x76,0x7E,0x7E,0x6E,0x66,0x66,0x00}, /* 0x4E 'N' */
    {0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}, /* 0x4F 'O' */
    {0x7C,0x66,0x66,0x7C,0x60,0x60,0x60,0x00}, /* 0x50 'P' */
    {0x3C,0x66,0x66,0x66,0x6A,0x6C,0x36,0x00}, /* 0x51 'Q' */
    {0x7C,0x66,0x66,0x7C,0x6C,0x66,0x66,0x00}, /* 0x52 'R' */
    {0x3C,0x66,0x60,0x3C,0x06,0x66,0x3C,0x00}, /* 0x53 'S' */
    {0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0x00}, /* 0x54 'T' */
    {0x66,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}, /* 0x55 'U' */
    {0x66,0x66,0x66,0x66,0x66,0x3C,0x18,0x00}, /* 0x56 'V' */
    {0xC6,0xC6,0xC6,0xD6,0xFE,0xEE,0xC6,0x00}, /* 0x57 'W' */
    {0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0x00}, /* 0x58 'X' */
    {0x66,0x66,0x66,0x3C,0x18,0x18,0x18,0x00}, /* 0x59 'Y' */
    {0x7E,0x06,0x0C,0x18,0x30,0x60,0x7E,0x00}, /* 0x5A 'Z' */
    {0x3C,0x30,0x30,0x30,0x30,0x30,0x3C,0x00}, /* 0x5B '[' */
    {0x80,0x40,0x20,0x10,0x08,0x04,0x02,0x00}, /* 0x5C '\\' */
    {0x3C,0x0C,0x0C,0x0C,0x0C,0x0C,0x3C,0x00}, /* 0x5D ']' */
    {0x18,0x3C,0x66,0x00,0x00,0x00,0x00,0x00}, /* 0x5E '^' */
    {0x00,0x00,0x00,0x00,0x00,0x00,0x7E,0x00}, /* 0x5F '_' */
    {0x30,0x18,0x0C,0x00,0x00,0x00,0x00,0x00}, /* 0x60 '`' */
    {0x00,0x00,0x3C,0x06,0x3E,0x66,0x3E,0x00}, /* 0x61 'a' */
    {0x60,0x60,0x7C,0x66,0x66,0x66,0x7C,0x00}, /* 0x62 'b' */
    {0x00,0x00,0x3C,0x66,0x60,0x66,0x3C,0x00}, /* 0x63 'c' */
    {0x06,0x06,0x3E,0x66,0x66,0x66,0x3E,0x00}, /* 0x64 'd' */
    {0x00,0x00,0x3C,0x66,0x7E,0x60,0x3C,0x00}, /* 0x65 'e' */
    {0x1C,0x30,0x7C,0x30,0x30,0x30,0x30,0x00}, /* 0x66 'f' */
    {0x00,0x00,0x3E,0x66,0x66,0x3E,0x06,0x3C}, /* 0x67 'g' */
    {0x60,0x60,0x7C,0x66,0x66,0x66,0x66,0x00}, /* 0x68 'h' */
    {0x18,0x00,0x38,0x18,0x18,0x18,0x3C,0x00}, /* 0x69 'i' */
    {0x0C,0x00,0x1C,0x0C,0x0C,0x6C,0x38,0x00}, /* 0x6A 'j' */
    {0x60,0x60,0x66,0x6C,0x78,0x6C,0x66,0x00}, /* 0x6B 'k' */
    {0x38,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}, /* 0x6C 'l' */
    {0x00,0x00,0xEC,0xFE,0xD6,0xC6,0xC6,0x00}, /* 0x6D 'm' */
    {0x00,0x00,0x7C,0x66,0x66,0x66,0x66,0x00}, /* 0x6E 'n' */
    {0x00,0x00,0x3C,0x66,0x66,0x66,0x3C,0x00}, /* 0x6F 'o' */
    {0x00,0x00,0x7C,0x66,0x66,0x7C,0x60,0x60}, /* 0x70 'p' */
    {0x00,0x00,0x3E,0x66,0x66,0x3E,0x06,0x06}, /* 0x71 'q' */
    {0x00,0x00,0x5C,0x66,0x60,0x60,0x60,0x00}, /* 0x72 'r' */
    {0x00,0x00,0x3E,0x60,0x3C,0x06,0x7C,0x00}, /* 0x73 's' */
    {0x30,0x30,0x7C,0x30,0x30,0x34,0x18,0x00}, /* 0x74 't' */
    {0x00,0x00,0x66,0x66,0x66,0x66,0x3E,0x00}, /* 0x75 'u' */
    {0x00,0x00,0x66,0x66,0x66,0x3C,0x18,0x00}, /* 0x76 'v' */
    {0x00,0x00,0xC6,0xC6,0xD6,0xFE,0x6C,0x00}, /* 0x77 'w' */
    {0x00,0x00,0x66,0x3C,0x18,0x3C,0x66,0x00}, /* 0x78 'x' */
    {0x00,0x00,0x66,0x66,0x66,0x3E,0x06,0x3C}, /* 0x79 'y' */
    {0x00,0x00,0x7E,0x0C,0x18,0x30,0x7E,0x00}, /* 0x7A 'z' */
    {0x0E,0x18,0x18,0x70,0x18,0x18,0x0E,0x00}, /* 0x7B '{' */
    {0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x00}, /* 0x7C '|' */
    {0x70,0x18,0x18,0x0E,0x18,0x18,0x70,0x00}, /* 0x7D '}' */
    {0x32,0x4C,0x00,0x00,0x00,0x00,0x00,0x00}  /* 0x7E '~' */
};

static inline void ui_putpx(uint32_t *fb, int cw, int ch, int x, int y, uint32_t col)
{
    if ((unsigned)x < (unsigned)cw && (unsigned)y < (unsigned)ch) {
        fb[y * cw + x] = col;
    }
}

static inline void ui_fill(uint32_t *fb, int cw, int ch, uint32_t col)
{
    int i, n = cw * ch;
    for (i = 0; i < n; i++) fb[i] = col;
}

static inline void ui_rect_fill(uint32_t *fb, int cw, int ch, int x, int y, int w, int h, uint32_t col)
{
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > cw ? cw : x + w;
    int y1 = y + h > ch ? ch : y + h;
    int px, py;
    for (py = y0; py < y1; py++) {
        uint32_t *row = fb + py * cw;
        for (px = x0; px < x1; px++) row[px] = col;
    }
}

static inline void ui_hline(uint32_t *fb, int cw, int ch, int x, int y, int w, uint32_t col)
{
    ui_rect_fill(fb, cw, ch, x, y, w, 1, col);
}

static inline void ui_vline(uint32_t *fb, int cw, int ch, int x, int y, int h, uint32_t col)
{
    ui_rect_fill(fb, cw, ch, x, y, 1, h, col);
}

static inline void ui_rect_stroke(uint32_t *fb, int cw, int ch, int x, int y, int w, int h, int t, uint32_t col)
{
    ui_rect_fill(fb, cw, ch, x, y, w, t, col);
    ui_rect_fill(fb, cw, ch, x, y + h - t, w, t, col);
    ui_rect_fill(fb, cw, ch, x, y, t, h, col);
    ui_rect_fill(fb, cw, ch, x + w - t, y, t, h, col);
}

static inline void ui_pill(uint32_t *fb, int cw, int ch, int x, int y, int w, int h, uint32_t bg, uint32_t border)
{
    if (w < 6 || h < 6) {
        ui_rect_fill(fb, cw, ch, x, y, w, h, bg);
        return;
    }
    /* Soft chamfered 2px corners look clean on ARGB8888 LCD without aliasing fuzz */
    ui_rect_fill(fb, cw, ch, x + 2, y, w - 4, h, bg);
    ui_rect_fill(fb, cw, ch, x, y + 2, w, h - 4, bg);
    ui_hline(fb, cw, ch, x + 2, y, w - 4, border);
    ui_hline(fb, cw, ch, x + 2, y + h - 1, w - 4, border);
    ui_vline(fb, cw, ch, x, y + 2, h - 4, border);
    ui_vline(fb, cw, ch, x + w - 1, y + 2, h - 4, border);
    ui_putpx(fb, cw, ch, x + 1, y + 1, border);
    ui_putpx(fb, cw, ch, x + w - 2, y + 1, border);
    ui_putpx(fb, cw, ch, x + 1, y + h - 2, border);
    ui_putpx(fb, cw, ch, x + w - 2, y + h - 2, border);
}

static inline void ui_glyph(uint32_t *fb, int cw, int ch, int x, int y, int c, int sc, int bold, uint32_t col)
{
    int r, k, sy, sx;
    if (c < 0x20 || c > 0x7E) c = '?';
    const uint8_t *g = nx7_font8x8[c - 0x20];
    for (r = 0; r < 8; r++) {
        uint8_t bits = g[r];
        if (!bits) continue;
        for (k = 0; k < 8; k++) {
            if (!(bits & (0x80U >> k))) continue;
            for (sy = 0; sy < sc; sy++) {
                for (sx = 0; sx < sc; sx++) {
                    ui_putpx(fb, cw, ch, x + k * sc + sx, y + r * sc + sy, col);
                    if (bold) ui_putpx(fb, cw, ch, x + k * sc + sx + 1, y + r * sc + sy, col);
                }
            }
        }
    }
}

static inline int ui_text_len_w(const char *s, int len, int sc)
{
    (void)s;
    return (len > 0) ? (len * 8 * sc) : 0;
}

static inline void ui_text_n(uint32_t *fb, int cw, int ch, int x, int y, const char *s, int max_chars, int sc, int bold, uint32_t col)
{
    int i, cx = x;
    if (!s) return;
    for (i = 0; s[i] && i < max_chars; i++) {
        ui_glyph(fb, cw, ch, cx, y, (unsigned char)s[i], sc, bold, col);
        cx += 8 * sc;
    }
}

static inline void ui_text(uint32_t *fb, int cw, int ch, int x, int y, const char *s, int sc, uint32_t col)
{
    ui_text_n(fb, cw, ch, x, y, s, 256, sc, 0, col);
}

static inline void ui_text_bold(uint32_t *fb, int cw, int ch, int x, int y, const char *s, int sc, uint32_t col)
{
    ui_text_n(fb, cw, ch, x, y, s, 256, sc, 1, col);
}

static inline void ui_text_clip(uint32_t *fb, int cw, int ch, int x, int y, const char *s, int max_w, int sc, int bold, uint32_t col)
{
    int char_w = 8 * sc;
    int max_c = (max_w > 0 && char_w > 0) ? (max_w / char_w) : 0;
    int len;
    if (!s || max_c <= 0) return;
    len = (int)strlen(s);
    if (len <= max_c) {
        ui_text_n(fb, cw, ch, x, y, s, len, sc, bold, col);
    } else if (max_c >= 3) {
        ui_text_n(fb, cw, ch, x, y, s, max_c - 2, sc, bold, col);
        ui_text_n(fb, cw, ch, x + (max_c - 2) * char_w, y, "..", 2, sc, bold, col);
    } else {
        ui_text_n(fb, cw, ch, x, y, s, max_c, sc, bold, col);
    }
}

static inline void ui_text_right(uint32_t *fb, int cw, int ch, int rx, int y, const char *s, int sc, int bold, uint32_t col)
{
    int len = s ? (int)strlen(s) : 0;
    ui_text_n(fb, cw, ch, rx - len * 8 * sc, y, s, len, sc, bold, col);
}

static inline void ui_text_wrap(uint32_t *fb, int cw, int ch, int x, int y, const char *s, int max_w, int line_h, int max_lines, int sc, uint32_t col)
{
    int char_w = 8 * sc;
    int max_c = (max_w > 0 && char_w > 0) ? (max_w / char_w) : 1;
    const char *p = s;
    int line = 0;
    if (!s || max_c < 1) return;
    while (*p && line < max_lines) {
        int len = (int)strlen(p);
        int take = len <= max_c ? len : max_c;
        if (len > max_c) {
            int sp = take;
            while (sp > 0 && p[sp] != ' ' && p[sp] != '\n') sp--;
            if (sp > max_c / 3) take = sp;
        } else {
            int nl = 0;
            while (nl < take && p[nl] != '\n') nl++;
            take = nl;
        }
        /* Check explicit newline earlier inside chunk */
        {
            int k;
            for (k = 0; k < take; k++) {
                if (p[k] == '\n') { take = k; break; }
            }
        }
        ui_text_n(fb, cw, ch, x, y + line * line_h, p, take, sc, 0, col);
        p += take;
        while (*p == ' ' || *p == '\n') p++;
        line++;
    }
}

/* 12x12 monochrome icons scaled 2x -> 24x24 for the 8 Sony category tabs */
static inline void ui_draw_icon12_2x(uint32_t *fb, int cw, int ch, int x, int y, int cat_idx, uint32_t col)
{
    static const uint16_t icons[8][12] = {
        /* 0 MODS: switch/star */
        {0x060,0x060,0x0F0,0x1F8,0xFFE,0x7FC,0x3F8,0x3F8,0x7FC,0x60C,0x000,0x000},
        /* 1 SHOOT: camera body */
        {0x0F0,0x1F8,0x7FE,0xFFE,0xE0E,0xCF6,0xCF6,0xE0E,0xFFE,0xFFE,0x000,0x000},
        /* 2 VIDEO: cine reel / clapper */
        {0x7F8,0xFFE,0x802,0xB32,0xB92,0xBD2,0xB92,0xB32,0x802,0xFFE,0x7F8,0x000},
        /* 3 FOCUS: AF brackets */
        {0xF0F,0x801,0x801,0x060,0x0F0,0x1F8,0x0F0,0x060,0x801,0x801,0xF0F,0x000},
        /* 4 LOOK: film strip / sliders */
        {0xFFE,0xE0E,0xFFE,0x802,0xBD2,0xBD2,0x802,0xFFE,0xE0E,0xFFE,0x000,0x000},
        /* 5 DISP: monitor / waveform */
        {0xFFE,0x802,0x822,0x862,0x8E2,0x9F2,0xBE2,0x802,0xFFE,0x0F0,0x3FC,0x000},
        /* 6 CONN: globe / wireless */
        {0x3FC,0x492,0x891,0xFFF,0x891,0x891,0xFFF,0x891,0x492,0x3FC,0x000,0x000},
        /* 7 SYS: toolbox / wrench */
        {0x0F0,0x198,0x7FE,0xFFF,0xFFF,0xE77,0xFFF,0xFFF,0xFFF,0x7FE,0x000,0x000},
    };
    int r, c;
    const uint16_t *ico = icons[(cat_idx >= 0 && cat_idx < 8) ? cat_idx : 0];
    for (r = 0; r < 12; r++) {
        uint16_t bits = ico[r];
        for (c = 0; c < 12; c++) {
            if (bits & (0x800U >> c)) {
                ui_rect_fill(fb, cw, ch, x + c * 2, y + r * 2, 2, 2, col);
            }
        }
    }
}

static inline int ui_write_ppm(const char *path, const uint32_t *fb, int w, int h)
{
    FILE *fp = fopen(path, "wb");
    int i, n = w * h;
    if (!fp) return -1;
    fprintf(fp, "P6\n%d %d\n255\n", w, h);
    for (i = 0; i < n; i++) {
        uint32_t px = fb[i];
        uint8_t rgb[3] = {
            (uint8_t)((px >> 16) & 0xFFU),
            (uint8_t)((px >> 8) & 0xFFU),
            (uint8_t)(px & 0xFFU)
        };
        fwrite(rgb, 1, 3, fp);
    }
    fclose(fp);
    return 0;
}

/* ---------------- HD Anti-Aliased Compositor, Rounded Chrome & Typography ---------------- */
static inline void ui_blend_px(uint32_t *fb, int cw, int ch, int x, int y, uint32_t col, uint8_t a8)
{
    uint32_t dst, sa, da, sr, sg, sb, dr, dg, db, oa, or_, og, ob, idx;
    if ((unsigned)x >= (unsigned)cw || (unsigned)y >= (unsigned)ch || a8 == 0) return;
    sa = (col >> 24) & 0xFFU;
    sa = (sa * a8 + 127U) / 255U;
    if (sa == 0) return;
    idx = (uint32_t)(y * cw + x);
    dst = fb[idx];
    da = (dst >> 24) & 0xFFU;
    if (da == 0) {
        fb[idx] = (sa << 24) | (col & 0x00FFFFFFU);
        return;
    }
    if (sa == 255U) {
        fb[idx] = col;
        return;
    }
    sr = (col >> 16) & 0xFFU;
    sg = (col >> 8)  & 0xFFU;
    sb = col & 0xFFU;
    dr = (dst >> 16) & 0xFFU;
    dg = (dst >> 8)  & 0xFFU;
    db = dst & 0xFFU;
    if (da == 255U) {
        uint32_t inv = 255U - sa;
        or_ = (sr * sa + dr * inv + 127U) / 255U;
        og  = (sg * sa + dg * inv + 127U) / 255U;
        ob  = (sb * sa + db * inv + 127U) / 255U;
        fb[idx] = 0xFF000000U | (or_ << 16) | (og << 8) | ob;
        return;
    }
    {
        uint32_t dw = (da * (255U - sa) + 127U) / 255U;
        oa = sa + dw;
        or_ = (sr * sa + dr * dw + oa / 2U) / oa;
        og  = (sg * sa + dg * dw + oa / 2U) / oa;
        ob  = (sb * sa + db * dw + oa / 2U) / oa;
        fb[idx] = (oa << 24) | (or_ << 16) | (og << 8) | ob;
    }
}

static inline uint32_t ui_lerp_col(uint32_t c0, uint32_t c1, int t, int tmax)
{
    if (tmax <= 0 || t <= 0) return c0;
    if (t >= tmax) return c1;
    uint32_t a0 = (c0 >> 24) & 0xFFU, r0 = (c0 >> 16) & 0xFFU, g0 = (c0 >> 8) & 0xFFU, b0 = c0 & 0xFFU;
    uint32_t a1 = (c1 >> 24) & 0xFFU, r1 = (c1 >> 16) & 0xFFU, g1 = (c1 >> 8) & 0xFFU, b1 = c1 & 0xFFU;
    uint32_t u = (uint32_t)t, inv = (uint32_t)(tmax - t), d = (uint32_t)tmax;
    uint32_t a = (a0 * inv + a1 * u + d / 2U) / d;
    uint32_t r = (r0 * inv + r1 * u + d / 2U) / d;
    uint32_t g = (g0 * inv + g1 * u + d / 2U) / d;
    uint32_t b = (b0 * inv + b1 * u + d / 2U) / d;
    return (a << 24) | (r << 16) | (g << 8) | b;
}

/* 4x4 subpixel coverage for rounded corner pixel at corner-local coords (cx, cy) in [0..r-1] */
static inline uint8_t ui_corner_cov(int cx, int cy, int r)
{
    int sx, sy, hits = 0;
    int rr2 = (r * 8) * (r * 8);
    /* distance from circle center (r*8, r*8) in 1/8 pixel units */
    for (sy = 1; sy <= 7; sy += 2) {
        int dy = (r - cy) * 8 - sy;
        int dy2 = dy * dy;
        for (sx = 1; sx <= 7; sx += 2) {
            int dx = (r - cx) * 8 - sx;
            if (dx * dx + dy2 <= rr2) hits++;
        }
    }
    return (uint8_t)((hits * 255 + 8) >> 4);
}

static inline void ui_rrect_grad_v(uint32_t *fb, int cw, int ch, int x, int y, int w, int h, int r, uint32_t c_top, uint32_t c_bot)
{
    int py;
    if (w <= 0 || h <= 0) return;
    if (r < 0) r = 0;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    for (py = 0; py < h; py++) {
        uint32_t col = (c_top == c_bot) ? c_top : ui_lerp_col(c_top, c_bot, py, h - 1);
        int px;
        if (py >= r && py < h - r) {
            for (px = 0; px < w; px++) ui_blend_px(fb, cw, ch, x + px, y + py, col, 255);
        } else {
            int cy = (py < r) ? py : (h - 1 - py);
            for (px = 0; px < w; px++) {
                int cx = (px < r) ? px : ((px >= w - r) ? (w - 1 - px) : r);
                uint8_t a8 = (cx < r) ? ui_corner_cov(cx, cy, r) : 255;
                if (a8) ui_blend_px(fb, cw, ch, x + px, y + py, col, a8);
            }
        }
    }
}

static inline void ui_rrect_fill(uint32_t *fb, int cw, int ch, int x, int y, int w, int h, int r, uint32_t col)
{
    ui_rrect_grad_v(fb, cw, ch, x, y, w, h, r, col, col);
}

static inline void ui_rrect_stroke(uint32_t *fb, int cw, int ch, int x, int y, int w, int h, int r, int t, uint32_t col)
{
    int px, py;
    int ri;
    if (w <= 0 || h <= 0 || t <= 0) return;
    if (r < 0) r = 0;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    ri = r - t;
    if (ri < 0) ri = 0;
    for (py = 0; py < h; py++) {
        int cy = (py < r) ? py : ((py >= h - r) ? (h - 1 - py) : r);
        for (px = 0; px < w; px++) {
            int in_border = (py < t || py >= h - t || px < t || px >= w - t);
            int cx = (px < r) ? px : ((px >= w - r) ? (w - 1 - px) : r);
            if (cx < r && cy < r) {
                uint8_t outer = ui_corner_cov(cx, cy, r);
                uint8_t inner = (cx >= t && cy >= t && ri > 0) ? ui_corner_cov(cx - t, cy - t, ri) : 0;
                uint8_t a8 = (outer > inner) ? (uint8_t)(outer - inner) : 0;
                if (a8) ui_blend_px(fb, cw, ch, x + px, y + py, col, a8);
            } else if (in_border) {
                ui_blend_px(fb, cw, ch, x + px, y + py, col, 255);
            }
        }
    }
}

static inline void ui_pill_aa(uint32_t *fb, int cw, int ch, int x, int y, int w, int h, int r, uint32_t bg, uint32_t border)
{
    ui_rrect_fill(fb, cw, ch, x, y, w, h, r, bg);
    ui_rrect_stroke(fb, cw, ch, x, y, w, h, r, 1, border);
}

static inline int ui_aa_measure_n(const nx7_aa_font_t *f, const char *s, int max_c)
{
    int i, w = 0;
    if (!f || !s) return 0;
    for (i = 0; s[i] && i < max_c; i++) {
        unsigned char uc = (unsigned char)s[i];
        int idx = (uc >= 0x20 && uc <= 0x7E) ? (uc - 0x20) : ('?' - 0x20);
        w += f->glyphs[idx].adv;
    }
    return w;
}

static inline int ui_aa_text_n(uint32_t *fb, int cw, int ch, const nx7_aa_font_t *f, int x, int y,
                               const char *s, int max_c, uint32_t col)
{
    int i, cx = x;
    if (!f || !s) return 0;
    for (i = 0; s[i] && i < max_c; i++) {
        unsigned char uc = (unsigned char)s[i];
        int idx = (uc >= 0x20 && uc <= 0x7E) ? (uc - 0x20) : ('?' - 0x20);
        const nx7_aa_glyph_t *g = &f->glyphs[idx];
        const uint8_t *src = f->data + g->off;
        int gx = cx + g->xoff;
        int gy = y + g->yoff;
        int k = 0, py, px;
        for (py = 0; py < g->h; py++) {
            for (px = 0; px < g->w; px++) {
                uint8_t b = src[k >> 1];
                uint8_t nib = (k & 1) ? (b & 0x0FU) : (b >> 4);
                if (nib) ui_blend_px(fb, cw, ch, gx + px, gy + py, col, (uint8_t)(nib * 17U));
                k++;
            }
        }
        cx += g->adv;
    }
    return cx - x;
}

static inline int ui_aa_text(uint32_t *fb, int cw, int ch, const nx7_aa_font_t *f, int x, int y, const char *s, uint32_t col)
{
    return ui_aa_text_n(fb, cw, ch, f, x, y, s, 512, col);
}

static inline void ui_aa_text_clip(uint32_t *fb, int cw, int ch, const nx7_aa_font_t *f, int x, int y,
                                   const char *s, int max_w, uint32_t col)
{
    int len, w, ell_w;
    if (!f || !s || max_w <= 0) return;
    len = (int)strlen(s);
    w = ui_aa_measure_n(f, s, len);
    if (w <= max_w) {
        ui_aa_text_n(fb, cw, ch, f, x, y, s, len, col);
        return;
    }
    ell_w = ui_aa_measure_n(f, "...", 3);
    if (max_w <= ell_w) {
        int fit = len;
        while (fit > 0 && ui_aa_measure_n(f, s, fit) > max_w) fit--;
        ui_aa_text_n(fb, cw, ch, f, x, y, s, fit, col);
        return;
    }
    while (len > 0 && ui_aa_measure_n(f, s, len) + ell_w > max_w) len--;
    {
        int adv = ui_aa_text_n(fb, cw, ch, f, x, y, s, len, col);
        ui_aa_text_n(fb, cw, ch, f, x + adv, y, "...", 3, col);
    }
}

static inline void ui_aa_text_right(uint32_t *fb, int cw, int ch, const nx7_aa_font_t *f, int rx, int y,
                                    const char *s, uint32_t col)
{
    int w = ui_aa_measure_n(f, s, 512);
    ui_aa_text_n(fb, cw, ch, f, rx - w, y, s, 512, col);
}

static inline void ui_aa_text_center(uint32_t *fb, int cw, int ch, const nx7_aa_font_t *f, int cx, int y,
                                     const char *s, uint32_t col)
{
    int w = ui_aa_measure_n(f, s, 512);
    ui_aa_text_n(fb, cw, ch, f, cx - (w / 2), y, s, 512, col);
}

static inline void ui_aa_text_wrap(uint32_t *fb, int cw, int ch, const nx7_aa_font_t *f, int x, int y,
                                   const char *s, int max_w, int line_h, int max_lines, uint32_t col)
{
    const char *p = s;
    int line = 0;
    if (!f || !s || max_w <= 0) return;
    while (*p && line < max_lines) {
        int take = 0, last_sp = -1;
        while (p[take] && p[take] != '\n') {
            int next_w = ui_aa_measure_n(f, p, take + 1);
            if (next_w > max_w && take > 0) break;
            if (p[take] == ' ') last_sp = take;
            take++;
        }
        if (p[take] && p[take] != '\n' && last_sp > 0) {
            take = last_sp;
        }
        if (take == 0 && p[0] && p[0] != '\n') take = 1;
        ui_aa_text_n(fb, cw, ch, f, x, y + line * line_h, p, take, col);
        p += take;
        while (*p == ' ') p++;
        if (*p == '\n') p++;
        line++;
    }
}

static inline void ui_draw_icon24_aa(uint32_t *fb, int cw, int ch, int x, int y, int cat_idx, uint32_t col)
{
    const uint8_t *src = nx7_icons24_aa[(cat_idx >= 0 && cat_idx < 8) ? cat_idx : 0];
    int py, px, k = 0;
    for (py = 0; py < 24; py++) {
        for (px = 0; px < 24; px++) {
            uint8_t b = src[k >> 1];
            uint8_t nib = (k & 1) ? (b & 0x0FU) : (b >> 4);
            if (nib) ui_blend_px(fb, cw, ch, x + px, y + py, col, (uint8_t)(nib * 17U));
            k++;
        }
    }
}

#endif
