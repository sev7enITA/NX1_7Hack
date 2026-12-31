"""1.6.1 QEMU ARM regression suite for R1-R5 (touch-session, menu, viewer, stack, cliprate, keys, save_logs)."""

import fcntl
import hashlib
import os
from pathlib import Path
import shutil
import signal
import struct
import subprocess
import tempfile
import time
from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
VERSION = (ROOT / "VERSION").read_text().strip()
SYSROOT = Path("/camera-root") if Path("/camera-root/lib/ld-2.13.so").exists() else ROOT / "build/sysroot"
LD = [
    str(SYSROOT / "lib/ld-2.13.so"),
    "--library-path",
    f"{SYSROOT / 'lib'}:{SYSROOT / 'usr/lib'}",
]


def until(condition, timeout=6.0, msg="timed out"):
    end = time.monotonic() + timeout
    while not condition():
        if time.monotonic() > end:
            raise AssertionError(msg)
        time.sleep(0.025)


def test_touch_session_12_cases():
    """All 10 Beta 4 +s3 sysfs contract cases + R1 (7h-viewer) + R4 (replacement window handoff)."""
    fixture_bin = ROOT / "build/touch-fixture"
    subprocess.run(
        [
            "arm-linux-gnueabi-gcc",
            "-O2",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-march=armv7-a",
            "-mfloat-abi=softfp",
            "-mfpu=neon",
            f'-DNX7_VERSION="{VERSION}"',
            "-DFIXTURE",
            "-o",
            str(fixture_bin),
            str(ROOT / "src/mods/7h-touch-session.c"),
            "-static",
        ],
        check=True,
    )

    def run_case(label, mask="1", vdd="1", expected="observe", mode="normal", binary_name="menu"):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            panel = root / "sys/bus/i2c/drivers/mms_ts/2-0048"
            panel.mkdir(parents=True)
            for directory in ("bin", "proc", "tmp", "mnt/mmc/7hack/logs"):
                (root / directory).mkdir(parents=True)
            probe = root / "bin/sh"
            probe.write_text("#!/bin/sh\n" + ("exit 1\n" if mode == "evf" else "exit 0\n"))
            probe.chmod(0o755)
            maskfile = panel / "mask"
            if mask is not None:
                maskfile.write_text(mask + "\n")
            stamp = maskfile.stat().st_mtime_ns if maskfile.exists() else None
            (panel / "vddcntl").write_text(vdd + "\n")
            (root / "proc/interrupts").write_text(" CPU0 CPU1\n243:  12 3 gpio mms_ts\n")
            (root / "proc/uptime").write_text("45.00 80.90\n")
            log = root / "mnt/mmc/7hack/logs/touch-s3.log"

            def report():
                return log.read_text() if log.exists() else ""

            is_viewer = "7h-viewer" in binary_name
            pid_name = "7h-viewer.pid" if is_viewer else "7h-menu.pid"
            touch_name = "7h-viewer.touch" if is_viewer else "7h-menu.touch"
            script = root / binary_name
            script.write_text(
                f'''#!/bin/sh
[ "$FIXTURE_MODE" = early ] && exit 13
echo $$ > "$FIXTURE_ROOT/tmp/{pid_name}"
echo "pid=$$ owner=pending raw_frames=0 taps=0" > "$FIXTURE_ROOT/tmp/{touch_name}"
while [ ! -f "$FIXTURE_ROOT/close" ]; do sleep .025; done
echo "pid=$$ owner=raw raw_frames=2 taps=1" > "$FIXTURE_ROOT/tmp/{touch_name}"
exit 19
'''
            )
            script.chmod(0o755)
            sleeper = None
            with (root / "tmp/7h-touch-s3.lock").open("a") as lock:
                if mode == "busy":
                    fcntl.flock(lock, fcntl.LOCK_EX)
                proc = subprocess.Popen(
                    ["qemu-arm-static", str(fixture_bin), str(script)],
                    env=dict(os.environ, FIXTURE_ROOT=tmp, FIXTURE_MODE=mode),
                )
                try:
                    if mode == "early":
                        assert proc.wait(3) == 13 and "phase=no-ready-window" in report()
                    else:
                        until(lambda: f"phase={expected} " in report(), msg=f"{label}: {report()}")
                        assert f"build={VERSION} " in report(), report()
                        if expected == "unmasked":
                            assert maskfile.read_text() == "0\n"
                        if mode == "remask":
                            maskfile.write_text("1\n")
                            stamp = maskfile.stat().st_mtime_ns
                        if mode == "handoff":
                            # Replacement live window claims /tmp/7h-viewer.pid before Window A exits
                            sleeper = subprocess.Popen(["sleep", "5"])
                            (root / "tmp/7h-viewer.pid").write_text(f"{sleeper.pid}\n")
                        (root / "proc/interrupts").write_text(" CPU0 CPU1\n243:  15 4 gpio mms_ts\n")
                        if mode == "signal":
                            proc.send_signal(signal.SIGTERM)
                        else:
                            (root / "close").touch()
                        assert proc.wait(4) == (143 if mode == "signal" else 19)
                        assert "irq=15 " in report() and "irq=19 " in report()
                        if mode != "signal":
                            assert "taps=1" in report().splitlines()[-1]
                    if mask is None:
                        assert not maskfile.exists()
                    elif mode == "handoff":
                        assert maskfile.read_text() == "0\n", "handoff must preserve unmasked=0 for replacement window"
                        assert "phase=handoff " in report(), report()
                    else:
                        assert maskfile.read_text() == mask + "\n"
                        if expected != "unmasked" or mode == "remask":
                            assert maskfile.stat().st_mtime_ns == stamp
                    if expected == "unmasked" and mode not in ("remask", "handoff"):
                        assert "phase=restored" in report()
                finally:
                    (root / "close").touch()
                    if sleeper is not None:
                        sleeper.terminate()
                        sleeper.wait(3)
                    if proc.poll() is None:
                        proc.terminate()
                        proc.wait(5)
        print("PASS [touch-session]", label)

    run_case("1. masked panel, two CPU IRQ counts, restore", expected="unmasked")
    run_case("2. already unmasked", mask="0")
    run_case("3. panel power off", vdd="0")
    run_case("4. unknown mask", mask="?")
    run_case("5. absent sysfs interface", mask=None)
    run_case("6. LCD switches to EVF before unmask", mode="evf", expected="lcd-unconfirmed")
    run_case("7. concurrent window", mode="busy", expected="lock-busy")
    run_case("8. system remasks the panel", expected="unmasked", mode="remask")
    run_case("9. signal and restore", expected="unmasked", mode="signal")
    run_case("10. menu never becomes ready", mode="early")
    run_case("11. R1 7h-viewer supervision unmask + restore", expected="unmasked", binary_name="7h-viewer")
    run_case("12. R4 cross-window replacement handoff preserves mask=0", expected="unmasked", mode="handoff")
    fixture_bin.unlink(missing_ok=True)


