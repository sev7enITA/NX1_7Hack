# 04 — Safety and recovery

The NX1 is out of production; spare mainboards are rare. **A hard brick is probably permanent.**

## Rules
1. Never flash anything that hasn't passed `slpfw.py roundtrip` on the stock file and
   `slpfw.py verify` on the result.
2. Battery ≥ 80 % **and** AC coupler if available during any flash.
3. Prefer T0 (SD-only). Every 7Hack feature must work from T0 before being promoted.
4. `boot.sh` refuses to apply version-specific patches on firmware not listed in
   `sdcard/7hack/supported_fw.txt` (safe mode).
5. Patch offsets (e.g. `libmmutil_movie.so`) are tied to firmware 1.41 — never port blindly.

## Recovery paths
| Situation | Path | NX1 status |
|---|---|---|
| Bad SD mod | Remove card / delete `/7hack` | ✅ |
| Broken rootfs / nx-on-wake / hibernation image | Menu → Firmware update with stock `nx1.bin` | ✅ if the UI still boots |
| UI does not boot | boot0 recovery mode (on NX500: MOBILE+AEL+full shutter, screen flipped up) | ❓ **unverified on NX1** — NX1 has no flip-up screen; its GPIO set must be found by disassembling NX1 `boot0` |
| Bootloader damaged | UART (PL011 @ `0x10038000`, 115200 8N1) boot0 shell / Boot ROM `dnloader` | ⚠ needs disassembly; NX500 research only |

## Offline SLP container research gates (T3 — not shipped; 7Hack is an SD-boot extension)
- [x] SLP round-trip identical on stock NX1 1.41 (2026-11-29, CRC mode `noxor`)
- [ ] Decide how to handle the shipped hibernation snapshot (part. 09): regenerate or invalidate
- [ ] NX1 boot0 extracted and recovery GPIO combo identified
- [ ] Recovery mode physically verified on an NX1 (ideally a donor body)
- [ ] Repacked firmware with a *no-op* change (e.g. one text file) flashed and booted on a donor

## Rule learned on the reference body (2026-11-29)
**Never write the rootfs (p10) from a running NX1.** Each cold boot restores Samsung's factory hibernation image,
including stale cached ext4 metadata of p10; the 0.4.0 install produced ext4 errors this way (`08-install-mode.md`
section 0). Repair: official firmware update (`RESTORE.md`). `/opt` and `/opt/usr` are mounted after the restore
and are safe to write.
