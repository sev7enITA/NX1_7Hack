# Samsung NX1 · 7Hack v1.5.0 Release Notes

**7Hack Web Studio v3 · Shutter-Armed Shooting · Native File Browser (`7h-viewer`) · 220/220 QEMU Tests Passing (Live NX1 Verified through `v1.4.1`)**

- **Package**: `NX1-7Hack-1.5.0-sdcard.zip` (`4.0M`)
- **SHA-256**: `f8a29001a7674613c07e6b9ad9bd9cbfa0abcc4f8c996798aa3e9c41b3191be4`
- **Repository**: https://github.com/sev7enITA/NX1_7Hack

---

## Highlights (`v1.3.4 → v1.5.0`)

1. **7Hack Web Studio v3 (`v1.5.0` — Verified in Docker/QEMU `220/220`, Live Camera Session Pending)**:
   - **100% Offline Mobile + Desktop PWA (`www/index.html`, `manifest.json`)**: served directly from the camera's `busybox httpd` on `:8080` (Wi-Fi `mlan0` or USB RNDIS `192.168.77.1:8080`) with zero external CDN requests and default credentials **`7hack` / `sev7en@lab`**.
   - **Live View Studio & Client-Side Canvas Overlays**: live frame/MJPEG stream, Tap-to-AF, Fullscreen mode, and real-time Canvas overlays (Frame Guides, RGB/Luma Histogram, Zebras, Edge Peaking) without saturating NX1's `496 MB` RAM.
   - **Full Remote Control (`www/cgi-bin/7h`)**: Capture trigger (`SEVENH_TRIGGER_DIRECT=1`), Drive/Quality/Trigger modes, Super-Res (`56MP`/`112MP`/`28MP Clean`), ND/GND/Astro/Focus Merge/Composite, Bulb, Intervalometer, HDR, Virtual NX1 Keypad, Focus Pro + A/B/INF + Cinema Rack, 17 LUTs + `.7hr` recipes, Bitrate presets, HUD overlays, Browser-to-Camera RTC Clock Sync, GPS EXIF, mod/`auto/` toggles (`off_webremote.sh`), Hardware Self-Test, logs, and background job progress with **STOP** (`job_stop`).
   - **SD Gallery & Lightbox (`7h-viewer --list-json`)**: browse `7HACK`, `DCIM`, and `ALL SD` including hidden files sorted newest-first, filter by type, inspect images/logs/video inline, download, or delete with confirmation.

2. **Live NX1 Assessment & Hotfix (`v1.4.1` — Verified Live on Physical NX1 `192.168.188.52`)**:
   - Added missing `7h-viewer` to `boot.sh` and `installer/install-7hack.sh` binary staging lists.
   - Upgraded `7h-viewer` to dynamic heap indexing (`MAX_ENTRIES=6144` via `calloc`, `<1.5 MB` `.bss` for `ld-2.13.so`) and `<10 KB` single-scanline JPEG `2x` zoom streaming — tested live on **3,372** DCIM files (`1,168` images), `56MP` JPEGs, and `.SRW` embedded previews.
   - Replaced bare `timeout 30` with `$BB timeout 30` in `start.sh`; added `7h-viewer --probe` to `selftest.sh` (**6/6 PASS** live on camera).

3. **Shutter-Armed Shooting & Native File Browser (`v1.4.0`)**:
   - **Physical Shutter Trigger (`7h-ctl wait-shutter`, `trigger_mode.sh`)**: Multi-shot modes arm cleanly without `EVIOCGRAB` so native `S1` AF/metering stays active, capture Frame 1 on physical `S2` press (`MENU`/`PB`/`DEL` cancels with 0 shots), or use an automatic **5-second countdown** (`run_countdown5`).
   - **Native EFL/libjpeg File Browser & Fullscreen Viewer (`7h-viewer`)**: Explore `7HACK`, `DCIM`, and `ALL SD` including hidden `.*` entries, sorted newest-first by default, with filters (`ALL`, `IMG`, `SR`, `LUT`, `VID`, `TXT`, `HID`), fast DCT-downscaled JPEG + `2x` zoom, `.SRW` preview, scrollable text/log viewer, and delete confirmation (**194** menu items across **32** groups).

## Install / Upgrade
1. Extract `NX1-7Hack-1.5.0-sdcard.zip` cleanly to the root of your SD card (e.g., `tools/copy-to-sd.sh NX1-7Hack-1.5.0-sdcard.zip /Volumes/<card>`).
2. Remove the battery for 5 s, reinsert, and power on (cold boot upgrades `/opt/usr/7hack` automatically without touching `p10`).
3. Verify on LCD with **`System > Hardware Self-Test`**, then launch **`CONN > Web Remote > Start Web Studio v3`** (or **`Web Studio at Boot`**) and open `http://<CAMERA_IP>:8080`.
