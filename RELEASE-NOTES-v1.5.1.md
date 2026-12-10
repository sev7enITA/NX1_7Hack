# Samsung NX1 · 7Hack v1.5.1 Release Notes

**Experimental archive.** The project reported 221 checks in Docker/QEMU. Earlier on-body tests cover selected workflows through v1.4.1. Physical verification of v1.5.1 is pending.

- **Package**: `NX1-7Hack-1.5.1-sdcard.zip` (`4.0M`)
- **SHA-256**: `e6ecf7119c6775032cebdda0e6db82621f654727c899e2a894020d6d1f5a104c`
- **Repository**: https://github.com/sev7enITA/NX1_7Hack

---

The SD package remains available for reproducibility. Use the [current recovery notes](RESTORE.md) before testing. The existing Stop Active Job path can terminate Bulb before it sends its normal shutter-release commands. Fixed-region contrast AF, JPEG upscaling and advisory ETTR describe the implemented capabilities.

## Changes in `v1.5.1` (Verified in Docker/QEMU `221/221`, Live Camera Check Pending)

1. **Menu Relaunch After Capture or Actions (`7h-menu.c`, `env.sh`, Menu Launchers)**:
   - Renamed `spawn_detached_sh()`'s double-forked watcher (`p2`) via `prctl(PR_SET_NAME, "7h-run")` and closed inherited FDs `3..64` (including evdev, lock, and X11 sockets), while `7h-menu` writes and removes its real UI PID in `/tmp/7h-menu.pid`. Replaced `pidof 7h-menu` with `menu_is_open()` across `EV_OK.sh`, `EV_EV.sh`, `TOUCH_SWIPE.sh`, and `TOUCH_TAP2.sh` to allow the menu to reopen during long capture or stack operations.
   - Added `pipe`-synchronized `/tmp/7h-busy` state tracking, a slim top-edge live progress pill (`7h-popup --busy`, `680×42`), a live bottom busy banner inside `7h-menu`, and **`Stop Active Job`** (`stop_job.sh` in `Shooting > Super-Res` and `System > Status & Log`) wired into `superres.sh`, `stack_common.sh`, `lut_develop.sh`, `focus_smart_stack.sh`, `focus_merge.sh`, `live_nd.sh`, `live_gnd.sh`, `live_composite.sh`, `astro_stack.sh`, `hdr.sh`, `bulb.sh`, `intervalometer.sh`, and `focus_bracket.sh`.

2. **Changes Targeting Display Blanking (`7h-menu.c`, `7h-viewer.c`, `7h-keys.c`, `EV_AEL.sh`, `env.sh`)**:
   - Removed global X11 `ecore_x_dpms_enabled_set` (`DPMSDisable`/`DPMSEnable`) calls from `7h-menu.c` and `7h-viewer.c` so closing a 7Hack UI no longer triggers Xorg DPMS blanking against stale X11 idle timestamps when using evdev hardware controls.
   - Added `EV_CHORD_MS=2000` chord expiration and wake/disconnect `ev_down=0` resets in `7h-keys.c`.
   - Hardened `EV_AEL.sh` so stealth screen-off requires explicit opt-in (`state/stealth_key.on`) and never triggers while the menu is open (while always restoring LCD/EVF if `/tmp/7hack-stealth` is active).
   - Scoped `efl_begin()` display switching to `EFL_ALLOW_SWITCH=1` (explicit UI launchers with clean `efl_end`) so background `msg()` toasts never force `st app disp lcd` / `st app disp auto` switches mid-shoot.

## Install / Upgrade
1. Extract `NX1-7Hack-1.5.1-sdcard.zip` cleanly to the root of your SD card (e.g., `tools/copy-to-sd.sh NX1-7Hack-1.5.1-sdcard.zip /Volumes/<card>`).
2. Remove the battery for 5 s, reinsert, and power on (cold boot upgrades `/opt/usr/7hack` automatically without touching `p10`).
