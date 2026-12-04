#!/usr/bin/env python3
"""
Generate src/common/nx7_font_aa.h for Samsung NX1 (720x480 native 1:1 display):
  - Three proportional anti-aliased 4-bit alpha font atlases (ASCII 0x20..0x7E):
      nx7_font_lg (~19 px Bold)
      nx7_font_md (~15 px Bold)
      nx7_font_sm (~12 px Regular)
  - Eight 24x24 4-bit alpha supersampled vector category icons (96x96 MVG -> 24x24 Lanczos):
      0=MODS, 1=SHOOT, 2=VIDEO, 3=FOCUS, 4=LOOK, 5=DISP, 6=CONN, 7=SYS
"""
import math
import os
import re
import subprocess
import tempfile

MAGICK = "/opt/homebrew/bin/magick"
FONT_BOLD = "/System/Library/Fonts/Supplemental/Arial Bold.ttf"
FONT_REG  = "/System/Library/Fonts/Supplemental/Arial.ttf"


def parse_pgm(data: bytes):
    idx = 0
    tokens = []
    n = len(data)
    while len(tokens) < 4 and idx < n:
        while idx < n and data[idx] in b" \t\r\n":
            idx += 1
        if idx < n and data[idx] == ord("#"):
            while idx < n and data[idx] != 10:
                idx += 1
            continue
        start = idx
        while idx < n and data[idx] not in b" \t\r\n":
            idx += 1
        tokens.append(data[start:idx].decode("ascii"))
    idx += 1  # single whitespace after maxval
    assert tokens[0] == "P5", f"Expected P5 PGM, got {tokens}"
    w, h = int(tokens[1]), int(tokens[2])
    pix = data[idx:idx + w * h]
    assert len(pix) == w * h, f"Short PGM: {len(pix)} != {w*h}"
    return w, h, pix


def pack_nibbles(alphas):
    out = bytearray()
    for i in range(0, len(alphas), 2):
        hi = alphas[i] & 0x0F
        lo = (alphas[i + 1] & 0x0F) if (i + 1 < len(alphas)) else 0
        out.append((hi << 4) | lo)
    return out


