#!/usr/bin/env python3
"""
slpfw.py - Samsung Linux Platform (SLP) firmware tool for the Samsung NX1 (7Hack)

Based on the header layout reverse-engineered by Georg Lukas (ge0rg/samsung-nx-hacks,
tools/slp-firmware.py, GPLv3). Extended for 7Hack with:

  info     print header + partition table
  extract  dump every partition to a directory (+ manifest.json)
  verify   recompute CRC32 of each partition and compare with the header
  repack   rebuild a .bin from a manifest + (possibly modified) partition files

SAFETY MODEL
  * `repack` refuses to run unless `verify` on the ORIGINAL stock file reproduced
    every CRC exactly (recorded in manifest.json as "crc_scheme_verified": true).
    That proves we understand the checksum the bootloader checks.
  * `repack` with no modified partitions must produce a byte-identical file
    (round-trip test); run `slpfw.py roundtrip stock.bin` before anything else.
  * Nothing here flashes a camera. Flashing a repacked image is a manual,
    deliberate step documented in docs/04-safety-and-recovery.md.
"""

import argparse
import collections
import hashlib
import json
import os
import struct
import sys
import zlib
from pathlib import Path

SLP_MAGIC = b"SLP\0"
P_META = "<4s8s16s16sbI15s"           # 64 bytes
P_IMG_V1 = "<IIII"                     # img_len crc32 img_offset magic
P_IMG_V2 = "<IIII8s"                   # ... + extra (name tag)
V1_NAMES = ["vImage", "D4_IPL.bin", "D4_PNLBL.bin", "uImage", "platform.img"]

Meta = collections.namedtuple("Meta", "magic version project version_date has_pcache pcache_offset reserved")
Part = collections.namedtuple("Part", "img_len crc32 img_offset magic extra filename hdr_pos")


def cstr(b):
    return b.decode("ascii", "replace").strip("\0").strip() if b else ""


def safe_name(name):
    """A file name taken from data (firmware header, manifest.json): no folder part, not '.' or '..'."""
    name = os.path.basename(str(name).replace("\\", "/"))
    if name in ("", ".", ".."):
        raise ValueError(f"unsafe file name: {name!r}")
    return name


def under(base, name):
    """Path of `name` inside the folder `base`, on resolved paths: the result must be a direct child of `base`
    (so neither '..' nor a symlink inside the folder can lead out of it)."""
    root = Path(base).resolve()
    path = (root / safe_name(name)).resolve()
    if root not in path.parents:
        raise ValueError(f"unsafe file name: {name!r}")
    return str(path)


def write_under(base, name, data):
    """Write bytes to `name` inside the folder `base` only (path checked by `under`)."""
    Path(under(base, name)).write_bytes(data)


def write_output(path, data):
    """Write bytes to a file whose path was given on the command line: absolute, in a folder that exists."""
    target = Path(path).resolve()
    if not target.parent.is_dir():
        raise ValueError(f"folder does not exist: {target.parent}")
    target.write_bytes(data)


def parse(path):
    """Return (meta, parts, layout) or raise ValueError."""
    with open(path, "rb") as f:
        raw = f.read(struct.calcsize(P_META))
        meta = Meta(*struct.unpack(P_META, raw))
        if meta.magic != SLP_MAGIC:
            raise ValueError("bad magic, not an SLP firmware")
        pos = struct.calcsize(P_META)
        parts = []
        for name in V1_NAMES:
            f.seek(pos)
            l, c, o, m = struct.unpack(P_IMG_V1, f.read(16))
            parts.append(Part(l, c, o, m, b"", name, pos))
            pos += 16
        layout = "v1"
        if meta.has_pcache == 1:
            f.seek(meta.pcache_offset)
            l, c, o, m = struct.unpack(P_IMG_V1, f.read(16))
            parts.append(Part(l, c, o, m, b"", "pcache.list", meta.pcache_offset))
            layout = "v1+pcache"
        if meta.has_pcache > 1 or parts[1].magic != 0x7FFFFFFF:
            # V2: has_pcache holds the partition count, 24-byte entries after meta
            parts = []
            pos = struct.calcsize(P_META)
            for i in range(meta.has_pcache):
                f.seek(pos)
                l, c, o, m, extra = struct.unpack(P_IMG_V2, f.read(24))
                parts.append(Part(l, c, o, m, extra, cstr(extra) or f"chunk-{i:02d}.bin", pos))
                pos += 24
            layout = "v2"
        if parts[0].magic != 0xFFFFFFFF:
            raise ValueError(f"partition 0 magic 0x{parts[0].magic:08x} != 0xffffffff")
    return meta, parts, layout


