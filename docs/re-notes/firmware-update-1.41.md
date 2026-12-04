# NX1 fw 1.41: how the official firmware update works

Static analysis of the 1.41 rootfs (`libfirmware-upgrade.so`, `di-camera-app` with C++ symbols,
`/etc/imagetab`, `/etc/parttab`, hibernation scripts). Date: 2026-11-29. Nothing here has been flashed yet.

## 1. Image → partition map (`/etc/imagetab` + `/etc/parttab`)

| SLP # | Image | eMMC target | Size | Notes | 7Hack policy |
|---|---|---|---|---|---|
| 00 | `vImage` | (updater kernel, not in parttab) | 6.4 MB | runs the flashing GUI (`/etc/fw_gui.info` 720×480) | **never modify** |
| 01 | `bootloader.bin` (`ECEC865`) | `mmcblk0boot0` | 54 KB | boot0. Bricks if broken | **never modify** |
| 02 | `uImage` | `p6` | 3.2 MB | main kernel 3.5.0 | keep stock |
| 03 | `rImage` | `p13` | 6.5 MB | recovery kernel | **never modify** (our safety net) |
| 04 | `devicem4.bin` | `mmcblk0boot1` | 128 KB | device parameters | **never modify** |
| 05 | `rom.bin` | `p7` (rtos) | 11.2 MB | RTOS / image pipeline firmware | keep stock |
| 06 | `rootfs.img` | `p10` platform (LZO, ext4) | 534 MB raw | Tizen rootfs | **7Hack changes here** |
| 07 | `opt.img` | `p11` /opt (LZO, ext4) | 100 MB raw | settings, dbspace | maybe (defaults) |
| 08 | `pcache.list` | `p12` | 36 KB | page-cache list for fast resume | regenerate or keep |
| 09 | `snapshot.img` | `p9` (LZO, raw swap) | 150 MB raw | hibernation snapshot | **must match the rootfs** |

Not in the firmware, so a reflash never touches them: `p1` adj (factory calibration), `p2` pref, `p3` pref_default,
`p5` pref_recovery, `p8` rtos_data, and **`p14` /opt/usr** (5.9 GB, user data; NX-KS2 lives here).

## 2. Validation done by the camera (`fw_validate` + `UI_Check_Body_Fw_Available`)
1. File `/mnt/mmc/<project_small>.bin` must exist (`nx1.bin`).
2. 64-byte meta header; magic `SLP\0` (`[MAGIC] Set: %s, Fw: %s`).
3. Project name must equal the body's (`[PROJECT] Set: %s, Fw: %s` → `NX1`).
4. Per-partition **CRC-32 without the final XOR** (`fw_crc32`, `fw_upgrade_crc32`).
5. Version gate: parse `M.mm` of the installed fw and of the file. The update is offered only if neither
   the file's major nor its minor is lower than the installed one (fields compared separately).
6. Hardware gate (`fw_merge_check_hw`, `soft.pl`): factory path only.
- **No cryptographic signature.** The library imports no crypto (no RSA/SHA/MD5/OpenSSL); its only deps are
  libc, pthread, rt, dlog, logutil and version-info.

**Design consequences**
- A 7Hack `nx1.bin` built by `slpfw.py repack` (correct `noxor` CRCs, project `NX1`) passes validation.
- **Keep the version field at `1.41`.** A "higher" version (e.g. 1.99) would make the UI refuse the stock 1.41
  restore (41 < 99). With 1.41 ↔ 1.41 both directions are allowed. 7Hack identifies itself through the
  date/reserved header fields and a rootfs marker (`/etc/7hack-release`), not through the version.

## 3. Hibernation snapshot lifecycle
- `hibernation.service` → `/usr/bin/hibernation.sh`: on a cold boot (`/sys/power/bootmode` ≠ 4), **if
  `/etc/snapshot` exists** it formats `p9` as swap (`mkswap -c /dev/mmcblk0p9`), enables zram, remounts / ro,
  and lets the system hibernate into `p9`. Otherwise it does nothing.
- The updater handles `/mnt/root/etc/snapshot` and `/mnt/root/etc/upgrade_done`. `di-camera-app` calls
  `fw_clear_snapshot_request()` (unlink + create, i.e. clear the request and mark upgrade done).
- Samsung's factory pipeline (`hib_exjob -g /mnt/mmc/pcache.list`, "Dumping snapshot image in sdcard",
  `lzop -c -9`) is how partition 09 and `pcache.list` were produced.
- **Working hypothesis:** after an official flash the camera regenerates the snapshot from the new rootfs
  on the first cold boot. A 7Hack rootfs that ships `/etc/snapshot` would therefore get a consistent
  snapshot automatically. **To be confirmed on a donor body** (see `docs/05-standalone-plan.md`).

## 4. Factory reset hooks
- `recovery-mode.service` touches `/opt/.factoryreset`, and `system-recovery` / `run-system-recovery` exist.
  These are candidate building blocks for the 7Hack "restore factory" flow (TBD).
