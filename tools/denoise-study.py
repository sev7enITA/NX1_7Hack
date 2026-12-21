#!/usr/bin/env python3
"""Offline burst experiment. Requires NumPy and Pillow. Keeps the reference framing."""
import argparse
import json
from pathlib import Path
import resource
import sys
import time

import numpy as np
from PIL import Image, ImageOps


def load(path):
    with Image.open(path) as image:
        return np.asarray(ImageOps.exif_transpose(image).convert("RGB"))


def registration_image(frame, step):
    gray = frame[::step, ::step].astype(np.float32).mean(axis=2)
    window = np.outer(np.hanning(gray.shape[0]), np.hanning(gray.shape[1]))
    return (gray - gray.mean()) * window


def sharpness(frame):
    thumb = Image.fromarray(frame).convert("L").resize((frame.shape[1] // 3, frame.shape[0] // 3),
                                                        Image.Resampling.BOX)
    gray = np.asarray(thumb, dtype=np.float32)
    return float(np.mean(abs(4 * gray[1:-1, 1:-1] - gray[2:, 1:-1] - gray[:-2, 1:-1]
                             - gray[1:-1, 2:] - gray[1:-1, :-2])))


def offset(ref_fft, frame):
    cross = ref_fft * np.fft.rfft2(frame).conj()
    correlation = np.fft.irfft2(cross / np.maximum(abs(cross), 1e-8), s=frame.shape, axes=(0, 1))
    y, x = np.unravel_index(correlation.argmax(), correlation.shape)
    shift = tuple(int(i if i <= size // 2 else i - size) for i, size in zip((y, x), frame.shape))
    return shift, float(correlation[y, x] / max(correlation.std(), 1e-8))


def fuse(ref, frames, threshold):
    h, w, _ = ref.shape
    result = ref.copy()
    y0 = max(0, *(dy for _, dy, _ in frames))
    y1 = min(h, *(h + dy for _, dy, _ in frames))
    x0 = max(0, *(dx for _, _, dx in frames))
    x1 = min(w, *(w + dx for _, _, dx in frames))
    for top in range(y0, y1, 64):
        bottom = min(y1, top + 64)
        reference = ref[top:bottom, x0:x1].astype(np.float32)
        samples = np.stack([frame[top-dy:bottom-dy, x0-dx:x1-dx] for frame, dy, dx in frames])
        center = np.median(samples, axis=0)
        agrees = (np.max(abs(samples - center), axis=-1) <= threshold)[..., None]
        total = np.sum(samples * agrees, axis=0, dtype=np.float32)
        total /= np.maximum(agrees.sum(axis=0), 1)
        # Where the reference contains foreground motion, retain its pixels.
        use_fusion = (np.max(abs(reference - center), axis=-1) <= threshold)[..., None]
        result[top:bottom, x0:x1] = np.where(use_fusion, total, reference).round().astype(np.uint8)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--threshold", type=float, default=36, help="8-bit RGB residual limit")
    parser.add_argument("frames", nargs="+", type=Path, help="reference JPEG followed by burst members")
    args = parser.parse_args()
    if not 3 <= len(args.frames) <= 8 or args.threshold <= 0:
        parser.error("provide 3–8 frames and a positive residual threshold")
    if args.out.resolve() in {frame.resolve() for frame in args.frames} or args.out.exists():
        parser.error("use a new output file")
    start = time.perf_counter()
    ref = load(args.frames[0])
    if min(ref.shape[:2]) < 32:
        parser.error("frames must be at least 32 pixels wide and high")
    step = max(1, max(ref.shape[:2]) // 1600)
    ref_fft = np.fft.rfft2(registration_image(ref, step))
    ref_sharp = sharpness(ref)
    accepted = [(ref, 0, 0)]
    measurements = []
    for path in args.frames[1:]:
        frame = load(path)
        if frame.shape != ref.shape:
            parser.error(f"different dimensions in {path}")
        (dy, dx), confidence = offset(ref_fft, registration_image(frame, step))
        dy, dx = dy * step, dx * step
        sharp = sharpness(frame) / max(ref_sharp, 0.1)
        keep = confidence >= 10 and sharp >= 0.85 and max(abs(dx), abs(dy)) <= min(ref.shape[:2]) / 10
        if keep:
            accepted.append((frame, dy, dx))
        measurements.append(dict(frame=path.name, dx=dx, dy=dy, confidence=round(confidence, 2),
                                 sharpness_ratio=round(sharp, 3), accepted=keep))
    if len(accepted) < 3:
        raise SystemExit("fewer than three usable frames")
    result = fuse(ref, accepted, args.threshold)
    Image.fromarray(result).save(args.out, quality=96, subsampling=0)
    peak = resource.getrusage(resource.RUSAGE_SELF).ru_maxrss
    print(json.dumps(dict(runtime_seconds=round(time.perf_counter() - start, 3),
                          peak_rss_bytes=peak if sys.platform == "darwin" else peak * 1024,
                          used=len(accepted), threshold=args.threshold, frames=measurements), indent=2))


if __name__ == "__main__":
    main()