def part_crc(path, p, chunk=1 << 20):
    crc = 0
    with open(path, "rb") as f:
        f.seek(p.img_offset)
        left = p.img_len
        while left:
            b = f.read(min(chunk, left))
            if not b:
                raise ValueError(f"{p.filename}: file truncated")
            crc = zlib.crc32(b, crc)
            left -= len(b)
    return crc & 0xFFFFFFFF


# Known checksum variants. "noxor" = CRC-32 (init 0xFFFFFFFF) without the final XOR,
# i.e. the bitwise complement of zlib.crc32 - this is what NX1 fw 1.41 uses.
CRC_MODES = {
    "zlib": lambda c: c,
    "noxor": lambda c: c ^ 0xFFFFFFFF,
}


def crc_of(data, mode):
    return CRC_MODES[mode](zlib.crc32(data) & 0xFFFFFFFF)


def cmd_info(a):
    meta, parts, layout = parse(a.file)
    size = os.path.getsize(a.file)
    print(f"{a.file}: project={cstr(meta.project)} version={cstr(meta.version)} "
          f"date={cstr(meta.version_date)} {cstr(meta.reserved)} layout={layout} size={size}")
    print(f"  {'offset':>10} {'length':>10} {'crc32':>8} {'magic':>8}  name")
    for p in parts:
        print(f"  {p.img_offset:10d} {p.img_len:10d} {p.crc32:08x} {p.magic:08x}  {p.filename}")


def cmd_verify(a, quiet=False):
    """Return the CRC mode that matches EVERY partition, or None."""
    _, parts, _ = parse(a.file)
    raw = [part_crc(a.file, p) for p in parts]
    mode = next((m for m, fn in CRC_MODES.items()
                 if all(fn(r) == p.crc32 for r, p in zip(raw, parts))), None)
    if not quiet:
        for r, p in zip(raw, parts):
            got = CRC_MODES[mode or "zlib"](r)
            print(f"  {'OK ' if got == p.crc32 else 'BAD'} {p.filename:16s} header={p.crc32:08x} computed={got:08x}")
        print(f"CRC scheme VERIFIED (mode={mode})" if mode else
              "CRC scheme NOT verified - do NOT repack (unknown checksum variant)")
    return mode


def cmd_extract(a):
    meta, parts, layout = parse(a.file)
    out = a.output or os.path.splitext(os.path.basename(a.file))[0] + ".extracted"
    os.makedirs(out, exist_ok=True)
    verified = cmd_verify(a, quiet=True)
    with open(a.file, "rb") as f:
        header_blob = f.read(min(p.img_offset for p in parts if p.img_len))
    write_under(out, "_header.bin", header_blob)
    manifest = {
        "source": os.path.basename(a.file),
        "source_sha256": sha256(a.file),
        "project": cstr(meta.project), "version": cstr(meta.version),
        "layout": layout, "crc_scheme_verified": bool(verified), "crc_mode": verified,
        "total_size": os.path.getsize(a.file),
        "partitions": [],
    }
    with open(a.file, "rb") as f:
        for i, p in enumerate(parts):
            name = f"{i:02d}_{safe_name(p.filename)}"      # the partition name is data from the firmware header
            f.seek(p.img_offset)
            write_under(out, name, f.read(p.img_len))
            manifest["partitions"].append({
                "file": name, "offset": p.img_offset, "length": p.img_len,
                "crc32": f"{p.crc32:08x}", "magic": f"{p.magic:08x}", "hdr_pos": p.hdr_pos,
            })
            print(f"extracted {out}/{name} ({p.img_len} bytes)")
        # preserve every byte not covered by header/partitions (padding, trailers)
        covered = sorted([(0, len(header_blob))] + [(p.img_offset, p.img_offset + p.img_len) for p in parts if p.img_len])
        gaps, cur = [], 0
        for s0, e0 in covered + [(manifest["total_size"], manifest["total_size"])]:
            if s0 > cur:
                gaps.append((cur, s0))
            cur = max(cur, e0)
        manifest["gaps"] = []
        for g0, g1 in gaps:
            f.seek(g0)
            gname = f"_gap_{g0:010d}.bin"
            write_under(out, gname, f.read(g1 - g0))
            manifest["gaps"].append({"file": gname, "offset": g0, "length": g1 - g0})
    write_under(out, "manifest.json", json.dumps(manifest, indent=2).encode("utf-8"))
    print(f"manifest: {out}/manifest.json  crc_scheme_verified={verified}")


