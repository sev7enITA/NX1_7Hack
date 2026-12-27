"""Run inside isolated Linux container with qemu-arm binfmt, NX1 sysroot and Pillow."""

import re, hashlib, json, os, shlex, shutil, struct, subprocess, tempfile, time, zipfile
from pathlib import Path
from PIL import Image, ImageDraw, JpegImagePlugin

root = Path.cwd()
version = (root / "VERSION").read_text().strip()
package = root / f"build/NX1-7Hack-{version}-sdcard.zip"
out = root / "build/workflows.json"
sysroot = Path("/camera-root") if Path("/camera-root/lib/ld-2.13.so").exists() else root / "build/sysroot"
ld = [
    str(sysroot / "lib/ld-2.13.so"),
    "--library-path",
    f"{sysroot / 'lib'}:{sysroot / 'usr/lib'}",
]
tmp = tempfile.TemporaryDirectory()
t = Path(tmp.name)
sd = t / "sd"
with zipfile.ZipFile(package) as z:
    assert z.testzip() is None
    z.extractall(sd)
device = t / "device"
shutil.copytree(sd / "7hack/payload", device)
b = device / "bin"
s = device / "scripts"
menu = s / "menu.7hm"
shutil.copytree(sd / "7hack/bin", b, dirs_exist_ok=True)
shutil.copy(sd / "7hack/VERSION", device)
assert (device / "VERSION").read_text().strip() == version
for path in list(b.iterdir()) + list(s.glob("*.sh")):
    path.chmod(0o755)
for folder in ["log", "state", "config"]:
    (device / folder).mkdir(exist_ok=True)
orig = sd / "DCIM/100PHOTO"
orig.mkdir(parents=True)
img = Image.new("RGB", (480, 320), "#185cca")
draw = ImageDraw.Draw(img)
for x in range(0, 480, 12):
    draw.line((x, 0, 480 - x, 320), fill=(255, x % 256, 80), width=4)
for i in range(6):
    img.save(orig / f"SAM_{i:04}.JPG", quality=97)
(orig / "SAM_0005.SRW").write_bytes(b"II*\0" + bytes(2000))
mvhd = struct.pack(">I4sBBBBIIIII", 108, b"mvhd", 0, 0, 0, 0, 0, 0, 1000, 2000, 0x00010000) + bytes(80)
moov = struct.pack(">I4s", 8 + len(mvhd), b"moov") + mvhd
ftyp = struct.pack(">I4s4sI", 16, b"ftyp", b"mp42", 0)
mdat = struct.pack(">I4s", 50008, b"mdat") + bytes(50000)
(orig / "SAM_0006.MP4").write_bytes(ftyp + moov + mdat)


def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


originals = {p: digest(p) for p in orig.iterdir()}
lv = t / "frame.nx7l"
lv.write_bytes(
    struct.pack("<4sIII", b"NX7L", 480, 320, 1)
    + bytes(range(240)) * 640
    + bytes([128]) * 76800
)
env = dict(
    os.environ,
    SEVENH_D=str(device),
    SEVENH_SD=str(sd),
    SEVENH_ST=str(b / "st"),
    SEVENH_BUSY_FILE=str(t / "job"),
    SEVENH_LV_FILE=str(lv),
    SEVENH_DYN_RUN=" ".join(ld),
    SEVENH_DRY_HUD="1",
    SEVENH_FAST_TEST="poll",
    SEVENH_TRIGGER_DIRECT="1",
    FIX=str(t),
    PATH=str(b) + ":" + os.environ["PATH"],
)


def fixture(name, body):
    p = b / name
    if p.exists():
        p.rename(t / name)
    p.write_text("#!/bin/sh\n" + body + "\n")
    p.chmod(0o755)