def test_menu_renders_and_splash():
    """Verify 7h-menu Home, 7-group SHOOT scroll, Social JPEG, Field Guide, Status, and 7h-popup 1.6.1 splash."""
    menu_bin = ROOT / "build/dyn/7h-menu"
    popup_bin = ROOT / "build/dyn/7h-popup"
    cfg = ROOT / "sdcard/7hack/payload/scripts/menu.7hm"
    with tempfile.TemporaryDirectory() as tmp:
        t = Path(tmp)
        renders = [
            ("home.ppm", ["--test-render", str(cfg), str(t / "home.ppm"), "0", "0", "0", "0"]),
            ("shoot_grp6.ppm", ["--test-render", str(cfg), str(t / "shoot_grp6.ppm"), "1", "6", "0", "1"]),
            ("social.ppm", ["--test-render", str(cfg), str(t / "social.ppm"), "1", "5", "2", "2"]),
            ("help.ppm", ["--test-render-help", str(cfg), str(t / "help.ppm"), "1", "5", "2", "2"]),
            ("status0.ppm", ["--test-render-status", str(t / "status0.ppm"), "0", VERSION, "01.41", "88%", "LCD"]),
        ]
        for name, args in renders:
            r = subprocess.run([*LD, str(menu_bin), *args], capture_output=True, text=True, check=True)
            im = Image.open(t / name)
            assert im.size == (720, 480), (name, im.size, r.stdout)

        # Verify Home differs from Category Groups and Social JPEG (distinct layouts rendered)
        assert (t / "home.ppm").read_bytes() != (t / "shoot_grp6.ppm").read_bytes()
        assert (t / "shoot_grp6.ppm").read_bytes() != (t / "social.ppm").read_bytes()

        # Verify 7h-popup splash renders cleanly with unified 1.6.1 version
        art = ROOT / "sdcard/7hack/payload/art/startup.rgb"
        sp1 = t / "splash_default.ppm"
        sp2 = t / "splash_override.ppm"
        subprocess.run([*LD, str(popup_bin), "--test-render-splash", str(art), str(sp1)], check=True)
        subprocess.run(
            [*LD, str(popup_bin), "--test-render-splash", str(art), str(sp2)],
            env=dict(os.environ, SEVENH_SPLASH_VERSION=f"{VERSION}-custom"),
            check=True,
        )
        assert Image.open(sp1).size == (720, 480)
        assert Image.open(sp2).size == (720, 480)
        assert sp1.read_bytes() != sp2.read_bytes(), "SEVENH_SPLASH_VERSION override must update rendered splash text"
    print(f"PASS [menu + splash] Home, 7-group SHOOT, Social JPEG, Field Guide, Status, and {VERSION} splash renders")


