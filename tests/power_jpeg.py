"""Run in a disposable Linux container with the NX1 loader, qemu-arm and the staged ZIP."""

from pathlib import Path
import tempfile, subprocess, shutil, struct, os, time, zipfile, hashlib
from PIL import Image

w = tempfile.TemporaryDirectory()
root = Path(w.name)
sd = root / "sd"
version = Path("VERSION").read_text().strip()
with zipfile.ZipFile(f"build/NX1-7Hack-{version}-sdcard.zip") as z:
    z.extractall(sd)
device = sd / "7hack/payload"
s = device / "scripts"
b = device / "bin"
job = root / "busy"
shutil.copytree(sd / "7hack/bin", b)
for f in [*b.iterdir(), *s.glob("*.sh")]:
    f.chmod(0o755)
ld = [
    "/camera-root/lib/ld-2.13.so",
    "--library-path",
    "/camera-root/lib:/camera-root/usr/lib",
]
env = dict(
    os.environ,
    SEVENH_D=str(device),
    SEVENH_SD=str(sd),
    SEVENH_BUSY_FILE=str(job),
    SEVENH_ST=str(b / "st"),
    SEVENH_DYN_RUN=" ".join(ld),
    SEVENH_KEYS_DEVS=str(root / "keys"),
    SEVENH_CGROUP="/dev/null",
    FIX=str(root),
    PATH=str(b) + ":" + os.environ["PATH"],
)


def write(f, code):
    f.write_text("#!/bin/sh\n" + code + "\n")
    f.chmod(0o755)


write(
    b / "st",
    r"""echo "$*" >>"$FIX/st.log"
case "$*" in *MONITOROUT*) case "$DISPLAY_MODE" in hung) exec sleep 45;; *) printf '\000%s\n' "${DISPLAY_MODE:-LCD}";; esac;; esac""",
)
write(b / "7h-popup", 'echo "$1" >>"$FIX/notices"')


def run(script, *args, ok=0, **params):
    r = subprocess.run(
        ["sh", s / (script + ".sh"), *args],
        capture_output=True,
        env=dict(env, **params),
        timeout=10,
    )
    assert r.returncode == ok, (script, r.returncode, r.stdout, r.stderr)
    return r.stdout + r.stderr


def await_text(path, phrase):
    for i in range(120):
        if path.exists() and phrase in path.read_text():
            return
        time.sleep(0.05)
    raise AssertionError((path, phrase))


event = struct.pack("<iiHHi", 0, 0, 1, 116, 1)
(root / "keys").write_bytes(event)
r = subprocess.run(
    [*ld, b / "7h-menu", "--test-nav", s / "menu.7hm", root / "keys"],
    capture_output=True,
    check=True,
)
assert b"exited=1" in r.stdout
p = subprocess.Popen(
    ["sh", s / "bulb.sh", "25"],
    env=dict(env, SEVENH_FAST_TEST="1"),
    start_new_session=True,
)
await_text(root / "st.log", "key push s2")
keys = subprocess.Popen([b / "7h-keys", s], env=env)
try:
    assert p.wait(timeout=8) == 130
    await_text(Path("/tmp/7h-power.log"), "stopped=1")
    assert (root / "st.log").read_text().splitlines()[-2:] == [
        "key release s2",
        "key release s1",
    ]
    assert not job.exists() and Path("/tmp/7h-hud.stop").exists()
    print(
        "PASS ARM KEY_POWER routes via watcher, exits menu, stops Bulb, releases S2/S1, sets HUD stop"
    )
finally:
    keys.terminate()
    keys.wait(timeout=4)
    if p.poll() is None:
        p.terminate()