fixture(
    "st",
    r"""echo "$*" >>"$FIX/st.log"
case "$*" in
  *MONITOROUT*) printf '\000%s\n' "${PANEL:-LCD}" ;;
  *'bat get_soc'*) echo 63 ;;
  *'af pos'*) echo "fcs_pos 1120" ;;
  *'util wperf'*) echo "Write: 31 MB/s" ;;
  'app nx capture single') cp "$SEVENH_SD/DCIM/100PHOTO/SAM_0005.JPG" "$SEVENH_SD/DCIM/100PHOTO/NEW_$$.JPG" ;;
esac""",
)
fixture("popup_ok", "exit 0")
fixture(
    "popup_entry",
    'case "$1" in Frame*) echo 25;; Shutter*) echo 180;; *) echo 1;; esac',
)
fixture(
    "prefman",
    """if [ "$1" = set ]; then echo "$5" > "$FIX/pref-$3"; else echo "value = $(cat "$FIX/pref-$3" 2>/dev/null || echo 0)"; fi""",
)
fixture("7h-popup", 'echo "$1" >> "$FIX/notices"')
runner = "exec " + " ".join(ld) + " "
fixture(
    "7h-menu",
    runner
    + ''' "$FIX/7h-menu" --test-render-status "$FIX/status.ppm" 0 "${@:2}"'''.replace(
        '"${@:2}"', '"$2" "$3" "$4" "$5" "$6" "$7" "$8"'
    ),
)
fixture(
    "7h-viewer",
    """if [ "$1" = --look-preview ]; then
 """
    + runner
    + """ "$FIX/7h-viewer" --test-look-preview "$2" "$3" "$4" "$FIX/after.ppm" "$FIX/before.ppm"
fi
"""
    + runner
    + ''' "$FIX/7h-viewer" --test-render "$2" "$FIX/view.ppm" "$4" "$6" "$8"''',
)
fixture(
    "7h-ctl",
    r"""if [ "$1" != wait-shutter ]; then exec "$FIX/7h-ctl" "$@"; fi
for i in $(seq 1 "$COUNT"); do
  f="$SEVENH_SD/DCIM/100PHOTO/MOCK_$$_$i"
  [ "$FMT" = raw ] || cp "$SEVENH_SD/DCIM/100PHOTO/SAM_0005.JPG" "$f.JPG"
  [ "$FMT" = jpeg ] || cp "$SEVENH_SD/DCIM/100PHOTO/SAM_0005.SRW" "$f.SRW"
done""",
)
entries = []
rows = []
for line in menu.read_text().splitlines():
    p = line.split("|")
    if p[0] == "cat":
        c = p[3]
        ci = 0 if not entries else ci + 1
        gi = -1
    if p[0] == "grp":
        g = p[1]
        gi += 1
        ii = -1
    if p[0] in ("act", "chk"):
        ii += 1
        entries.append(
            dict(
                cat=c, group=g, label=p[1], command=p[2], hint=p[3], ci=ci, gi=gi, ii=ii
            )
        )
assert len(entries) == 104


def run(args, **kw):
    return subprocess.run(
        args, capture_output=True, text=True, timeout=22, env=env, **kw
    )


def native(tool, *args):
    r = run([*ld, str(tool), *map(str, args)])
    assert r.returncode == 0, (args, r.stderr, r.stdout)
    return r.stdout.strip()


