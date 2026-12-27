# 08: Installer install mode (Wave 1)

## 0. STOP – field finding on the reference NX1 (0.4.0 install), read first
The 0.4.0 install wrote 3 rootfs files in a 0.8 s rw window. The kernel log shows, **during** that window,
`EXT4-fs error (mmcblk0p10): ext4_mb_generate_buddy: group 3, 3907 clusters in bitmap, 3908 in gd`, and **at every
later boot** `ext4_lookup:1343: inode #13430: comm systemd-udevd: deleted inode referenced: 44`: udevd cannot read
`99-7hack.rules`, so the hook never ran (no `7hack-wake` log, no `boot.log`). The camera itself works normally.

**Cause:** every cold boot restores Samsung's factory hibernation image, and with it the kernel's cached ext4
metadata of the rootfs as it was at the factory. Once anything has written the rootfs (NX-KS2 did, years ago), the
cached group descriptors / inode-table blocks no longer match the disk. Writing from such a session mixes stale
and real metadata. NX-KS2 got away with it by luck; any rootfs write from a running NX1 is a gamble.

**Rules from now on**
- **No rootfs (p10) writes from a running camera**: install and uninstall refuse it on the camera (code kept for the
  emulator and for research). `/opt` and `/opt/usr` are mounted *after* the image restore (fresh caches) and stay safe.
