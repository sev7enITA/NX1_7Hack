"""Synthetic round-trip tests for tools/slpfw.py (no real firmware needed)."""
import os, struct, subprocess, sys, tempfile, zlib, hashlib
from pathlib import Path

TOOL = os.path.join(os.path.dirname(__file__), "..", "tools", "slpfw.py")

def w(path, data):
    """Write a test file: only inside the temporary folder of its test (resolved paths)."""
    target = Path(path).resolve()
    if Path(tempfile.gettempdir()).resolve() not in target.parents:
        raise AssertionError(f"test file outside the temporary folder: {path}")
    target.write_bytes(data)

def make_v1(path, noxor=False):
    names = [b"K" * 3000, b"I" * 500, b"P" * 700, b"U" * 4000, b"R" * 9000]
    meta = struct.pack("<4s8s16s16sbI15s", b"SLP\0", b"1.41", b"NX1", b"20160601", 0, 0, b"")
    hdr_len = len(meta) + 16 * 5
    blob = bytearray(meta + b"\0" * (hdr_len - len(meta)))
    blob += b"\x5a" * (4096 - len(blob))          # non-zero padding to test gap preservation
    entries = []
    for i, d in enumerate(names):
        off = len(blob)
        blob += d
        blob += b"\xee" * ((-len(blob)) % 4096)
        magic = 0xFFFFFFFF if i == 0 else 0x7FFFFFFF
        c = zlib.crc32(d) & 0xFFFFFFFF
        entries.append(struct.pack("<IIII", len(d), c ^ 0xFFFFFFFF if noxor else c, off, magic))
    blob += b"TRAILER"
    blob[len(meta):hdr_len] = b"".join(entries)
    w(path, blob)

def run(*args):
    return subprocess.run([sys.executable, TOOL, *args], capture_output=True, text=True)

def sha(p):
    return hashlib.sha256(open(p, "rb").read()).hexdigest()

def test_roundtrip_identical():
    with tempfile.TemporaryDirectory() as t:
        fw = t + "/nx1.bin"; make_v1(fw)
        assert "VERIFIED" in run("verify", fw).stdout
        r = run("roundtrip", fw)
        assert r.returncode == 0, r.stdout + r.stderr

def test_modified_partition_crc_updated():
    with tempfile.TemporaryDirectory() as t:
        fw = t + "/nx1.bin"; make_v1(fw)
        run("extract", fw, "-o", t + "/x")
        p = t + "/x/04_platform.img"
        open(p, "ab").write(b"7HACK" * 2000)        # grow rootfs -> forces relocation
        r = run("repack", t + "/x", "-o", t + "/new.bin")
        assert r.returncode == 0, r.stderr
        v = run("verify", t + "/new.bin")
        assert "VERIFIED" in v.stdout, v.stdout
        assert sha(t + "/new.bin") != sha(fw)

def test_noxor_mode_roundtrip_and_repack():
    with tempfile.TemporaryDirectory() as t:
        fw = t + "/nx1.bin"; make_v1(fw, noxor=True)
        assert "mode=noxor" in run("verify", fw).stdout
        assert run("roundtrip", fw).returncode == 0
        run("extract", fw, "-o", t + "/x")
        open(t + "/x/04_platform.img", "ab").write(b"X" * 5000)
        assert run("repack", t + "/x", "-o", t + "/n.bin").returncode == 0
        assert "mode=noxor" in run("verify", t + "/n.bin").stdout

def test_refuses_unverified():
    with tempfile.TemporaryDirectory() as t:
        fw = t + "/nx1.bin"; make_v1(fw)
        b = bytearray(open(fw, "rb").read()); b[64 + 4] ^= 1  # corrupt crc of part 0
        w(fw, b)
        run("extract", fw, "-o", t + "/x")
        r = run("repack", t + "/x", "-o", t + "/n.bin")
        assert r.returncode != 0 and "refusing" in (r.stderr + r.stdout)

def test_names_from_data_stay_inside_the_folder():
    # partition names come from the firmware header, file names in a manifest from disk: never leave the folder
    import importlib.util
    spec = importlib.util.spec_from_file_location("slpfw", TOOL)
    slpfw = importlib.util.module_from_spec(spec); spec.loader.exec_module(slpfw)
    with tempfile.TemporaryDirectory() as t:
        for name in ("chunk-06.bin", "../../etc/passwd", "/etc/passwd", "a/b", "..\\..\\x"):
            assert os.path.dirname(slpfw.under(t, name)) == os.path.realpath(t), name
        for bad in ("", ".", "..", "a/.."):
            try: slpfw.under(t, bad)
            except ValueError: pass
            else: raise AssertionError(f"accepted {bad!r}")
        slpfw.write_under(t, "manifest.json", b"{}")
        assert open(os.path.join(t, "manifest.json"), "rb").read() == b"{}"

if __name__ == "__main__":
    for n, f in list(globals().items()):
        if n.startswith("test_"):
            f(); print("PASS", n)
