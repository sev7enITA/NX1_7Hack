# 05: Standalone 7Hack release

**Goal:** a body with 7Hack installed has only 7Hack on board. No NX-KS2, no leftovers from other mods.
It comes with documented instructions for going back to the stock Samsung firmware.
**7Hack never stores, bundles or redistributes Samsung firmware**: users restore with the official file
they obtain themselves (`RESTORE.md`). NX-KS2, nx-patch, nx-on-wake and
nx500_nx1_modding are credited as the study base (`CREDITS.md`). The release is independent: 7Hack ships no
NX-KS2 files and code is rewritten or relicensed in compliance with GPLv3.

## Verified facts this plan relies on
| Fact | Source |
|---|---|
| `info.tg` → `nx_cs.adj` → root shell script works on a stock-hook NX1 1.41, **with no prior hack** | live diag |
| The official updater checks only magic, project, version (≥, per field) and `noxor` CRC-32. **No signature** | `re-notes/firmware-update-1.41.md` |
| `slpfw.py` rebuilds `nx1.bin` byte-identically | round-trip |
| A reflash rewrites rootfs/opt/snapshot/kernels but **not** `/opt/usr` (p14) nor calibration/prefs (p1, p2, p3, p5, p8) | `/etc/parttab` |
| `/opt/usr` has 5.4 GB free; rootfs is ro and 97 % full | live diag |
| NX-KS2 = `/opt/usr/nx-ks/` + rootfs wrapper `/usr/sbin/bluetoothd` (original in `bluetoothd.orig`) | live diag |

## Two delivery forms, one payload
Both forms install the same payload into **`/opt/usr/7hack/`** (bin, scripts, menus, LUTs, recipes, config).

### Form A: "7Hack Installer" (target v1.0, no flashing)
Runs from an SD card through the verified `info.tg` path:
1. **Pre-flight**: model NX1, fw 1.41, battery ≥ 60 %, ≥ 1 GB free on SD; show what will happen; confirm (OK/Cancel popup).
2. **Body backup → SD** `/7hack-backup/<serial>-<date>/`:
   - `dd` of the **unique, non-reflashable partitions**: p1 adj (factory calibration), p2 pref, p3 pref_default,
     p5 pref_recovery, p8 rtos_data. These are the only things a stock reflash can't give back;
     no NX1 mod has ever backed them up.
   - `tar` of `/opt/usr/nx-ks`, the NX-KS2 rootfs wrapper, `/opt` settings, `prefman` dump.
   - SHA-256 manifest.
3. **Clean**: remount `/` rw, restore `/usr/sbin/bluetoothd` from `bluetoothd.orig`, move `/opt/usr/nx-ks`
   into the backup (removed from the body), remove any other known mod hook (nx-on-wake, `/opt/usr/devel`).
4. **Install**: copy the payload to `/opt/usr/7hack`. Install **one** minimal, documented rootfs hook
   (udev rule + `7hack-wake`, see `08-install-mode.md`) that runs `/opt/usr/7hack/init` on every SD mount. Remount `/` ro.
5. ~~Re-snapshot~~: dropped from Wave 1. Stock 1.41 always restores Samsung's factory hibernation image and never
   regenerates it; rewriting p9 is high-risk research (Wave 5). Details: `08-install-mode.md`.

### Form B: "7Hack Firmware" `nx1.bin` (target v2.0, after the donor-body gates)
- `make firmware` **on the user's computer** takes *their* stock `nx1.bin` and builds `nx1-7hack.bin`.
  Only `rootfs.img` changes (7Hack hook + `/etc/7hack-release`); `/etc/snapshot` requests a fresh snapshot.
  Every boot-critical image (vImage, bootloader, rImage, devicem4, rom) stays **byte-identical**.
- Version field stays **1.41**, so the stock restore is always accepted by the camera UI.
- Flashed through the normal *Menu → Firmware update*. The first boot installs `/opt/usr/7hack` from the image.
- We distribute tooling and our own files only, never Samsung binaries (see team questions: legal).

## Going back to stock (instructions only)
7Hack ships **no Samsung firmware and no automated restore**, by design (no redistribution of Samsung files).
- **Uninstall 7Hack** (menu → System): removes only 7Hack's own files (`/opt/usr/7hack`) and its hook,
  and restores the original `bluetoothd`. The camera is then back to its pre-7Hack state, minus NX-KS2 (kept in the SD backup).
- **Full factory state**: follow `RESTORE.md`. The user downloads the official `nx1.bin` 1.41, checks
  its SHA-256, copies it to the SD root and runs *Menu → Firmware update*. This works because 7Hack keeps
  the version field at 1.41.
- The body backup on SD (calibration/pref partitions) stays the user's own data. Restoring it is a separate,
  manual, documented procedure and is normally never needed.

## Risk register
| Risk | Mitigation |
|---|---|
| Snapshot not regenerated after a rootfs change → resumed processes see changed files | Form A changes only a tiny hook + `/opt/usr`; Form B relies on `/etc/snapshot` (verify on donor) |
| Power loss while remounting rootfs rw | battery check, minimal write window, `sync`, ro remount immediately |
| NX1 recovery mode unknown | never touch boot-critical images; find the NX1 boot0 GPIO combo (team: hardware) |
| RAM (~27 MB free) | static, tiny daemons; heavy processing off the critical path |
| Legal (Samsung binaries, GPL) | build-it-yourself firmware; GPLv3 + credits; see questions |

## Validation ladder
1. ✅ diag boot (read-only) 2. ✅ IPC write (LED) 3. ✅ installer dry-run (backup only; v0.2.12, reference body)
4. ☐ install/uninstall on the reference body (Form A) 5. ☐ donor body: no-op repacked `nx1.bin` flash
6. ☐ donor body: Form B 7. ☐ `RESTORE.md` procedure tested after Form A and after Form B.
