#!/usr/bin/env python3
"""Verify the NX1 JPEG encoder, playback decoder and HUD with synthetic grids.

Run on the camera ABI with Pillow on the host. For QEMU, set PANO_RUNNER to
'qemu-arm-static /camera-root/lib/ld-2.13.so --library-path /camera-root/lib:/camera-root/usr/lib'.
"""
import os
from pathlib import Path
import shlex
import shutil
import struct
import subprocess
import tempfile
import time
import unittest

from PIL import Image, ImageChops, ImageDraw, ImageOps, ImageStat


ROOT = Path(__file__).resolve().parents[1]
RUNNER = shlex.split(os.environ.get("PANO_RUNNER", ""))


class PanoramaTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.work = Path(tmp.name)

    def run_camera(self, executable, *args, **kwargs):
        return subprocess.run([*RUNNER, str(ROOT / "build/dyn" / executable), *map(str, args)],
                              text=True, capture_output=True, timeout=30, **kwargs)

    def grid(self, stem, width, height, orientation):
        image = Image.new("RGB", (width, height), "#faf2da")
        draw = ImageDraw.Draw(image)
        for i in range(0, width, 40):
            draw.line((i, 0, i, height - 1), "#6244b0", width=2)
        for i in range(0, height, 40):
            draw.line((0, i, width - 1, i), "#188256", width=2)
        draw.rectangle((0, 0, width//3, height//4), fill="#cf4f28")
        draw.rectangle((width*2//3, height//2, width, height), fill="#2561c1")
        orientation_tags = Image.Exif()
        orientation_tags[0x112] = orientation
        path = self.work / f"{stem}.JPG"
        image.save(path, quality=98, subsampling=0, exif=orientation_tags)
        return path

    def test_jpeg_and_playback(self):
        evidence = os.environ.get("PANO_EVIDENCE")
        if evidence:
            Path(evidence).mkdir(parents=True, exist_ok=True)
        for dims in ((720, 480), (720, 405), (480, 720)):
            for orientation in (1, 2, 3, 4, 5, 6, 7, 8):
                stem = f"{dims[0]}x{dims[1]}-o{orientation}"
                source = self.grid(stem, *dims, orientation)
                original = source.read_bytes()
                visual = ImageOps.exif_transpose(Image.open(source))
                for preset, ratio in (("xpan", 65 / 24), ("219", 21 / 9)):
                    with self.subTest(dims=dims, orientation=orientation, preset=preset):
                        output = self.work / f"{stem}-{preset}.JPG"
                        result = self.run_camera("7h-stack", "pano", preset, output, source)
                        self.assertEqual(result.returncode, 0, result.stderr)
                        self.assertEqual(source.read_bytes(), original)
                        cropped = Image.open(output)
                        cropped.load()
                        self.assertLessEqual(abs(cropped.height - cropped.width / ratio), 0.5)
                        x = (visual.width - cropped.width) // 2
                        y = (visual.height - cropped.height) // 2
                        expected = visual.crop((x, y, x + cropped.width, y + cropped.height))
                        self.assertLess(max(ImageStat.Stat(ImageChops.difference(cropped, expected)).mean), 4.0)
                        exif = cropped.getexif()
                        self.assertEqual((exif[0x112], exif[0x100], exif[0x101]), (1, *cropped.size))
                        self.assertEqual((exif.get_ifd(0x8769)[0xa002], exif.get_ifd(0x8769)[0xa003]), cropped.size)
                        if orientation in (1, 6):
                            playback = self.work / f"{stem}-{preset}-playback.ppm"
                            viewer = self.run_camera("7h-viewer", "--test-view", output, playback)
                            self.assertIn("err=0", viewer.stdout, viewer.stderr)
                            if evidence and (orientation == 1 or dims == (720, 480)):
                                for asset in (source, output):
                                    (Path(evidence) / asset.name).write_bytes(asset.read_bytes())

    def test_hud_uses_visible_image(self):
        for w, h, expected in ((720, 480, (0, 107, 720, 373)),
                               (720, 404, (0, 107, 720, 373)),
                               (480, 720, (200, 181, 520, 299))):
            for portrait in (False, True):
                with self.subTest(w=w, h=h, portrait=portrait):
                    fixture = self.work / "frame.nx7l"
                    fixture.write_bytes(struct.pack("<4sIII", b"NX7L", w, h, 1) + bytes(w*h*3//2))
                    output = self.work / "guide.ppm"
                    args = ("--portrait",) if portrait else ()
                    result = self.run_camera("7h-hud", *args, "--test-render", "guide:xpan", output,
                                             env=dict(os.environ, SEVENH_LV_FILE=str(fixture)))
                    self.assertEqual(result.returncode, 0, result.stderr)
                    guide = Image.open(output)
                    bounds = ImageChops.difference(guide, Image.new("RGB", guide.size, guide.getpixel((0, 0)))).getbbox()
                    if not portrait:
                        self.assertEqual(bounds, expected)
                    else:
                        x0, y0, x1, y1 = bounds
                        self.assertAlmostEqual((y1-y0)/(x1-x0), 65/24, places=1)

    def test_truncated_source_is_rejected(self):
        source = self.grid("truncated", 720, 480, 1)
        source.write_bytes(source.read_bytes()[:-24])
        result = self.run_camera("7h-stack", "pano", "xpan", self.work / "out.JPG", source)
        self.assertNotEqual(result.returncode, 0)

    @unittest.skipUnless(shutil.which("busybox"), "shell integration needs BusyBox")
    def test_export_publication_and_cleanup(self):
        device = self.work / "device"
        card = self.work / "card"
        scripts = device / "scripts"
        binary = device / "bin"
        dcim = card / "DCIM" / "100 PHOTO"
        scripts.mkdir(parents=True)
        binary.mkdir()
        dcim.mkdir(parents=True)
        for name in ("env", "stack_common", "panorama", "stop_job"):
            shutil.copyfile(ROOT / "sdcard/7hack/payload/scripts" / (name + ".sh"), scripts / (name + ".sh"))
        test_ctl = os.environ.get("TEST_JOB_CTL", str(ROOT / "build/bin/7h-ctl"))
        (binary / "7h-ctl").symlink_to(test_ctl)
        source = self.grid("source", 720, 480, 1)
        original = source.read_bytes()
        shutil.copyfile(source, dcim / "SAM 0001.JPG")
        (dcim / "SAM 0001.SRW").write_bytes(b"II*\0" + bytes(1024))
        originals = {p.name: p.read_bytes() for p in dcim.iterdir()}
        worker = binary / "7h-stack"
        worker.write_text("#!/bin/sh\n"
                          "case \"$PAN_TEST\" in\n"
                          "  full) ulimit -f 1 ;;\n"
                          "  slow) printf partial > \"$3\"; exec sleep 30 ;;\n"
                          "esac\n"
                          f'exec {shlex.join([*RUNNER, str(ROOT / "build/dyn/7h-stack")])} "$@"\n')
        worker.chmod(0o755)
        env = dict(os.environ, SEVENH_D=str(device), SEVENH_SD=str(card), NX7_TEST_MSG="1",
                   SEVENH_BUSY_FILE=str(self.work / "job"))
        command = ["sh", str(scripts / "panorama.sh"), "xpan"]
        directory = card / "DCIM" / "1017HACK"
        for mode, status in (("", 0), ("full", 1), ("", 0)):
            result = subprocess.run(command, env=dict(env, PAN_TEST=mode), capture_output=True,
                                    timeout=10)
            self.assertEqual(result.returncode, status, result.stdout + result.stderr)
            self.assertFalse(list(directory.glob("*.7h-part.*")))
        job = subprocess.Popen(command, env=dict(env, PAN_TEST="slow"), stdout=subprocess.DEVNULL,
                               stderr=subprocess.DEVNULL, start_new_session=True)
        try:
            deadline = time.monotonic() + 5
            while not list(directory.glob("*.7h-part.*")) and time.monotonic() < deadline:
                time.sleep(0.05)
            self.assertTrue(list(directory.glob("*.7h-part.*")))
            stop = subprocess.run(["sh", str(scripts / "stop_job.sh")], env=env, capture_output=True, timeout=8)
            self.assertEqual(stop.returncode, 0, stop.stdout + stop.stderr)
            self.assertEqual(job.wait(timeout=5), 130)
        finally:
            if job.poll() is None:
                job.terminate()
                job.wait(timeout=5)
        self.assertFalse(list(directory.glob("*.7h-part.*")))
        self.assertEqual(sorted(p.name for p in directory.iterdir()), ["PAN_0001.JPG", "PAN_0002.JPG"])
        lines = (card / "7hack/logs/panorama.tsv").read_text().splitlines()
        self.assertEqual([line.split("\t")[2:4] for line in lines],
                         [["0", "complete"], ["1", "encode"], ["0", "complete"], ["130", "cancelled"]])
        self.assertTrue(lines[0].endswith("DCIM/1017HACK/PAN_0001.JPG"))
        self.assertEqual({p.name: p.read_bytes() for p in dcim.iterdir()}, originals)
        self.assertEqual((dcim / "SAM 0001.JPG").read_bytes(), original)
        evidence = os.environ.get("PANO_SESSION")
        if evidence:
            shutil.copytree(card, evidence, dirs_exist_ok=True)


if __name__ == "__main__":
    unittest.main()
