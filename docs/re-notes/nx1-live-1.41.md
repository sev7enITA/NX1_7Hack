# NX1 fw 1.41: live findings from the real camera

Source: 7Hack diagnostic boot, 2026-11-29 (camera clock read 2014-01-01, see RTC below).
Raw log: `raw/diag-20140101-061829.txt`.

## Entry path (verified)
- `info.tg` → `nx_cs.adj` → `shell script /mnt/mmc/7h.sh` **works** (green dots + 7Hack OSD text).
  `UI_Done_File_List_Init()` → `UI_Check_Production_Mode_And_Start_Daemon()` → `dfms_check_factory_mode()`
  (libfactory-mode.so) reads the first line of `info.tg` and checks that `/sdcard/<line>` exists.
- The first attempt, with `shell script /mnt/mmc/7hack/boot.sh` (22-char path), produced **no output**.
  The 14-char launcher works. Working hypothesis: DFMS truncates arguments at ~20 bytes, like the
  `st` msg-queue protocol. **Keep every DFMS argument under 20 characters.**
- The script runs ~33 s after power-on, after the SD file list is built (139 GB card).
- Factory mode is visible (green dots); `boot.sh` must leave it (`killall dfmsd`) when not in diag mode.

## System
| Item | Value |
|---|---|
| Kernel | `Linux drime5 3.5.0 #1456 PREEMPT Fri Aug 7 2015 armv7l` |
| CPU seen by Linux | **ARM Cortex-A9** (`CPU part 0xc09`) with NEON/VFPv3, `Hardware: Samsung-DRIMe5-ES`; a single `Processor` entry (core count TBC) |
| RAM (Linux) | MemTotal 508 MB, **MemFree ~27 MB**, Cached ~50 MB at idle. Mods must stay tiny |
| rootfs | ext4 **ro**, 532 MB, **97 % used (20 MB free)** |
| /opt | mmcblk0p11, 74 MB, 40 MB free |
| /opt/usr | mmcblk0p14, 5.9 GB, **5.4 GB free**: home for persistent installs |
| SD | `/dev/mmcblk1p1` exFAT on `/opt/storage/sdcard` (`/mnt/mmc` and `/sdcard` are symlinks) |
| RTC | Clock reset to **2014-01-01** after a battery pull. The backup cell is likely depleted, so EXIF dates are wrong until set |
| UART console | `agetty ttyAMA0 115200` running |

## IPC and input
- SysV msg queue **0x00008828 exists** (root, 0666). It is the `st` bridge used by `nx7_st()`.
- `/dev/event0` "Drime5 GPIO Keyboard", `/dev/event1` "Drime5 ADC Keyboard" (keys; matches keyscan),
  `/dev/event2` Melfas MMS100s touchscreen, `/dev/event3` WM8962 beep.
- `st` stdout starts with a stray byte (NUL), the same as upstream's "fix st output". `nx7_st_read()` now neutralises it.

## Verified in diag v2 (second log `raw/diag-20140101-063304.txt`)
- **IPC write path works**: `7h-ctl st "app led blink 5"` → LED blinked (observed by the user).
- `st cap iq af pos` raw output is `\0fcs_pos : 1215 fcs_pos_test : 1215\r\n`. With the fixed parser,
  `7h-ctl focus pos` → `1215`.
- `st cap capdtm getusr AFMODE` → `UserData is AFMODE_MANUAL (0x70003)`.
- **Single core for Linux**: `/sys/devices/system/cpu/online` = `0`.
- Hardware RTC reads `2013-12-31 21:33`, so the clock is lost on battery pull.

## Binaries
- 7Hack static `7h-ctl` **runs** (`7Hack 0.1.0-wave0 on NX1 fw 1.41`). Static Debian armel busybox **runs**.

