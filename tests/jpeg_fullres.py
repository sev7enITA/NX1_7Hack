from PIL import Image, ImageDraw, JpegImagePlugin
from pathlib import Path
import tempfile, subprocess, hashlib

t = tempfile.TemporaryDirectory()
root = Path(t.name)
ld = [
    "/camera-root/lib/ld-2.13.so",
    "--library-path",
    "/camera-root/lib:/camera-root/usr/lib",
]
b = Path("build/sdcard/7hack/bin")
src = root / "NX1.JPG"
im = Image.new("RGB", (6480, 4320), "#e1ba91")
draw = ImageDraw.Draw(im)
for i in range(0, 6480, 15):
    draw.line([(i, 0), (6480 - i, 4320)], fill=(45, i % 256, 195), width=6)
im.save(src, quality=95)
orig = hashlib.sha256(src.read_bytes()).digest()
for mode, vals in [
    ("recompress", ["none", "low", "med", "high"]),
    (
        "lut",
        ["builtin:tri-x", "builtin:portra", "fuji_classic_chrome", "lumix_blockbuster"],
    ),
    (
        "lut-preview",
        ["builtin:tri-x", "builtin:portra", "fuji_classic_chrome", "lumix_blockbuster"],
    ),
]:
    for val in vals:
        lut = "build/sdcard/7hack/payload/luts/" + val + ".cube" if "_" in val else val
        out = root / "copy.JPG"
        r = subprocess.run(
            [*ld, b / "7h-stack", mode, lut, out, src], capture_output=True, timeout=60
        )
        assert r.returncode == 0, r.stderr
        with Image.open(out) as copy:
            copy.load()
            if mode == "lut-preview":
                assert copy.width <= 960 and copy.height <= 720
            else:
                assert copy.size == (6480, 4320)
            if mode == "recompress":
                assert (
                    JpegImagePlugin.get_sampling(copy)
                    == {"none": 0, "low": 0, "med": 1, "high": 2}[val]
                )
            print(mode, val, copy.size, out.stat().st_size, flush=True)
        out.unlink()
        assert orig == hashlib.sha256(src.read_bytes()).digest()
print("PASS 12 full-resolution input tests")
