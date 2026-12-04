#!/usr/bin/env python3
"""
Generate 14 standard Adobe 17x17x17 3D LUT (.cube) files for Samsung NX1 (7Hack v1.0.3):
  - 7 Panasonic LUMIX Real Time LUT presets (BlockBuster-S, Smoky Color-S, Bloom, Backlight-N,
    Nisebeni, L.ClassicNeo, L.Monochrome D)
  - 7 Fujifilm Film Simulation presets (Classic Chrome, Classic Neg, Velvia, Eterna,
    Nostalgic Neg, Reala Ace, Acros)
"""
import os


def clamp01(x: float) -> float:
    return 0.0 if x < 0.0 else (1.0 if x > 1.0 else x)


def scurve(x: float, amt: float) -> float:
    x = clamp01(x)
    s = x * x * (3.0 - 2.0 * x)
    return clamp01(x * (1.0 - amt) + s * amt)


def grade(name: str, fr: float, fg: float, fb: float):
    lum = 0.299 * fr + 0.587 * fg + 0.114 * fb
    sh = 1.0 - lum
    cr, cg, cb = fr - lum, fg - lum, fb - lum

    if name == "lumix_blockbuster":
        or_ = scurve(clamp01(lum + cr * 1.08 + lum * 0.080 - sh * 0.055), 0.72)
        og  = scurve(clamp01(lum + cg * 1.08 + lum * 0.020 + sh * 0.015), 0.72)
        ob  = scurve(clamp01(lum + cb * 1.08 + sh * 0.085 - lum * 0.065), 0.72)
    elif name == "lumix_smoky":
        or_ = clamp01(0.045 + (lum + cr * 0.80) * 0.89 + sh * 0.005 - lum * 0.010)
        og  = clamp01(0.045 + (lum + cg * 0.82) * 0.89 + sh * 0.012)
        ob  = clamp01(0.050 + (lum + cb * 0.88) * 0.88 + sh * 0.030 - lum * 0.015)
    elif name == "lumix_bloom":
        or_ = clamp01(0.030 + (lum + cr * 0.94) * 0.95 + lum * 0.025)
        og  = clamp01(0.030 + (lum + cg * 0.94) * 0.95 + lum * 0.012)
        ob  = clamp01(0.030 + (lum + cb * 0.96) * 0.95 + lum * 0.022)
    elif name == "lumix_backlight":
        or_ = clamp01(0.035 + (lum + cr * 0.92) * 0.91 + lum * 0.045)
        og  = clamp01(0.032 + (lum + cg * 0.90) * 0.90 + lum * 0.025)
        ob  = clamp01(0.028 + (lum + cb * 0.86) * 0.88 - lum * 0.020)
    elif name == "lumix_nisebeni":
        or_ = scurve(clamp01(lum + cr * 0.96 + sh * 0.050), 0.68)
        og  = scurve(clamp01(lum + cg * 1.06 - sh * 0.012), 0.68)
        ob  = scurve(clamp01(lum + cb * 0.86 - sh * 0.018 - lum * 0.010), 0.68)
    elif name == "lumix_classic_neo":
        or_ = clamp01(0.020 + (lum + cr * 0.86) * 0.94 + lum * 0.030 - sh * 0.015)
        og  = clamp01(0.020 + (lum + cg * 0.86) * 0.94 + lum * 0.015)
        ob  = clamp01(0.022 + (lum + cb * 0.88) * 0.92 + sh * 0.025 - lum * 0.025)
    elif name == "lumix_mono_d":
        ml = clamp01(0.34 * fr + 0.54 * fg + 0.12 * fb)
        v = scurve(clamp01((ml - 0.02) * 1.03), 0.82)
        or_, og, ob = v, v, v
    elif name == "fuji_classic_chrome":
        or_ = scurve(clamp01(lum + cr * 0.78), 0.70)
        og  = scurve(clamp01(lum + cg * 0.88), 0.70)
        ob  = scurve(clamp01(lum + cb * 0.92 + sh * 0.03), 0.70)
    elif name == "fuji_classic_neg":
        or_ = scurve(clamp01(lum + cr * 0.94 + lum * 0.038 - sh * 0.022), 0.75)
        og  = scurve(clamp01(lum + cg * 0.92 + lum * 0.012 + sh * 0.024), 0.75)
        ob  = scurve(clamp01(lum + cb * 0.88 + sh * 0.032 - lum * 0.038), 0.75)
    elif name == "fuji_velvia":
        or_ = scurve(clamp01(lum + cr * 1.28), 0.70)
        og  = scurve(clamp01(lum + cg * 1.26), 0.70)
        ob  = scurve(clamp01(lum + cb * 1.24), 0.70)
    elif name == "fuji_eterna":
        or_ = clamp01(0.040 + (lum + cr * 0.72) * 0.91)
        og  = clamp01(0.040 + (lum + cg * 0.74) * 0.91)
        ob  = clamp01(0.042 + (lum + cb * 0.76) * 0.91 + sh * 0.010)
    elif name == "fuji_nostalgic_neg":
        or_ = scurve(clamp01(0.018 + (lum + cr * 0.96) * 0.95 + lum * 0.045), 0.50)
        og  = scurve(clamp01(0.016 + (lum + cg * 0.92) * 0.94 + lum * 0.022), 0.50)
        ob  = scurve(clamp01(0.020 + (lum + cb * 0.90) * 0.92 + sh * 0.018 - lum * 0.032), 0.50)
    elif name == "fuji_reala_ace":
        or_ = scurve(clamp01(lum + cr * 1.05), 0.62)
        og  = scurve(clamp01(lum + cg * 1.05), 0.62)
        ob  = scurve(clamp01(lum + cb * 1.05), 0.62)
    elif name == "fuji_acros":
        ml = clamp01(0.38 * fr + 0.52 * fg + 0.10 * fb)
        v = scurve(ml, 0.60)
        or_, og, ob = v, v, v
    else:
        or_, og, ob = fr, fg, fb
    return clamp01(or_), clamp01(og), clamp01(ob)