def drive(entry):
    cmd = entry["command"]
    a = shlex.split(cmd)
    script = s / a[0]
    assert script.exists()
    for dy in (7, -62):
        val = native(
            t / "7h-menu", "--test-tap", menu, entry["ci"], entry["gi"], entry["ii"], dy
        )
        assert val == ("dispatch=" + cmd if dy == 7 else ""), (cmd, val)
    if a[0] == "remote_shoot.sh":
        env.update(FMT=a[2], COUNT="1")
    if cmd.startswith("sd_benchmark.sh burst"):
        env.update(FMT=a[2], COUNT="8")
    path = sd / "DCIM/1017HACK"
    before = set(path.glob("*.JPG"))
    (t / "notices").write_text("")
    trace = sd / "7hack/logs/trace.log"
    if trace.exists():
        trace.unlink()
    run_output = native(
        root / "build/menu-dispatch",
        "--test-tap",
        menu,
        entry["ci"],
        entry["gi"],
        entry["ii"],
        7,
    )
    assert run_output == "dispatch=" + cmd
    deadline = time.monotonic() + 26
    while not trace.exists() or not trace.stat().st_size:
        if time.monotonic() > deadline:
            raise AssertionError(("Missing trace", cmd))
        time.sleep(0.025)
    raw = trace.read_text()
    m = re.match(r"\[\d+ ms=(\d+)\] exit=(\d+) cmd=(.*)", raw)
    assert m and m[3] == '"' + str(s) + '"/' + cmd, raw
    entry["elapsed_ms"] = int(m[1])
    entry["dispatch"] = "ARM trace"
    r = subprocess.CompletedProcess(cmd, int(m[2]), raw.partition("\n")[2], "")

    guard = cmd in [
        "ssh_access.sh start",
        "telnet_now.sh",
        "webremote.sh start",
        "ota.sh menu-confirm",
        "ota.sh menu-rollback",
        "pause_session.sh",
    ]
    entry.update(
        rc=r.returncode,
        output=(r.stdout + " " + r.stderr).strip()[-530:].replace(str(t), "<lab>"),
        notice=(t / "notices").read_text().strip()[-180:],
        guard=guard,
    )
    assert (r.returncode != 0) == guard, (cmd, r.returncode, entry["output"])
    if a[0] in ["hud.sh", "scopes.sh"]:
        conf = dict(
            x.split("=", 1)
            for x in (device / "state/hud.conf").read_text().splitlines()
        )
        if a[0] == "scopes.sh":
            assert conf["SCOPE"] == a[1]
        elif a[1] == "off":
            assert conf["SCOPE"] == conf["GUIDE"] == "none"
        else:
            assert conf[a[1].upper()] == a[2]
        mode = conf["SCOPE"] if a[0] == "scopes.sh" else "guide:" + conf["GUIDE"]
        if mode not in ("none", "guide:none"):
            native(b / "7h-hud", "--test-render", mode, t / "hud.ppm")
            Image.open(t / "hud.ppm").load()
        entry["hud"] = conf
    if cmd.startswith("camera_mod.sh"):
        if a[1] in ("norec", "nolens"):
            assert (
                t / ("pref-" + {"norec": "0x306d", "nolens": "0x3071"}[a[1]])
            ).read_text().strip() == ("1" if a[2] == "on" else "0")
        elif a[1] == "screen":
            assert (sd / "save_screen_enable.txt").exists() == (a[2] == "on")
    if cmd.startswith("lut_develop.sh select"):
        assert (device / "state/jpeg_look").read_text().splitlines() == a[2:]
    if cmd == "lut_develop.sh preview":
        assert (t / "before.ppm").read_bytes() != (t / "after.ppm").read_bytes()
    if guard:
        reason = {
            "ssh_access.sh start": "disabled",
            "webremote.sh start": "requires",
            "telnet_now.sh": "marker",
            "ota.sh menu-confirm": "No trial",
            "ota.sh menu-rollback": "unavailable",
            "pause_session.sh": "PID unavailable",
        }[cmd]
        assert reason in entry["notice"], entry
    if cmd == "about.sh":
        assert "Fabrizio Degni" in entry["notice"] and version in entry["notice"]
    if cmd == "cliprate.sh":
        assert "SAM_0006.MP4:" in entry["notice"] and "Mb/s average, 2.0 s" in entry["notice"]
    if cmd == "angle.sh":
        assert "1/50" in entry["notice"]
    if cmd == "power_report.sh":
        assert list((sd / "7hack/logs").glob("power-*.txt"))
    if cmd == "killswitch_toggle.sh":
        assert (sd / "7hack-off").exists()
    if cmd.startswith("trigger_mode.sh"):
        assert (device / "config/trigger_mode").read_text().strip() == a[1]
    if cmd == "astro_stack.sh set-dark":
        assert (sd / "7hack/recipes/dark_master.jpg").exists()
    if cmd == "status.sh":
        assert Image.open(t / "status.ppm").size == (720, 480)
    if cmd.startswith("viewer.sh"):
        assert Image.open(t / "view.ppm").size == (720, 480)
    new = set(path.glob("*.JPG")) - before
    creates = a[0] in [
        "superres.sh",
        "live_nd.sh",
        "live_gnd.sh",
        "focus_merge.sh",
        "jpeg_comp.sh",
        "panorama.sh",
    ] or cmd in ("astro_stack.sh", "lut_develop.sh develop")
    assert len(new) == int(creates), (cmd, new)
    for pic in new:
        decoded = Image.open(pic)
        decoded.load()
        assert "err=0" in native(t / "7h-viewer", "--test-view", pic, t / "play.ppm")
        entry.update(file=pic.name, size=decoded.size)
        if a[0] == "jpeg_comp.sh":
            assert (
                JpegImagePlugin.get_sampling(decoded)
                == dict(none=0, low=0, med=1, high=2)[a[2]]
            )
            assert (
                "q=" + dict(none="100", low="96", med="88", high="75")[a[2]] in r.stdout
            )
    assert not list(path.glob("*.7h-part.*")) and not (t / "job").exists()
    assert all(digest(k) == v for k, v in originals.items())
    entry["verified"] = True


# Exercise presets together with preview + develop, and playback after export.
seq = [e for e in entries if e["group"] == "JPEG Preset"]
cycle = [
    e
    for e in entries
    if e["command"] in ("lut_develop.sh preview", "lut_develop.sh develop")
]
order = [
    e
    for e in entries
    if e not in seq + cycle
    and e["group"] != "JPEG Look"
    and e["label"] != "Browse 7Hack Photos"
]
for e in seq:
    order.extend([e, *cycle])
order.extend(e for e in entries if e not in order)
failures = []
for e in order:
    row = e.copy()
    try:
        drive(row)
    except Exception as exc:
        row["error"] = repr(exc)
        failures.append(row["command"])
        print("ERROR", row["command"], repr(exc)[:280], flush=True)
    rows.append(row)
    out.write_text(json.dumps(rows, indent=2))
    if len(rows) % 10 == 0:
        print(len(rows), "complete", flush=True)
print(len(entries), "entries", len(rows), "checks", len(failures), "failures", failures)
assert not failures