- Repair of an affected body = the official firmware update (rewrites p10 and the p9 image together): `RESTORE.md`.
- Next design (v0.5): **no rootfs change at all**. Payload in `/opt/usr/7hack`; started at each cold boot by the
  verified SD trigger (`info.tg` → `7h.sh` → `/opt/usr/7hack/init`); keyscan survives normal off/on (the camera
  suspends, it does not reboot). 7Hack ships strictly as this SD-boot extension on official Samsung firmware 1.41
  (any hypothetical offline rootfs image would have required a regenerated `/etc/snapshot` hibernation image, never a modified rootfs under Samsung's image).

The sections below describe the 0.3/0.4 design as built; sections 2–5 are superseded by the rules above.

Status: **design + emulated implementation**. Nothing in this mode has run on a camera yet.
The camera steps are gated: `install-dryrun` (writes nothing) first, then `install` on the reference body,
always after a completed body backup (`result=OK`).

## 1. Facts this design relies on
| Fact | Evidence |
|---|---|
| Stock 1.41 has **no `/etc/snapshot`**: a cold boot restores Samsung's factory hibernation image (p9) and never regenerates it | rootfs 1.41; `hibernation.sh`, `make_snapshot.sh`, `erase_snapshot.sh` |
| **Every cold boot restores Samsung's factory image.** The kernel log on the camera carries the image-creation boot (`[0: …]`, "PM: Freed 98780 kbytes in 1.02 seconds") and that exact line is inside `snapshot.img` of fw 1.41 | diag 0.3.0 (`raw/diag-0.3.0-boot-model.txt`), `build/fw/09` |
| In that image systemd reached `multi-user.target` at 12.0 s and the image was taken at ~30 s. Started **after** the restore: irq threads, `/opt` + `/opt/usr` journals (29 s), SD queue (31 s), `dfmsd` (32 s), `ap-setting-app` (34 s). `bluetoothd` not running | diag 0.3.0 process start times |
| `systemd-udevd` 208 is in the image; it checks the rules folders' mtime at most every 3 s **before** handling queued events, and reloads on change | udev 208 main loop; `/etc/udev/rules.d` empty on stock |
| A normal switch-off/on does **not** re-run boot-time hooks (the `info.tg` check did not fire) | field runs 0.2.10 |
| NX-KS2 hook = `/usr/sbin/bluetoothd` replaced by a 3-line script that runs `/opt/usr/nx-ks/init.sh` and **never execs the real daemon** (Bluetooth broken). `bluetoothd.orig` on the reference body is the byte-identical Samsung file (`ca93db9f…`) | body backup `files/`, rootfs 1.41 |
| `bluetoothd` is only started by `bt-stack-up.sh` when the camera turns Bluetooth on | rootfs 1.41 |
| nx-on-wake (GPLv3, 2016) = a systemd unit (`After=xscim.service`, `WantedBy=multi-user.target`) running a daemon that polls `/proc/mounts` and runs `/opt/usr/nx-on-wake/on-wake` on **every** SD mount, cold or warm; used by the community on NX1 1.41 | `vendor/src/nx-on-wake` |
| `/opt/usr` (p14) is rw, 5.4 GB free, and is **not** rewritten by a firmware update | parttab, diag |
| `prefman` section 1 resets the camera; long heavy I/O can make the camera switch itself off | field runs 0.2.6–0.2.11 |

## 2. Hook choice
| | H1: `bluetoothd` wrapper (NX-KS2) | ~~H2: systemd unit (nx-on-wake style)~~ | **H4: udev rule** |
|---|---|---|---|
| Runs | only when Bluetooth starts | **never**: `multi-user.target` is already reached inside the factory image (diag 0.3.0) | on the SD `add` event after every restore; then `7hack-wake` stays resident for every remount |
| Bluetooth | must still `exec` the real daemon (NX-KS2 didn't) | – | untouched |
| rootfs writes | 1 file (+ `.orig`) | – | 2 small files: rule + binary |
| Evidence | proven on the reference body | ruled out | udev 208 reload logic; **to confirm with the first install** |

**Default: H4**, our own code (`src/mods/7hack-wake.c`, no nx-on-wake code copied). H1 is the fallback if the
first install shows no start (a corrected wrapper that also `exec`s the real `bluetoothd`).

`7hack-wake` (static): single instance (flock), daemonises, leaves udevd's cgroup, polls `/proc/mounts`; when the SD is
mounted at `/opt/storage/sdcard` it runs, in order of priority:
1. **Kill switch**: if `/7hack-off` exists on the SD, it runs nothing (recovery without a computer, documented).
2. `/opt/usr/7hack/init` (installed payload).

## 3. Install sequence (`MODE=install`)
1. **Backup gate**: run the backup flow (resume included); continue only with `result=OK` for this body.
2. **Plan + confirm**: list every change on screen; `popup_ok` "Install 7Hack?" (Cancel or timeout = nothing changes).
3. **Payload** → `/opt/usr/7hack.new`, checksummed, then renamed to `/opt/usr/7hack` (previous version kept as `7hack.prev` until the end).
4. **NX-KS2 / legacy cleanup**, reversible, never deleted:
   - `/opt/usr/nx-ks` → `/opt/usr/7hack-disabled/nx-ks` (also in the SD backup);
   - `bluetoothd`: restored from `bluetoothd.orig` **only if** its SHA-256 matches the stock 1.41 file; the
     NX-KS2 wrapper is kept as `7hack-disabled/bluetoothd.nxks2`.
5. **Hook (rootfs rw window, seconds)**: `mount -o remount,rw /` → write each file as `name.7h-tmp`, `sync`, atomic
   `rename` → `sync` → `mount -o remount,ro /`. Files: `/usr/local/bin/7hack-wake`, `/etc/udev/rules.d/99-7hack.rules`.
6. **Record**: `/opt/usr/7hack/install-record.txt` (every file changed, before/after SHA-256) + copy in the SD backup folder.
7. Disarm `info.tg`; popup "7Hack installed – cold boot to start".

Every step uses the crash guard (`.try`/`.ok` markers): an interrupted install resumes; a step that took the camera
down is never retried. No heavy I/O in the rw window.

## 4. `MODE=install-dryrun`
Same pre-flight and plan, prints every action as `WOULD …` with the SHA-256 checks it would make, and writes only
to the SD. This is the next camera run.

## 5. Uninstall (`MODE=uninstall`, later also from the 7Hack menu)
rootfs rw window: remove the rule and the binary (the rule must be 7Hack's) → ro.
Remove `/opt/usr/7hack`. `/opt/usr/7hack-disabled` (NX-KS2) is **left in place**: it is the user's data; the popup
says where it is. The result is stock 1.41 behaviour; `RESTORE.md` covers a full factory reflash.

## 6. Dropped from Wave 1
- Own hibernation snapshot / "instant-on": needs `/etc/snapshot` + rewriting p9 + forced reboot (`make_snapshot.sh`).
  High risk, kept as research (Wave 5).
- Writing `prefman` values during install.

## 7. Next camera runs
1. ✅ `diag` (read-only, 0.3.0): factory-image model confirmed, H2 ruled out, H4 chosen.
2. `install-dryrun` on the reference body.
3. `install` on the reference body, then `uninstall`, then `install` again.