## Pre-existing mods on this body
- **NX-KS2 is installed**: `/usr/sbin/bluetoothd` is a 79-byte wrapper (2024-07-20) that runs
  `/opt/usr/nx-ks/init.sh` and then the original `bluetoothd.orig`. Rootfs was modified by NX-KS2.
- NX-KS2 layout: `/opt/usr/nx-ks/` (init.sh, keyscan, mod_gui, busybox, focus_stack, EV_*.sh, gui_*.NX1,
  bitrate `br_*.sh`, FullSave/FullLoad profiles, `auto/a_init.sh` dated 2024-07-20). It starts only when Bluetooth
  starts, skips loading while HEVC recording is on, and runs `keyscan /dev/event0 /dev/event1 /opt/usr/nx-ks/`
  at nice +15. Combos in use include EV+AEL/UP/DOWN/LEFT/RIGHT/OK/MOBILE/S1 (listing was truncated at 60 entries).
- No nx-on-wake (`/opt/usr/nx-on-wake` absent), no `/opt/usr/devel`.
- ⇒ 7Hack must coexist: NX-KS2's keyscan also binds EV double-click. Before enabling the 7Hack menu,
  either move 7Hack to a different combo or offer an NX-KS2 handover.

## Installer field runs (backup mode)
| Version | Result | Finding |
|---|---|---|
| 0.2.0 | stopped after `adj` (20 MB) read | no error logged → killed externally |
| 0.2.1 | never started | `nohup: applet not found` (Debian busybox-static has no nohup) |
| 0.2.2 | `result=KILLED signal=TERM` at uptime 40.4 s | detached (ppid=1, own session) yet SIGTERM ~6 s after starting a second `dfmsd -t` for OSD. Diag runs (~5 s) finished before it. Suspect: dfmsd's `dfms_kill_if_exist` |
| 0.2.3 | `adj` saved + verified; log stops at 46.1 s while starting `rtos_data` | SIGTERM at 41.2 s **even without `dfmsd -t`**; di-camera-app and dfmsd still alive at that moment. Our process is in cgroup `name=systemd:/system.slice/di-camera-app.service` (inherited via dfmsd). Heartbeat (not ignoring TERM) died. User saw an end popup, so the SD probably became unwritable ~46 s rather than SIGKILL (to confirm) |
| 0.2.4 | killed at ~44.4 s (installer and TERM-ignoring heartbeat both stop) | in root cgroup, SIGTERM at 38.9 s, then all our processes gone ~5 s later; SD stays mounted, MemFree ~25 MB steady. Common factor: processes using the SD (exe busybox, script, cwd, open logs). Matches upstream: "keyscan killed since di-camera-app must unmount the SD card" |
| 0.2.5 | no output folder | launcher ran (uptime 33.5 s); installer never wrote to SD at 75 s |
| **Root cause** | — | **The USB cable was connected during every test boot.** ~39 s after power-on the NX1 switches to USB mass storage; `deviced` (`src/filesystem/fs.c`) force-unmounts the SD: "execute force unmount!" → "kill app with SIGTERM" → "kill app with SIGKILL" (via `/sbin/fuser`). Cable state: `/sys/devices/platform/jack/usb_online` |
| 0.2.6 | **all 7 partitions saved + verified** (USB unplugged); stopped during prefman (camera switched off: no progress shown) | second boot with USB connected correctly refused. Backup copied to the Mac (`backups/`, not in git) |
| 0.2.7 | partitions saved + verified again; stopped at ~120 s during the NX-KS2 archive | **camera auto power-off**: Power Save was set to 1 min, and the camera switched itself off (user confirmed) |
| 0.2.8 | 6 of 7 areas saved + verified (unique partitions identical to 0.2.6/0.2.7, `pref` changed as expected); **stalled at ~160 s in the middle of `boot1`** | keep-awake `st app nx menu powersave off` (power-save prefs read-only: `APPPREF_POWER_SAVE=1`, unchanged). The camera did **not** power off, but: (1) the SD only became writable at 118 s (76 s in 0.2.6/0.2.7); (2) the on-screen text froze at "2/7" (~130 s) while the log went on to 7/7; (3) at ~160 s everything stopped (dd mid-write, screen frozen); the user switched off after ~15 min. The keep-awake command changes the camera's state, so it is off by default in 0.2.9. Log: `raw/install-0.2.8-stall.log` |
| 0.2.9 | 5 unique partitions saved + verified again (identical to every earlier run, `pref` changes); stopped at ~127 s while archiving `/opt` and NX-KS2 | keep-awake off. Power-save pref still `APPPREF_POWER_SAVE=1`, so the auto-off ~60 s after the boot settles is still the main suspect (same timing as 0.2.7). SD heartbeat at the end: MemFree fell from ~25 MB to ~10–12 MB during dd/tar, `kswapd0` permanently in D (`congestion_wait`), and at the last sample `di-camera-app` and our busybox were both in D (`sleep_on_page`). **New: `usb_online` can be 2** (cable connected, seen with the Mac attached); the 0.2.8 guard only refused 1, so a boot with usb=2 ran the backup until the user pulled the cable. Fixed in 0.2.10 (anything but 0 = connected). Logs: `raw/install-0.2.9-unplugged.log`, `raw/heartbeat-0.2.9-*.txt`, `raw/runs-0.2.9.txt` |
| 0.2.10 | guard verified on the camera: two boots with `usb=2` refused, trigger kept | **Trigger needs a cold boot.** Two test attempts done with *switch off → switch on* (no battery pull) left no launcher line at all: a normal power-on resumes the camera without running the `info.tg` check. Every boot that did fire was a cold one (battery out/in, or the USB power-cycle). Settings are only saved on a clean switch-off, so the procedure is: change setting → switch off → battery out/in → switch on. Not yet run end-to-end |
| 0.2.10 run | 5 unique partitions saved + verified (5th time, identical); camera **switched itself off** at ~91 s while compressing the NX-KS2 archive | battery full (user), `APPPREF_POWER_SAVE=1`. **Pattern across 0.2.7–0.2.10: the camera dies ~38–47 s after heavy I/O starts** (0.2.7: 80→120 s, 0.2.8: 122→160, 0.2.9: 80→127, 0.2.10: 49→91), not at a fixed uptime. Prime suspect: the camera app is starved (D state, MemFree ~10–15 MB, `kswapd0` busy) and a watchdog switches the camera off. Log: `raw/install-0.2.10-poweroff.log` |
| 0.2.11 | **resume works**: in 3 cold boots all 5 unique partitions (throttled: rtos_data 32 s) + settings files + prefman section 0 saved and verified; one boot survived 60 s of continuous throttled I/O | **`prefman info/dump 1` resets the camera instantly** (no kernel message, no SIGTERM). With resume, every boot skipped to that step and reset at ~54 s → **endless reboot loop every ~27 s** (≈55 boots) until the user plugged USB. Also explains the 0.2.6 "switched off during prefman". Kernel log shows the battery at boot (`Battery event … 82`). Logs: `raw/install-0.2.11-resume-loop.log`, `raw/runs-0.2.11.txt` |
| **0.2.12** | **✅ `result=OK`**: resumed the 0.2.11 folder, saved boot0/boot1, 15/15 checksums verify, trigger disarmed itself, power-save prefs identical before/after | crash guard + prefman section 0 only. Complete backup: `backups/NX1-3cb63a4c-20140101-151324-COMPLETE` (not in git). `adj` byte-identical to the first backup (0.2.6) |
| 0.3.0 diag | read-only boot-model probe: factory hibernation image confirmed; systemd unit hook ruled out → udev rule (H4) | `raw/diag-0.3.0-boot-model.txt`, `docs/08-install-mode.md` |
| 0.3.0 dry run | two attempts refused by the USB guard: `usb_online=1` with the cable **unplugged from the Mac but still in the camera** (the camera detects the cable itself). Guard works; README now says to unplug it from the camera | started.txt 16:44 |
| **0.3.0 dry run** | **✅ `DRYRUN_OK`** (cable out of the camera, cold boot): reused the complete backup, `bluetoothd.orig` verified = stock 1.41 (`ca93db9f…`) on the camera, plan logged, nothing written | `raw/install-dryrun-0.3.0-record.txt` |
| **0.4.0 install** | **✅ `INSTALLED`** after the on-screen confirmation: payload in `/opt/usr/7hack`, NX-KS2 moved to `/opt/usr/7hack-disabled`, `7hack-wake` + `99-7hack.rules` written, `bluetoothd` back to stock (`5d78f883…` NX-KS2 wrapper → `ca93db9f…`), rootfs back to ro; rw window 0.8 s | `raw/install-0.4.0-record.txt` |
| 0.4.0 first use | menu did not open: user looked for "EV" (the NX1's exposure-compensation button is marked +/-); upstream notes say keyscan's double-click EV is NX500-only. 0.4.1 adds +/- + OK (NX-KS2's NX1 combo). Whether the udev hook started 7Hack: pending diag | user report |
| **0.4.1 diag (with 7hack-off)** | **hook never ran; rootfs ext4 inconsistency** | trigger fires (17:43 usb=1, 17:45 usb=0). `/etc/udev/rules.d/99-7hack.rules` and `/usr/local/bin/7hack-wake` present, payload present, but no `/tmp/7hack-wake.log`, no `boot.log`, no keyscan. Kernel: `EXT4-fs error … ext4_lookup … inode #13430 … systemd-udevd: deleted inode referenced: 44` at every boot; the install's own dmesg has `ext4_mb_generate_buddy: group 3, 3907 clusters in bitmap, 3908 in gd` during the rw window. Root cause and new rules: `docs/08-install-mode.md` section 0. Camera works normally (user). Repair: official 1.41 update (`RESTORE.md`) |
| **USB power cycle** | — | `started.txt` shows that after the 0.2.7 run the camera **restarted by itself every ~119 s for ~2 h** (≈60 boots, 10:50→12:47 camera time, no gaps) while it was connected to the Mac. Each boot: launcher at uptime ≈33.5 s → installer USB guard (exit 3, nothing written) → mass storage at ~39 s → power-off from Power Save (1 min) → the USB connection powers it back on. The same 2-min rhythm appears in the 0.2.1–0.2.4 period (all with the cable connected). Consequences: (1) the Mac's SD mount drops every ~2 min, so SD reads/writes over USB must be short, or use a card reader; (2) no 7Hack run happens outside USB unless the cable is unplugged. From the next deploy the launcher logs `usb=<0|1>` on each line. Log: `raw/started-usb-power-cycle.txt` |

## Body backup facts (reference NX1, 2026-11-29)
- `boot0` (4 MiB) = 512-byte header + `bootloader.bin` of fw 1.41, **byte-identical** → NX1 boot0 is now available
  for static analysis of the recovery GPIO combo (no disassembly needed).
- `boot1` (4 MiB) = `devicem4.bin` of fw 1.41, byte-identical, rest zero.
- `adj` (p1) and `pref_recovery` (p5) are **identical** (SHA-256 29e9d103…): p5 looks like a backup copy of the factory calibration.
- `adj` holds ~5.1 MB of non-zero data (factory calibration). Sizes: adj 20 MiB, rtos_data 50 MiB, pref 10 MiB, pref_default 30 MiB.
- Read speeds: ~6 MB/s eMMC read + SD write, ~1.5 min for all partitions with double-read verification.

Logs: `raw/install-0.2.0-interrupted.log`, `raw/install-0.2.2-sigterm.log`. No `/sys/class/power_supply` on NX1 (battery level unknown via sysfs).