LUTS = [
    ("lumix_blockbuster", "Panasonic LUMIX Real Time - Dramatic BlockBuster-S"),
    ("lumix_smoky",       "Panasonic LUMIX Real Time - Smoky Color-S"),
    ("lumix_bloom",       "Panasonic LUMIX Real Time - Bloom"),
    ("lumix_backlight",   "Panasonic LUMIX Real Time - Backlight-N"),
    ("lumix_nisebeni",    "Panasonic LUMIX Real Time - Nisebeni"),
    ("lumix_classic_neo", "Panasonic LUMIX Real Time - L.ClassicNeo"),
    ("lumix_mono_d",      "Panasonic LUMIX Real Time - L.Monochrome D"),
    ("fuji_classic_chrome", "Fujifilm Film Sim - Classic Chrome"),
    ("fuji_classic_neg",    "Fujifilm Film Sim - Classic Neg"),
    ("fuji_velvia",         "Fujifilm Film Sim - Velvia Vivid"),
    ("fuji_eterna",         "Fujifilm Film Sim - Eterna Cinema"),
    ("fuji_nostalgic_neg",  "Fujifilm Film Sim - Nostalgic Neg"),
    ("fuji_reala_ace",      "Fujifilm Film Sim - Reala Ace"),
    ("fuji_acros",          "Fujifilm Film Sim - Acros B&W"),
]


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    out_dir = os.path.join(root, "sdcard", "7hack", "payload", "luts")
    os.makedirs(out_dir, exist_ok=True)
    N = 17
    for slug, title in LUTS:
        path = os.path.join(out_dir, f"{slug}.cube")
        lines = [
            f'TITLE "{title}"',
            "DOMAIN_MIN 0.0 0.0 0.0",
            "DOMAIN_MAX 1.0 1.0 1.0",
            f"LUT_3D_SIZE {N}",
        ]
        for b in range(N):
            fb = b / (N - 1)
            for g in range(N):
                fg = g / (N - 1)
                for r in range(N):
                    fr = r / (N - 1)
                    or_, og, ob = grade(slug, fr, fg, fb)
                    lines.append(f"{or_:.5f} {og:.5f} {ob:.5f}")
        with open(path, "w", encoding="utf-8") as f:
            f.write("\n".join(lines) + "\n")
    print(f"generated {len(LUTS)} .cube files in {out_dir}")


if __name__ == "__main__":
    main()
