# Release Notes — Samsung NX1 · 7Hack v1.5.3

**Source update:** 2026-12-11

**Target Body & Firmware:** Samsung NX1 on official firmware **1.41** (`SEQUENCE=13`)

The latest public SD archive is v1.5.1. The updated 1.5.3 Web Studio shutter and JPEG counting scripts have been tested with simulated camera I/O in ARM emulation. Verification of a new photo on the physical NX1 SD card is pending.

## Highlights
1. **Signed RSA-3072 OTA Updates & On-Camera Confirmation (`System > OTA Update`)**
   - Full RSA-3072 signature verification (`7h-ota-verify` linked to stock `libcrypto.so.1.0.0`), SHA-256 + strict USTAR archive validation, monotonic anti-rollback sequence (`13`), recoverable `trial` boots, and native `/sbin/reboot` support.
   - New **`System > OTA Update`** menu group (`OTA Update Status`, `Confirm Trial OTA`, `Schedule OTA Rollback`) lets you check OTA status, confirm a trial update directly on the camera without a computer, or arm rollback for the next cold boot.
2. **Display Stability & EVF-Safe UI (`EFL_NO_SWITCH=1`)**
   - `EV_OK.sh`, `splash.sh`, and OTA menu toasts check `MONITOROUT` (`monitor_sure_lcd`) and never force `st app disp lcd` or `st app disp auto`, avoiding EVF eye-sensor contention and unexpected screen blanking.
   - Continuous full-screen `7h-hud` Live LUT is retired in favor of idle preset selection, 960px **`Preview Latest JPEG`** (`BEFORE`/`AFTER` toggle on rear LCD), and atomic full-size **`Develop Latest JPEG Copy`** into `DCIM/1017HACK/`.
3. **Cooperative `flock` Job Locking & Guaranteed Shutter Release**
   - `7h-ctl job-lock` + `/proc/<pid>/stat` start-time token validation prevents concurrent job races and stale-PID signals.
   - Cancelling via **`Stop Active Job`** (including during `Bulb`, `AE Bracket`, `Shoot & Stack`, and `Smart Stack A->B`) releases `s2`/`s1` shutter keys, removes partial `.7h-part` files, and verifies cleanup before confirming.
4. **DCF Rollover-Safe Selection & Multi-Frame Stack Guards**
   - `latest_jpgs` sorts chronologically by mtime with DCF folder (`100PHOTO` -> `101PHOTO`) and same-second `SAM_9999 -> SAM_0001` wrap handling.
   - `JPEG Frame Average` (`live_nd.sh`), `Astro Stack + Dark` (`astro_stack.sh`), and `Live Composite` (`live_composite.sh`) now enforce `>= 2` DCIM JPEGs and report the exact frame count merged. The input paths also stay intact in Focus Merge, Live GND and Super-Res when folder or file names contain spaces.
5. **Private Key-Only SSH (`:2222`) & Loopback Web Studio (`127.0.0.1:8080`)**
   - Static Dropbear SSH binds only to the camera's private RFC1918 Wi-Fi IP with `ssh-ed25519` keys and `permitopen="127.0.0.1:8080"`.
   - Web Studio listens exclusively on `127.0.0.1:8080` behind the SSH tunnel with CSRF nonces and `DCIM`-only file serving.
6. **Pre-Flight Body Gate & Verified Preference Recovery**
   - `start.sh` validates `NX1` + `1.41` before staging to `/opt/usr/7hack` (`p14`), and `7hack-restore` restores and re-reads all 6 journaled `prefman` section-0 offsets before arming `7hack-off`.