def test_cliprate_v0_v1_and_errors():
    """Verify 7h-cliprate ISO BMFF mvhd v0 (32-bit), v1 (64-bit), and error rejection."""
    clip_bin = ROOT / "build/bin/7h-cliprate"
    with tempfile.TemporaryDirectory() as tmp:
        t = Path(tmp)
        # 1. mvhd v0: timescale=1000, duration=4000 (4.0 s), total file size = 100000 bytes -> 0.20 Mb/s
        mvhd0 = struct.pack(">I4sBBBBIIIII", 108, b"mvhd", 0, 0, 0, 0, 0, 0, 1000, 4000, 0x00010000) + bytes(80)
        moov0 = struct.pack(">I4s", 8 + len(mvhd0), b"moov") + mvhd0
        ftyp = struct.pack(">I4s4sI", 16, b"ftyp", b"mp42", 0)
        pad0 = 100000 - len(ftyp) - len(moov0) - 8
        mp4_v0 = t / "v0.mp4"
        mp4_v0.write_bytes(ftyp + moov0 + struct.pack(">I4s", 8 + pad0, b"mdat") + bytes(pad0))
        out0 = subprocess.check_output([str(clip_bin), str(mp4_v0)], text=True).strip()
        assert out0 == "0.20 Mb/s average, 4.0 s", out0

        # 2. mvhd v1 (64-bit): timescale=90000, duration=900000 (10.0 s), total size = 1250000 bytes -> 1.00 Mb/s
        mvhd1 = struct.pack(">I4sBBBBQQIQI", 120, b"mvhd", 1, 0, 0, 0, 0, 0, 90000, 900000, 0x00010000) + bytes(76)
        moov1 = struct.pack(">I4s", 8 + len(mvhd1), b"moov") + mvhd1
        pad1 = 1250000 - len(ftyp) - len(moov1) - 8
        mp4_v1 = t / "v1.mp4"
        mp4_v1.write_bytes(ftyp + moov1 + struct.pack(">I4s", 8 + pad1, b"mdat") + bytes(pad1))
        out1 = subprocess.check_output([str(clip_bin), str(mp4_v1)], text=True).strip()
        assert out1 == "1.00 Mb/s average, 10.0 s", out1

        # 3. Unfinalized MP4 (no moov) must fail non-zero
        bad = t / "unfinalized.mp4"
        bad.write_bytes(ftyp + struct.pack(">I4s", 108, b"mdat") + bytes(100))
        assert subprocess.run([str(clip_bin), str(bad)], capture_output=True).returncode != 0
    print("PASS [7h-cliprate] mvhd v0, mvhd v1, and unfinalized MP4 handling")