write(
    root / "worker",
    """trap "" TERM
echo $$ > "$FIX/worker.pid"
exec sleep 35""",
)
p = subprocess.Popen(
    [
        "sh",
        "-c",
        '. "$SEVENH_D/scripts/env.sh"; busy_watch_start Test && job_run "$FIX/worker"',
    ],
    env=dict(env, SEVENH_FAST_TEST="1"),
    start_new_session=True,
)
await_text(root / "worker.pid", "")
time.sleep(0.15)
assert b"stopped=1" in run("stop_job", SEVENH_FAST_TEST="1")
assert p.wait(timeout=3) == 130 and not job.exists()
assert not Path("/proc/" + (root / "worker.pid").read_text().strip()).exists()
print("PASS cancellation reaps a worker that ignores TERM")
# Simulate a live watcher with a known executable path and validate the manual isolation path.
shutil.copy("/bin/sleep", b / "7h-keys")
proc = subprocess.Popen([b / "7h-keys", "15"])
Path("/tmp/7h-keys.pid").write_text(str(proc.pid))
run("pause_session")
assert proc.wait(timeout=2) == -15
print("PASS explicit pause stops only the verified watcher fixture")
run("lut_develop", "select", "builtin:tri-x", "B&W")
for mode in ("EVF", "unknown", "hung"):
    start = time.monotonic()
    assert b"NO_LCD" in run("lut_develop", "preview", DISPLAY_MODE=mode, ok=1)
    assert time.monotonic() - start < 5 and not job.exists()
    assert "rear LCD" in Path("/tmp/7h-jpeg-last").read_text()
    run("viewer", "dcim", "img", DISPLAY_MODE=mode, ok=1)
    run("status", DISPLAY_MODE=mode, ok=1)
assert not any(
    "app disp" in x or "lcd off" in x or "app led" in x
    for x in (root / "st.log").read_text().splitlines()
)
print(
    "PASS EVF, unknown and blocked display query never force screen, viewer, status or preview"
)
run("jpeg_comp", "recompress", "med", ok=1)
assert not job.exists()
dc = sd / "DCIM/100PHOTO"
dc.mkdir(parents=True)
src = dc / "NX_0001.JPG"
Image.new("RGB", (800, 480), "#cc4455").save(src)
original = src.read_bytes()
src.write_bytes(original[:-90])
for script in [("lut_develop", "develop"), ("jpeg_comp", "recompress", "high")]:
    run(*script, ok=1)
    assert not job.exists() and not list((sd / "DCIM/1017HACK").iterdir())
src.write_bytes(original)
for i in range(3):
    run("jpeg_comp", "recompress", "low")
    assert not job.exists()
assert src.read_bytes() == original and len(list((sd / "DCIM/1017HACK").iterdir())) == 3
print(
    "PASS no JPEG, truncated JPEG x2, three immediate valid exports, no partial files"
)
look = device / "state/jpeg_look"
look.unlink()
look.mkdir()
run("lut_develop", "select", "builtin:tri-x", "B&W", ok=1)
assert not list(look.iterdir())
(sd / "7hack/screen.created").mkdir()
run("camera_mod", "screen", "on", ok=1)
assert not (sd / "save_screen_enable.txt").exists()
print("PASS broken preset state and failed marker creation do not report success")

# Challenge review hypotheses against the actual packaged scripts.
import fcntl

with Path(str(job) + ".lock").open("a") as owner:
    fcntl.flock(owner, fcntl.LOCK_EX | fcntl.LOCK_NB)
    run("jpeg_comp", "recompress", "low", ok=1)
    assert len(list((sd / "DCIM/1017HACK").iterdir())) == 3
    assert "Another 7Hack job" in (root / "notices").read_text()
assert src.read_bytes() == original
print("PASS competing JPEG writer refused while the shared job lock is held")
run("hud", "guide", "thirds", SEVENH_DRY_HUD="1")
run("scopes", "waveform", SEVENH_DRY_HUD="1")
run("scopes", "none", SEVENH_DRY_HUD="1")
hud = (device / "state/hud.conf").read_text().splitlines()
assert "GUIDE=thirds" in hud and "SCOPE=none" in hud
print("PASS disabling scopes keeps an explicitly selected thirds guide")
write(
    b / "prefman",
    'if [ "$1" = get ]; then echo "value = 0"; else touch "$FIX/write"; fi',
)
run("camera_mod", "status")
assert (root / "notices").read_text().splitlines()[-1].count("restore: no") == 2
for mod in ("nolens", "norec"):
    run("camera_mod", mod, "restore", ok=1)
assert not (root / "write").exists()
print("PASS no original preference log means no restore or preference write")