def render_font(name: str, font_path: str, ptsize: int, top_ascent: int):
    cw, ch = 48, 48
    ox, by = 12, 34
    glyphs = []
    nibble_buf = bytearray()

    with tempfile.NamedTemporaryFile("w", suffix=".txt", delete=False) as tf:
        tf_path = tf.name

    try:
        for code in range(0x20, 0x7F):
            c = chr(code)
            with open(tf_path, "w", encoding="utf-8") as tf:
                tf.write(c)
            res = subprocess.run([
                MAGICK, "-size", f"{cw}x{ch}", "xc:black",
                "-font", font_path, "-pointsize", str(ptsize),
                "-fill", "white", "-debug", "annotate",
                "-annotate", f"+{ox}+{by}", "@" + tf_path,
                "-colorspace", "Gray", "-depth", "8", "pgm:-"
            ], capture_output=True, check=True)
            stderr = res.stderr.decode("utf-8", errors="replace")
            m = re.search(r"origin:\s*([0-9.+-]+),", stderr)
            adv = max(1, int(round(float(m.group(1))))) if m else max(3, ptsize // 2)
            w, h, pix = parse_pgm(res.stdout)

            # Find tight bounding box of quantized 4-bit non-zero pixels
            minx, miny, maxx, maxy = w, h, -1, -1
            q = [min(15, (p + 8) >> 4) for p in pix]
            for py in range(h):
                row_off = py * w
                for px in range(w):
                    if q[row_off + px] > 0:
                        if px < minx: minx = px
                        if px > maxx: maxx = px
                        if py < miny: miny = py
                        if py > maxy: maxy = py

            if maxx < minx:
                glyphs.append((0, 0, 0, 0, 0, adv))
            else:
                gw = maxx - minx + 1
                gh = maxy - miny + 1
                xoff = minx - ox
                yoff = miny - (by - top_ascent)
                crop = []
                for py in range(miny, maxy + 1):
                    row_off = py * w
                    for px in range(minx, maxx + 1):
                        crop.append(q[row_off + px])
                off = len(nibble_buf)
                nibble_buf.extend(pack_nibbles(crop))
                glyphs.append((off, gw, gh, xoff, yoff, adv))
    finally:
        os.unlink(tf_path)

    # Measure line height visually from rendered glyphs
    line_h = top_ascent + max(3, ptsize // 4)
    return {
        "name": name,
        "ptsize": ptsize,
        "line_h": line_h,
        "ascent": top_ascent,
        "glyphs": glyphs,
        "data": bytes(nibble_buf),
    }


def dist_seg(px, py, x1, y1, x2, y2):
    vx, vy = x2 - x1, y2 - y1
    wx, wy = px - x1, py - y1
    l2 = vx * vx + vy * vy
    t = 0.0 if l2 == 0.0 else max(0.0, min(1.0, (wx * vx + wy * vy) / l2))
    dx, dy = px - (x1 + t * vx), py - (y1 + t * vy)
    return math.hypot(dx, dy)


def dist_rbox(px, py, x1, y1, x2, y2, r):
    cx = (x1 + x2) * 0.5
    cy = (y1 + y2) * 0.5
    bx = (x2 - x1) * 0.5 - r
    by = (y2 - y1) * 0.5 - r
    dx = max(abs(px - cx) - bx, 0.0)
    dy = max(abs(py - cy) - by, 0.0)
    return math.hypot(dx, dy) - r


def pip(px, py, pts):
    inside = False
    n = len(pts)
    j = n - 1
    for i in range(n):
        xi, yi = pts[i]
        xj, yj = pts[j]
        if ((yi > py) != (yj > py)) and (px < (xj - xi) * (py - yi) / (yj - yi + 1e-12) + xi):
            inside = not inside
        j = i
    return inside


def star_pts(cx, cy, ro, ri, points=5):
    pts = []
    for i in range(points * 2):
        ang = -math.pi / 2 + i * math.pi / points
        r = ro if (i % 2 == 0) else ri
        pts.append((cx + r * math.cos(ang), cy + r * math.sin(ang)))
    return pts


def gear_pts(cx, cy, ro, ri, teeth=8):
    pts = []
    step = 2 * math.pi / teeth
    for i in range(teeth):
        a0 = i * step
        for frac, r in ((0.0, ri), (0.17, ro), (0.35, ro), (0.65, ro), (0.83, ro), (0.97, ri)):
            ang = a0 + step * frac
            pts.append((cx + r * math.cos(ang), cy + r * math.sin(ang)))
    return pts


def render_icons():
    """Render 8 crisp 24x24 4-bit alpha icons via 4x4 supersampled 2D geometry (0..24 coordinate space)."""
    s_star = star_pts(12.0, 12.4, 9.6, 4.3, 5)
    s_gear = gear_pts(12.0, 12.0, 9.8, 7.0, 8)
    s_prism = [(7.5, 7.2), (9.5, 4.0), (14.5, 4.0), (16.5, 7.2)]
    s_hood = [(15.8, 12.0), (21.5, 8.8), (21.5, 20.0), (15.8, 16.8)]
    s_play = [(8.2, 12.2), (8.2, 16.6), (12.2, 14.4)]

    def eval_icon(icon_id, x, y):
        if icon_id == 0:  # MODS: Star
            return pip(x, y, s_star) and (math.hypot(x - 12.0, y - 12.4) > 2.3 or math.hypot(x - 12.0, y - 12.4) < 1.1)
        if icon_id == 1:  # SHOOT: Camera + Lens
            body = dist_rbox(x, y, 2.5, 7.0, 21.5, 20.5, 2.3) <= 0 or pip(x, y, s_prism)
            if not body:
                return False
            d = math.hypot(x - 12.0, y - 13.8)
            if 3.2 <= d <= 4.7 or math.hypot(x - 18.2, y - 9.8) <= 1.0:
                return True
            if d < 3.2:
                return d <= 1.7
            return True
        if icon_id == 2:  # VIDEO: Cine Camera + Reels
            r1 = math.hypot(x - 6.6, y - 6.2)
            r2 = math.hypot(x - 12.8, y - 6.2)
            reels = (1.4 <= r1 <= 3.3) or (1.4 <= r2 <= 3.3)
            body = dist_rbox(x, y, 2.5, 9.5, 16.2, 19.6, 2.0) <= 0
            hood = pip(x, y, s_hood)
            if body and pip(x, y, s_play):
                return False
            return reels or body or hood
        if icon_id == 3:  # FOCUS: AF Brackets + Center Point
            th = 1.15
            if (dist_seg(x, y, 4.0, 8.5, 4.0, 4.0) <= th or dist_seg(x, y, 4.0, 4.0, 8.5, 4.0) <= th or
                dist_seg(x, y, 15.5, 4.0, 20.0, 4.0) <= th or dist_seg(x, y, 20.0, 4.0, 20.0, 8.5) <= th or
                dist_seg(x, y, 4.0, 15.5, 4.0, 20.0) <= th or dist_seg(x, y, 4.0, 20.0, 8.5, 20.0) <= th or
                dist_seg(x, y, 15.5, 20.0, 20.0, 20.0) <= th or dist_seg(x, y, 20.0, 15.5, 20.0, 20.0) <= th):
                return True
            return math.hypot(x - 12.0, y - 12.0) <= 2.6
        if icon_id == 4:  # LOOK: Film / Color LUT Frame
            outer = dist_rbox(x, y, 3.0, 4.0, 21.0, 20.0, 2.5) <= 0
            inner = dist_rbox(x, y, 5.2, 6.2, 18.8, 17.8, 1.3) <= 0
            if outer and not inner:
                return True
            c1 = math.hypot(x - 10.0, y - 11.2) <= 3.1
            c2 = 1.6 <= math.hypot(x - 14.2, y - 12.6) <= 3.1
            c3 = math.hypot(x - 11.8, y - 14.6) <= 2.1
            return c1 or c2 or c3
        if icon_id == 5:  # DISP: Monitor + Waveform
            outer = dist_rbox(x, y, 2.5, 4.0, 21.5, 17.0, 2.2) <= 0
            inner = dist_rbox(x, y, 4.6, 6.1, 19.4, 14.9, 1.0) <= 0
            stand = (10.5 <= x <= 13.5 and 17.0 <= y <= 19.2) or (dist_rbox(x, y, 7.0, 19.0, 17.0, 21.0, 0.9) <= 0)
            wave = (dist_seg(x, y, 6.0, 12.2, 9.2, 8.6) <= 0.95 or
                    dist_seg(x, y, 9.2, 8.6, 12.4, 12.6) <= 0.95 or
                    dist_seg(x, y, 12.4, 12.6, 15.6, 8.2) <= 0.95 or
                    dist_seg(x, y, 15.6, 8.2, 18.0, 10.6) <= 0.95)
            return (outer and not inner) or stand or wave
        if icon_id == 6:  # CONN: Wireless Arcs
            dx, dy = x - 12.0, y - 18.0
            d = math.hypot(dx, dy)
            ang = math.degrees(math.atan2(dy, dx))  # upward is -90
            in_cone = (-135.0 <= ang <= -45.0)
            if d <= 2.1:
                return True
            if in_cone and (4.2 <= d <= 6.2 or 8.2 <= d <= 10.2 or 12.2 <= d <= 14.2):
                return True
            return False
        if icon_id == 7:  # SYS: Precision Gear
            return pip(x, y, s_gear) and math.hypot(x - 12.0, y - 12.0) >= 3.8
        return False

    packed = []
    subs = (0.125, 0.375, 0.625, 0.875)
    for icon_id in range(8):
        q = []
        for py in range(24):
            for px in range(24):
                hits = 0
                for sy in subs:
                    for sx in subs:
                        if eval_icon(icon_id, px + sx, py + sy):
                            hits += 1
                q.append(min(15, hits))  # 16 samples -> exact 0..15 / 15-level 4-bit alpha!
        packed.append(bytes(pack_nibbles(q)))
    return packed


def main():
    fonts = [
        render_font("nx7_font_lg", FONT_BOLD, 19, 16),
        render_font("nx7_font_md", FONT_BOLD, 15, 13),
        render_font("nx7_font_sm", FONT_REG,  12, 10),
    ]
    icons = render_icons()

    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    out_path = os.path.join(root, "src", "common", "nx7_font_aa.h")

    lines = [
        "#ifndef NX7_FONT_AA_H",
        "#define NX7_FONT_AA_H",
        "",
        "#include <stdint.h>",
        "",
        "/* Auto-generated by tools/gen_ui_assets.py: 4-bit AA proportional fonts + 24x24 icons */",
        "typedef struct {",
        "    uint16_t off;",
        "    uint8_t  w;",
        "    uint8_t  h;",
        "    int8_t   xoff;",
        "    int8_t   yoff;",
        "    uint8_t  adv;",
        "} nx7_aa_glyph_t;",
        "",
        "typedef struct {",
        "    uint8_t line_h;",
        "    uint8_t ascent;",
        "    const nx7_aa_glyph_t *glyphs;",
        "    const uint8_t *data;",
        "} nx7_aa_font_t;",
        "",
    ]

    for fn in fonts:
        nm = fn["name"]
        lines.append(f"static const uint8_t {nm}_data[{len(fn['data'])}] = {{")
        for i in range(0, len(fn["data"]), 16):
            chunk = ", ".join(f"0x{b:02X}" for b in fn["data"][i:i + 16])
            lines.append(f"    {chunk},")
        lines.append("};")
        lines.append(f"static const nx7_aa_glyph_t {nm}_glyphs[95] = {{")
        for idx, (off, w, h, xoff, yoff, adv) in enumerate(fn["glyphs"]):
            ch = chr(0x20 + idx)
            safe_ch = ch if ch not in ("\\", "*", "/") else "?"
            lines.append(f"    {{ {off:4d}U, {w:2d}, {h:2d}, {xoff:3d}, {yoff:3d}, {adv:2d} }}, /* '{safe_ch}' */")
        lines.append("};")
        lines.append(f"static const nx7_aa_font_t {nm} = {{ {fn['line_h']}, {fn['ascent']}, {nm}_glyphs, {nm}_data }};")
        lines.append("")

    lines.append("static const uint8_t nx7_icons24_aa[8][288] = {")
    for i, ic in enumerate(icons):
        assert len(ic) == 288
        lines.append(f"    {{ /* icon {i} */")
        for j in range(0, len(ic), 16):
            chunk = ", ".join(f"0x{b:02X}" for b in ic[j:j + 16])
            lines.append(f"        {chunk},")
        lines.append("    },")
    lines.append("};")
    lines.append("")
    lines.append("#endif /* NX7_FONT_AA_H */")

    with open(out_path, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")

    tot_bytes = sum(len(fn["data"]) for fn in fonts) + len(icons) * 288
    print(f"generated {out_path} ({tot_bytes} packed asset bytes)")


if __name__ == "__main__":
    main()