def test_stack_rotated_64mib_fallback():
    """Verify 7h-stack rotated NX1 28MP (>64 MiB crop buffer) Social JPEG falls back to 1/2 DCT decode."""
    stack_bin = ROOT / "build/dyn/7h-stack"
    with tempfile.TemporaryDirectory() as tmp:
        t = Path(tmp)
        # Exact NX1 28MP (6480 x 4320) with EXIF Orientation=6 (90 CW -> 4320 x 6480):
        # 4:5 portrait crop is 4320 x 5400 -> 69,984,000 bytes (> 64 MiB), triggering 1/2 DCT -> 2160 x 2700!
        src = t / "NX1_28MP_ROT.JPG"
        im = Image.new("RGB", (6480, 4320), (40, 110, 200))
        exif = (
            b"Exif\x00\x00II*\x00\x08\x00\x00\x00"
            b"\x01\x00\x12\x01\x03\x00\x01\x00\x00\x00\x06\x00\x00\x00"
            b"\x00\x00\x00\x00"
        )
        im.save(src, "JPEG", quality=82, exif=exif)
        src_sha = hashlib.sha256(src.read_bytes()).hexdigest()

        # 1. Story 9:16 crop (3644 x 6480 -> 70.84 MiB > 64 MiB) -> 1/2 DCT -> 1822 x 3240
        out_story = t / "STORY.JPG"
        r1 = subprocess.run(
            [*LD, str(stack_bin), "pano", "story", str(out_story), str(src)],
            capture_output=True,
            text=True,
            check=True,
        )
        dec1 = Image.open(out_story)
        dec1.load()
        assert dec1.size == (1823, 3240), (dec1.size, r1.stdout)

        # 2. Portrait 4:5 crop (4320 x 5400 -> 69.98 MiB > 64 MiB) -> 1/2 DCT -> 2160 x 2700
        out_port = t / "PORTRAIT.JPG"
        r2 = subprocess.run(
            [*LD, str(stack_bin), "pano", "portrait", str(out_port), str(src)],
            capture_output=True,
            text=True,
            check=True,
        )
        dec2 = Image.open(out_port)
        dec2.load()
        assert dec2.size == (2160, 2700), (dec2.size, r2.stdout)
        assert hashlib.sha256(src.read_bytes()).hexdigest() == src_sha, "Original JPEG modified!"
    print("PASS [7h-stack] NX1 28MP rotated >64 MiB Social JPEG (9:16 & 4:5) 1/2 DCT fallback + source immutability")