def cmd_repack(a):
    """Rebuild firmware from an extract directory.

    * Partitions whose size is unchanged keep their stock offset.
    * From the first partition whose size changed onward, partitions are laid out
      sequentially using the stock alignment; preserved gap bytes after that
      point are dropped (padding is 0x00, or 0xFF with --pad-ff).
    * Header entries (len, crc32, offset) are rewritten for every partition.
    """
    d = a.dir
    with open(under(d, "manifest.json")) as mf:
        man = json.load(mf)
    if not man.get("crc_scheme_verified"):
        sys.exit("refusing: stock CRC scheme was not verified for this firmware")
    parts = man["partitions"]
    offs = [p["offset"] for p in parts if p["length"]]
    align = 1
    while align < (1 << 20) and all(o % (align * 2) == 0 for o in offs):
        align *= 2
    pad = b"\xff" if a.pad_ff else b"\0"
    datas = [open(under(d, p["file"]), "rb").read() for p in parts]

    # decide placement
    placed, relocating, cursor = [], False, 0
    hdr_len = os.path.getsize(under(d, "_header.bin"))
    cursor = hdr_len
    for p, data in zip(parts, datas):
        if not relocating and len(data) != p["length"]:
            relocating = True
            reloc_from = p["offset"]
        if p["length"] == 0 and not data:
            off = p["offset"]
        elif relocating:
            off = (max(cursor, hdr_len) + align - 1) // align * align
        else:
            off = p["offset"]
        placed.append(off)
        if data:
            cursor = max(cursor, off + len(data))

    out = bytearray(open(under(d, "_header.bin"), "rb").read())
    def put(off, data):
        if len(out) < off:
            out.extend(pad * (off - len(out)))
        out[off:off + len(data)] = data
    for g in man.get("gaps", []):
        if not relocating or g["offset"] + g["length"] <= reloc_from:
            put(g["offset"], open(under(d, g["file"]), "rb").read())
    changed = []
    for p, data, off in zip(parts, datas, placed):
        if data:
            put(off, data)
        crc = crc_of(data, man["crc_mode"])
        if crc != int(p["crc32"], 16) or len(data) != p["length"] or off != p["offset"]:
            changed.append(p["file"])
        struct.pack_into("<III", out, p["hdr_pos"], len(data), crc, off)
    if man["layout"] == "v1+pcache" and changed:
        print("warning: pcache layout repack is untested", file=sys.stderr)
    write_output(a.output, out)
    print(f"wrote {a.output} ({len(out)} bytes); changed partitions: {changed or 'none'}"
          + (f"; relocated from offset {reloc_from}" if relocating else ""))


def cmd_roundtrip(a):
    import tempfile
    if not cmd_verify(a):
        sys.exit(1)
    with tempfile.TemporaryDirectory() as t:
        a.output = t + "/x"
        cmd_extract(a)
        ns = argparse.Namespace(dir=t + "/x", output=t + "/rt.bin", pad_ff=a.pad_ff)
        cmd_repack(ns)
        same = sha256(t + "/rt.bin") == sha256(a.file)
        print("ROUND-TRIP IDENTICAL" if same else "ROUND-TRIP DIFFERS (try --pad-ff, do not flash)")
        sys.exit(0 if same else 2)


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sp = ap.add_subparsers(dest="cmd", required=True)
    for n in ("info", "verify", "extract", "roundtrip"):
        s = sp.add_parser(n)
        s.add_argument("file")
        if n == "extract":
            s.add_argument("-o", "--output")
        if n == "roundtrip":
            s.add_argument("--pad-ff", action="store_true")
    r = sp.add_parser("repack")
    r.add_argument("dir", help="directory produced by extract")
    r.add_argument("-o", "--output", required=True)
    r.add_argument("--pad-ff", action="store_true", help="pad gaps with 0xFF instead of 0x00")
    a = ap.parse_args()
    try:
        {"info": cmd_info, "verify": cmd_verify, "extract": cmd_extract,
         "repack": cmd_repack, "roundtrip": cmd_roundtrip}[a.cmd](a)
    except ValueError as e:
        sys.exit(f"error: {e}")


if __name__ == "__main__":
    main()
