#ifndef NX7_PANO_H
#define NX7_PANO_H

#include <string.h>

typedef struct { int x, y, w, h; } nx7_rect;

static inline int nx7_pano_ratio(const char *preset, int *w, int *h)
{
    if (!strcmp(preset, "xpan"))     { *w = 65; *h = 24; return 1; }
    if (!strcmp(preset, "219"))      { *w = 21; *h = 9;  return 1; }
    if (!strcmp(preset, "square"))   { *w = 1;  *h = 1;  return 1; }
    if (!strcmp(preset, "portrait")) { *w = 4;  *h = 5;  return 1; }
    if (!strcmp(preset, "story"))    { *w = 9;  *h = 16; return 1; }
    if (!strcmp(preset, "wide"))     { *w = 16; *h = 9;  return 1; }
    return 0;
}

/* Maximal centered rectangle. Round the cropped side to the nearest pixel. */
static inline nx7_rect nx7_center_rect(int w, int h, int rw, int rh)
{
    nx7_rect r = {0, 0, w, h};
    if ((long long)w * rh <= (long long)h * rw)
        r.h = ((long long)w * rh + rw / 2) / rw;
    else
        r.w = ((long long)h * rw + rh / 2) / rh;
    r.x = (w - r.w) / 2;
    r.y = (h - r.h) / 2;
    return r;
}

/* Orientations map visual (x,y) back to encoded pixels. */
static inline void nx7_encoded_pixel(int o, int w, int h, int x, int y, int *u, int *v)
{
    switch (o) {
    case 2: *u = w - 1 - x; *v = y; break;
    case 3: *u = w - 1 - x; *v = h - 1 - y; break;
    case 4: *u = x; *v = h - 1 - y; break;
    case 5: *u = y; *v = x; break;
    case 6: *u = y; *v = h - 1 - x; break;
    case 7: *u = w - 1 - y; *v = h - 1 - x; break;
    case 8: *u = w - 1 - y; *v = x; break;
    default: *u = x; *v = y; break;
    }
}

#endif
