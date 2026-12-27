# 01 — State of the art: NX1 / NX500 modding (as of 2026-11-29)

Sources studied: [ottokiksmaler/nx500_nx1_modding](https://github.com/ottokiksmaler/nx500_nx1_modding)
(HEAD `485bbf4`, 2026-11-26), [ge0rg/samsung-nx-hacks](https://github.com/ge0rg/samsung-nx-hacks),
[WApaperplane/nx500-dnloader](https://github.com/WApaperplane/nx500-dnloader).

## Platform

| Item | NX1 |
|---|---|
| SoC | Samsung DRIMe V ("drime5"). Linux runs on an **ARM Cortex-A9** + NEON (verified on camera); ISP + HW H.265/H.264 codecs |
| OS | Tizen (Samsung Linux Platform), kernel 3.x, glibc 2.13, X11 + EFL/Elementary UI |
| Camera app | `/usr/apps/com.samsung.di-camera-app/bin/di-camera-app` (monolithic) |
| Linux RAM | MemTotal 508 MB, **~27 MB free** at idle (verified); ~1.7 GB is reserved for the image pipeline |
| Userland ABI | ARM EABI5, **soft-float calling convention** (armel) with VFP/NEON, interpreter `/lib/ld-2.13.so` |
| Boot | "hybrid sleep": resume from RAM, or from a hibernation snapshot in partition 9 after battery pull |
| Last official firmware | 1.41 (Samsung left the camera market in 2016) |

## What exists already (working, community-proven)

| Area | Mod | Notes |
|---|---|---|
| Entry point | `info.tg` + `nx_cs.adj` → `shell script /mnt/mmc/x.sh` (factory DFMS) | No install; starts `dfmsd`, which blocks touch until killed |
| Entry point | Bluetooth hook (`/usr/sbin/bluetoothd` calls an SD script) | Modifies rootfs; reversible by reflash |
| Entry point | **nx-on-wake** (Vasile) | One-time master mod: runs `/nx-on-wake/on-wake` from SD on every wake |
| Persistence | Hibernation image update (`systemctl rescue` + clean power-off) | Dangerous; mods survive battery pull |
| Bundle | **NX-KS2 v2.88** (KinoSeed) | Most complete pack: menu, bitrate, silent shutter, stacking, timelapse, no rec limit |
| Video | nx-patch (Vasile) | Higher bitrate per mode by patching `libmmutil_movie.so` in RAM (`poker`) |
| Video | Rec-limit removal | DEV menu (`nx_dev.adj` + key dance) or nx-patch |
| Photo | `focus_stack`, `focus_buttons`, `mod_lapse` | Use `st cap iq af mv` + st capture |
| Photo | Silent electronic shutter | Proven on NX500; NX1 path needs validation |
| Control | `st` swiss-army CLI, DFMS commands, `prefman` (full preference store), `stapp` | `st` also reachable natively via SysV msg queue `0x8828` |
| UI | `mod_gui`, `popup_ok/entry/timeout`, `onscreen_key` | EFL overlays over the camera UI |
| Input | `keyscan` (`/dev/event0`, `/dev/event1`), key remap (`shutter_to_key`) | EV+key combos run `EV_<KEY>.sh` |
| Network | telnet, dropbear SSH/SFTP, FTP, rsync, browser | Over camera Wi-Fi |
| USB | PTP/MTP via `info.tgw` | Live file access while shooting; no remote trigger via gphoto |
| Debug | gdb/gdbserver, `poker` (RAM peek/poke into other processes) | |
| Recovery | NX500 boot0 recovery mode (MOBILE+AEL+shutter, screen flipped) | **Not verified on NX1** (different body/GPIOs) |

## Firmware container analysis (SLP format research)

`nx1.bin` is an **SLP container**: 64-byte meta header (`SLP\0`, version, project, date,
pcache/count) followed by partition entries `(len, crc32, offset, magic[, name])`.
Partitions include kernel images, IPL/panel blobs and **`platform.img` = rootfs**.
**Verified on 1.41:** the header has a CRC-32 without the final XOR for each partition, and `slpfw.py` rebuilds the file
byte-identically. Partition map in `re-notes/firmware-1.41.md`.
Only per-partition CRC32 is visible in the header — no public evidence of an RSA signature
on NX1 (NX1000-era firmware was successfully hex-edited and flashed; NX300M has a
community *modified firmware* `NX300M-MFW`). This must be **proven**, not assumed:
`tools/slpfw.py roundtrip nx1.bin` checks that we reproduce stock CRCs byte-for-byte.

7Hack ships exclusively as a userland SD-boot extension on official Samsung firmware 1.41 (never as a replacement or modified `nx1.bin` image). All NX1 extensions to date
live in userland (SD card, `/opt/usr` on `p14`, or legacy startup hooks).

## Known hard limits (hardware / closed blobs)

- No IBIS, no NPU; AF and sensor readout are driven by the RTOS-side image pipeline,
  not by Linux — AI subject detection must run on ARM cores at low resolution.
- 4K crop factor, sensor readout modes and 10-bit output are pipeline-firmware
  properties; upstream lists "no-crop 4K" and "full sensor video" as "not likely".
- RAM available to Linux is ~115 MB: every 7Hack daemon must be tiny.
