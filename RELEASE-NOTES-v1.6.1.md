# Samsung NX1 · 7Hack v1.6.1 — Consolidated Field Testing Release Notes

**Architecture:** Independent SD-boot extension loaded at startup on Samsung NX1 cameras running official Samsung firmware **1.41** (zero firmware or rootfs modifications)  
**Author:** Fabrizio Degni · License: GNU GPL-3.0 (third-party notices in `7hack/LICENSES/THIRD-PARTY.md`)

## Highlights in 1.6.1

1. **Full Touch-Mask Session Supervision (`7h-touch-session` on `7h-menu` and `7h-viewer`)**
   - Addresses the physical NX1 `mms100s_ts` kernel driver behavior (`drivers/input/touchscreen/mms100s_ts.c`), where resume assigns `/sys/bus/i2c/drivers/mms_ts/2-0048/mask = 1` and suppresses evdev slot/coordinate/sync delivery.
   - Supervises `Home` (`EV_OK.sh`, `EV_EV.sh`, `TOUCH_SWIPE.sh`, `TOUCH_TAP2.sh`), `Camera Status` (`status.sh`), `SD File Browser` (`viewer.sh`), and `Preview Latest JPEG` (`lut_develop.sh preview`), with safe cross-window handoff protection so an exiting parent window never re-masks an active child window.
   - Dual-path raw evdev + Evas pointer/multi-touch arbitration in both `7h-menu` and `7h-viewer`.

2. **Unified 1.6.1 Binaries, Packaging & Diagnostic Bundle**
   - Every binary, startup splash, menu screen, status page, and telemetry log now reports **`1.6.1`** (`OTA SEQUENCE` bumped monotonically to `17`).
   - All 30 ARM ELF binaries reside uniformly in `7hack/bin/` and are staged cleanly by `boot.sh` / `start.sh` into `/opt/usr/7hack/bin/`.
   - `System > Status & Log > Save Logs to SD` (`save_logs.sh`) now exports `touch-s3.log`, `power-b4.tsv` / `power-b4.tsv.1`, `panorama.tsv`, `samsung-look.log`, `start-*.txt`, and active `7h-touch-session` / `7h-cliprate` process snapshots into `7hack-logs/<timestamp>/`.

3. **Social JPEG Crops, MP4 Whole-File Data Rate & 10-Minute Power Recorder**
   - `SHOOT > Social JPEG`: `Square 1:1`, `Portrait 4:5`, `Story 9:16`, and `Wide 16:9` non-destructive copies in `DCIM/1017HACK` with half-resolution DCT fallback for >64 MiB rotated crops.
   - `VIDEO > Recording Tools > Latest Clip Data Rate`: whole-file MP4 average Mb/s via `moov`/`mvhd` inspection with active-recording size verification.
   - `7hack/POWER-TRACE`: opt-in 10-minute cold-boot recorder (`7hack/logs/power-b4.tsv`) for rear LED, display routing, and power-switch correlation.