def test_keys_power_trace_and_save_logs():
    """Verify 7h-keys POWER-TRACE 1.6.1 TSV output, 128 KiB rotation, and R2 save_logs.sh bundle."""
    keys_bin = ROOT / "build/bin/7h-keys"
    bb = ROOT / "vendor/bin/busybox"
    with tempfile.TemporaryDirectory() as tmp:
        t = Path(tmp)
        sd = t / "sd"
        dev = t / "device"
        shutil.copytree(ROOT / "sdcard/7hack/payload", dev)
        (dev / "bin").mkdir(exist_ok=True)
        shutil.copy(bb, dev / "bin/busybox")
        for b in ("7h-ctl", "7h-keys", "7h-touch-session", "7h-cliprate"):
            shutil.copy(ROOT / "build/bin" / b, dev / "bin" / b)
        (dev / "VERSION").write_text(VERSION + "\n")
        (sd / "7hack/logs").mkdir(parents=True)
        shutil.copy(ROOT / "sdcard/7hack/POWER-TRACE", sd / "7hack/POWER-TRACE")

        # Seed >128 KiB power-b4.tsv to verify .1 rotation on flush
        tsv = sd / "7hack/logs/power-b4.tsv"
        tsv.write_bytes(b"old_trace_line\n" * 9000)  # 135,000 bytes > 131,072

        # Create a FIFO evdev stream for 7h-keys
        fifo = t / "ev0"
        os.mkfifo(fifo)
        st_mock = dev / "bin/st"
        st_mock.write_text("#!/bin/sh\nprintf '\\000LCD\\n'\n")
        st_mock.chmod(0o755)
        popup_mock = dev / "bin/7h-popup"
        popup_mock.write_text("#!/bin/sh\necho \"$1\" >> \"" + str(t / "notices") + "\"\n")
        popup_mock.chmod(0o755)

        env = dict(
            os.environ,
            SEVENH_D=str(dev),
            SEVENH_SD=str(sd),
            SEVENH_ST=str(st_mock),
            SEVENH_KEYS_DEVS=str(fifo),
            SEVENH_KEYS_PID=str(t / "7h-keys.pid"),
            SEVENH_KEYS_STATUS=str(t / "7h-keys.status"),
            SEVENH_FAST_TEST="1",
            PATH=f"{dev / 'bin'}:{os.environ['PATH']}",
        )
        proc = subprocess.Popen(
            [str(keys_bin), str(dev / "scripts")],
            env=env,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        try:
            # Wait for start event to rotate old file into power-b4.tsv.1 and write new start row
            until(
                lambda: (sd / "7hack/logs/power-b4.tsv.1").exists() and tsv.exists() and "start" in tsv.read_text(),
                timeout=6.0,
                msg="7h-keys did not flush rotated start row",
            )
            wfd = os.open(str(fifo), os.O_WRONLY | os.O_NONBLOCK)
            try:
                # Inject KEY_POWER (code=116) press + release
                now = int(time.time())
                ev_press = struct.pack("<IIHHi", now, 0, 1, 116, 1)
                ev_syn = struct.pack("<IIHHi", now, 0, 0, 0, 0)
                ev_rel = struct.pack("<IIHHi", now, 0, 1, 116, 0)
                os.write(wfd, ev_press + ev_syn + ev_rel + ev_syn)
                until(
                    lambda: "power-key" in tsv.read_text() and "power-release" in tsv.read_text(),
                    timeout=6.0,
                    msg="7h-keys did not record power-key / power-release",
                )
                proc.send_signal(signal.SIGTERM)
                proc.wait(4)
            finally:
                os.close(wfd)
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait(3)

        trace_txt = tsv.read_text()
        assert f"version={VERSION}\n" in trace_txt, trace_txt
        assert "watcher-term" in trace_txt, trace_txt
        print(f"PASS [7h-keys] POWER-TRACE start, 128 KiB .1 rotation, power-key/release, watcher-term, version={VERSION}")

        # Now test R2: save_logs.sh exports every diagnostic file into 7hack-logs/<timestamp>/
        (sd / "7hack/logs/touch-s3.log").write_text(f"build={VERSION} phase=restored\n")
        (sd / "7hack/logs/panorama.tsv").write_text("ok\n")
        (sd / "7hack/logs/samsung-look.log").write_text("Standard\n")
        (sd / "7hack/logs/start-20261227.txt").write_text("boot ok\n")
        Path("/tmp/7h-menu.touch").write_text("pid=1 owner=raw\n")
        Path("/tmp/7h-viewer.touch").write_text("pid=2 owner=raw\n")
        Path("/tmp/7h-menu.location").write_text("open Home/none/none\n")
        Path("/tmp/7h-power.phase").write_text("idle\n")

        subprocess.run(["sh", str(dev / "scripts/save_logs.sh")], env=env, check=True)
        bundles = list((sd / "7hack-logs").iterdir())
        assert len(bundles) == 1, bundles
        bdir = bundles[0]
        expected_files = [
            "touch-s3.log",
            "power-b4.tsv",
            "power-b4.tsv.1",
            "panorama.tsv",
            "samsung-look.log",
            "start-20261227.txt",
            "7h-menu.touch",
            "7h-viewer.touch",
            "7h-menu.location",
            "7h-power.phase",
            "processes.txt",
        ]
        missing = [f for f in expected_files if not (bdir / f).exists()]
        assert not missing, f"save_logs.sh missing files: {missing}"
        print("PASS [save_logs.sh R2] Complete diagnostic bundle exported:", ", ".join(expected_files))


if __name__ == "__main__":
    test_touch_session_12_cases()
    test_menu_renders_and_splash()
    test_cliprate_v0_v1_and_errors()
    test_stack_rotated_64mib_fallback()
    test_keys_power_trace_and_save_logs()
    print(f"ALL_161_REGRESSIONS_PASSED version={VERSION}")
