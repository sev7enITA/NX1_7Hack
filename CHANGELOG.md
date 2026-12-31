# Changelog — Samsung NX1 · 7Hack

7Hack is an independent SD-boot extension for the Samsung NX1 running official Samsung firmware 1.41. All notable changes to the project are documented in this file.

## [1.6.2] · 2026-12-31 · NX1 field-test prerelease

- **Save Logs to SD** now reports a failed copy as an incomplete export. It keeps successful files, omits partial copies and records copied, missing and failed diagnostics in `export-status.tsv`. Each export uses its own folder.
- Added a packaged ARM BusyBox/QEMU regression for a write failure while copying `power-b4.tsv`. It also checks a normal export, an optional absent trace and repeated exports into unique directories.
- Complete English SD archive for Samsung NX1 firmware 1.41. [Release notes](RELEASE-NOTES-v1.6.2.md) · [Italian field-test video checklist](docs/1.6.2-AGENDA-VIDEO-IT.md)

## [1.6.1] · 2026-12-27 · Consolidated Field Testing Release

### Added
- **Kernel Touch-Mask Session Supervisor (`src/mods/7h-touch-session.c`, `EV_OK.sh`, `status.sh`, `viewer.sh`, `lut_develop.sh`)**:
  - Supervises rear-LCD EFL windows (`7h-menu` and `7h-viewer`) against Samsung's `mms100s_ts` resume touch-mask policy (`/sys/bus/i2c/drivers/mms_ts/2-0048/mask=1`). Waits for window PID/telemetry readiness, reconfirms rear-LCD output, requests `mask=0` once while `vddcntl=1`, records cumulative `mms_ts` IRQ deltas and window touch counters to `7hack/logs/touch-s3.log`, and restores `mask=1` on exit unless natively remasked or handed off to an active replacement 7Hack touch window.
- **Left-Rail Touch Menu, Dual-Path Touch Arbiter & Social JPEG / MP4 Tools (`7h-menu.c`, `7h-viewer.c`, `7h-stack.c`, `7h-cliprate.c`, `menu.7hm`)**:
  - Persistent left rail (`Home` + 6 categories, 24 groups, 104 routed entries) with quick-launch Home shortcuts (`Mods`, `Video`, `JPEG Stack`, `Camera Status`) and dual-path touch arbitration (`pending` → `raw` / `evas` / `multi`) plus atomic `/tmp/7h-menu.touch`, `/tmp/7h-viewer.touch`, and `/tmp/7h-menu.location` telemetry.
  - Added `SHOOT > Social JPEG` centered aspect-ratio copies (`Square 1:1`, `Portrait 4:5`, `Story 9:16`, `Wide 16:9`) with automatic half-resolution DCT fallback when rotated crops exceed 64 MiB, and `VIDEO > Recording Tools > Latest Clip Data Rate` (`7h-cliprate`).
- **10-Minute Field Display & Power Recorder (`7h-keys.c`, `POWER.sh`, `splash.sh`, `POWER-TRACE`)**:
  - Opt-in cold-boot diagnostic trace (`7hack/logs/power-b4.tsv`, 128 KiB `.1` rotation) sampling LEDs, SD block stats, `di-camera-app` task state, bounded 10s `MONITOROUT` queries (paused after `KEY_POWER` until wake),cooperative `/tmp/7h-power.phase` state, and window touch counters without altering Samsung timers, panel power, or monitor routing.

### Fixed
- **Unified Version & Repository Source Alignment (`VERSION`, `SEQUENCE=17`, `boot.sh`, `Makefile`, `LICENSES/THIRD-PARTY.md`)**:
  - Unified all 30 ARM binaries, cold-boot splash (`SEVENH_SPLASH_VERSION`), `Home`, `Camera Status`, `About`, and `power-b4.tsv` on version `1.6.1` (`OTA SEQUENCE=17`), consolidated all executables under `7hack/bin/`, normalized ZIP file modes, added `dropbearmulti` attribution to `THIRD-PARTY.md`, and updated `save_logs.sh` (`Save Logs to SD`) to bundle `touch-s3.log`, `power-b4.tsv*`, `panorama.tsv`, and `start-*.txt`.

## [1.6.0-beta.2] · 2026-12-23 · Experimental SD build

- English SD package refresh on 23 December 2026. All six user guides, Web Studio, capture feedback and the offline report now use English. The 28 files in `7hack/bin` and the Beta 2 version are unchanged. [Package source](https://github.com/sev7enITA/NX1_7Hack/tree/6427c43cb5cb450a58baf2b082ad61f4b27cc757) · [Updated checksums](https://github.com/sev7enITA/NX1_7Hack/releases/download/v1.6.0-beta.2/SHA256SUMS-1.6.0-beta.2.txt)
- Touch-first navigation with six categories, 23 groups, 98 actions and contextual guides. Camera Status now shows Overview and Hardware pages. About identifies Fabrizio Degni as the 7Hack author.
- Restored Mods and Video entries for framing, scopes, diagnostics and reversible experimental preferences. Added a power report, manual session pause, bounded display queries and job cancellation on a Linux power event.
- Improved JPEG job cleanup, preset feedback, temporary preview, separate copy export and Last JPEG Result.
- [Explore all screens](https://fabriziodegni.com/NX1/menu-beta2.html). The 104 ARM workflow checks include six expected refusals. Physical shutdown, AF light, display, touch and JPEG output still require NX1 validation. [Release notes and known limits](RELEASE-NOTES-v1.6.0-beta.2.md)

## [1.6.0-beta.1] · Public Beta 1

- Rear LCD and Web Studio have centered XPan 65:24 and 21:9 guides. Panorama export makes a separate JPEG in `DCIM/1017HACK` and writes the actual pixel dimensions and normalized orientation.
- Web Studio waits for the selected JPEG, SRW or matching JPEG+SRW before confirming a single shot. The status survives browser reload or a temporary connection loss. The DCIM gallery refreshes visible entries and marks completed pairs.
- The camera menu verifies individual physical shots and records SD write throughput and burst drain as separate measurements. The offline report includes capture, panorama and SD diagnostic logs.
- The public SD package targets the Samsung NX1 on Samsung firmware 1.41. ARM emulation covered panorama export, JPEG playback, capture logging and OTA validation with a test key. Physical NX1 validation of this beta is pending. See the [release notes](RELEASE-NOTES-v1.6.0-beta.1.md) and [test and recovery guide](docs/BETA-1.6.0-IT.md).

## [1.5.4] · 2026-12-11 · GM

### Added

- The SD archive and OTA companion include the offline session review tool for Mac. The HTML report shows source and output thumbnails, partial Super-Res merges, missing outputs and unreadable JPEGs.
- Super-Res traces each source path and the requested and merged frame counts. Super-Res and LUT development log the phase at which a job stops. LUT traces cover preset selection, missing or still-writing sources and failed exports.
- The final RSA-3072 OTA for the 1.5.3 trust configuration uses sequence 15. The companion archive includes the updater, the public verification key and the upgrade instructions. The SD bootstrap also uses sequence 15.

### Included from the 1.5.3 development line

- Web Studio checks for a new, stable JPEG or SRW after remote capture. JPEG stack scripts preserve paths containing spaces. Super-Res records these paths intact.
- Popup subprocesses close their copy of the job lock so consecutive jobs can acquire it after the current operation finishes.

## [1.5.3] — 2026-12-11 (Signed OTA Hardening, Display Stability, Cooperative Job Lock & Audit Fixes)
### Added
- **Signed RSA-3072 OTA Architecture & On-Camera Controls (`ota.sh`, `src/dyn/7h-ota-verify.c`, `tools/nx1-ota.py`, `menu.7hm`)**:
  - Added `7h-ota-verify` (linked against NX1 `libcrypto.so.1.0.0`) for on-camera RSA-3072 manifest signature verification and strict USTAR payload archive validation (`SEQUENCE=13`), monotonic `highwater` anti-rollback, recoverable `trial` boot staging, and native `/sbin/reboot` support.
  - Exposed on-camera **`System > OTA Update`** actions (`OTA Update Status`, `Confirm Trial OTA`, `Schedule OTA Rollback`) with EVF-safe rear-LCD toast feedback (`EFL_NO_SWITCH=1`) and updated `7h-menu` `? GUIDE` help descriptions.
- **Private Key-Only SSH & Loopback Web Studio Tunnel (`ssh_access.sh`, `dropbearmulti`, `webremote.sh`, `www/cgi-bin/7h`)**:
  - Static ARMv7 `dropbearmulti` (`:2222` on private RFC1918 `mlan0`, `ssh-ed25519` public keys only, `permitopen="127.0.0.1:8080"`) paired with loopback-only Web Studio (`127.0.0.1:8080`) using per-session CSRF nonces and `DCIM`-confined downloads.
  - Opt-in Lab Telnet (`:2323`) requiring `7hack-lab-telnet` and a unique 16+ character password in `7hack/telnet_pass.txt`.
- **Post-Capture LUT Before/After Preview & Desktop Session Review (`lut_develop.sh`, `7h-viewer --look-preview`, `tools/review-session.py`)**:
  - Replaced continuous full-screen `7h-hud` Live LUT with idle preset selection, fast 960px `BEFORE`/`AFTER` LCD comparison (`lut_develop.sh preview`), and atomic full-resolution export to `DCIM/1017HACK/` (`lut_develop.sh develop`).
  - Added `tools/review-session.py` (`tests/test_review_session.py`) to inspect SD session logs and outputs offline on desktop.

### Fixed
- **Web Studio remote shutter.** Uses the Samsung half-press and full-press sequence and releases both keys. Reports a saved shot only after detecting a new JPEG or SRW with a stable size in `DCIM`. A request that produces no file returns an error. The physical NX1 SD write still awaits verification for this revision.
- **Job lock cleanup.** Notification processes no longer inherit the job lock. A completed Super-Res request leaves the lock available for the next job.
- **JPEG paths containing spaces.** JPEG Frame Average, Live Composite, Astro Stack, Focus Merge, Live GND and Super-Res keep each input path intact. Their minimum-frame checks and result counts use actual files. ARM emulation covers one- and two-JPEG cases with spaces in both folder and file names.
- **Display Blanking & Boot Safety (`start.sh`, `boot.sh`, `EV_OK.sh`, `splash.sh`, `restore_prefs.sh`)**:
  - Verified model `NX1` + firmware `1.41` *before* touching `/opt/usr/7hack`, retired risky persistent `auto/` scripts, added `7hack-restore` verified preference recovery across all 6 journaled `prefman` offsets, and eliminated `st app disp lcd` / `st app disp auto` switching in `EV_OK.sh` (`EFL_NO_SWITCH=1` + `monitor_sure_lcd`).
- **Cooperative `flock` Job Lock, Shutter Key Release & Atomic Stack Writes (`env.sh`, `7h-ctl job-lock`, `stop_job.sh`, `stack_common.sh`, `superres.sh`, `focus_smart_stack.sh`)**:
  - Replaced PID-only busy checks with FD-9 `7h-ctl job-lock` + `/proc/<pid>/stat` `(pgid, sid, starttime)` token verification, guaranteed `s2`/`s1` shutter release and `.7h-part.$$` cleanup on cancel/exit, and wrapped `focus_smart_stack.sh`'s `bracket-ab` in `job_run` for clean mid-sweep cancellation.
- **DCF Rollover-Safe `latest_jpgs` & Multi-Frame Stack Guards (`stack_common.sh`, `live_nd.sh`, `astro_stack.sh`, `live_composite.sh`, `ettr.sh`)**:
  - Upgraded `latest_jpgs` to sort chronologically by modification timestamp with DCF folder and same-second `SAM_9999 -> SAM_0001` wrap tie-breaking.
  - Added `>= 2` input JPEG checks and exact frame-count reporting in `live_nd.sh`, `astro_stack.sh`, and `live_composite.sh`, and fixed `ettr.sh` 1/3-EV click reporting.

## [1.5.1] — 2026-12-05 (Menu Availability, Live Busy Pill & Display Blanking Fix)
### Fixed
- **Menu Unavailable After Capture/Action (`src/dyn/7h-menu.c`, `env.sh`, `EV_OK.sh`, `EV_EV.sh`, `TOUCH_SWIPE.sh`, `TOUCH_TAP2.sh`)**:
  - `spawn_detached_sh()` now renames the background watcher child (`prctl(PR_SET_NAME, "7h-run")`) and closes inherited FDs `3..64` (including evdev/lock/X11 sockets), while `7h-menu` writes its real UI PID into `/tmp/7h-menu.pid` and unlinks it cleanly on launch/exit. All four menu launchers now check `menu_is_open()` (`/tmp/7h-menu.pid` + `/proc/$MPID/comm == 7h-menu*` or `mod_gui`) instead of `pidof 7h-menu`, so the menu re-opens immediately even while a long job runs.
  - Added race-free `pipe`-synchronized `/tmp/7h-busy` state tracking (`PID`, `PGID`, `START`, `LABEL`, `STAGE`), a live bottom busy banner inside `7h-menu`, a slim top-edge live status pill (`7h-popup --busy`, `680×42`), `busy_guard`/`busy_watch_start`/`busy_stage`/`busy_watch_stop` across shooting & stacking scripts (`superres.sh`, `stack_common.sh`, `lut_develop.sh`, `focus_smart_stack.sh`, `focus_merge.sh`, `live_nd.sh`, `live_gnd.sh`, `live_composite.sh`, `astro_stack.sh`, `hdr.sh`, `bulb.sh`, `intervalometer.sh`, `focus_bracket.sh`), and `stop_job.sh` (**`Stop Active Job`** in `Shooting > Super-Res` and `System > Status & Log`).
- **Sudden Unprovoked Display Blanking (`src/dyn/7h-menu.c`, `src/dyn/7h-viewer.c`, `src/mods/7h-keys.c`, `EV_AEL.sh`, `env.sh`)**:
  - Removed global X11 `ecore_x_dpms_enabled_set` (`DPMSDisable`/`DPMSEnable`) calls from `7h-menu.c` and `7h-viewer.c` so closing a 7Hack UI no longer re-enables Xorg DPMS against stale X11 idle counters while using evdev hardware controls.
  - Added `EV_CHORD_MS=2000` chord expiration and wake/disconnect `ev_down=0` resets in `7h-keys.c`.
  - Hardened `EV_AEL.sh` so stealth screen-off (`st app bb lcd off` / `evf off`) requires explicit opt-in (`state/stealth_key.on`) and never runs while `menu_is_open`, while always restoring displays if `/tmp/7hack-stealth` is active.
  - Scoped `efl_begin()` display switching to `EFL_ALLOW_SWITCH=1` so background `msg()` toasts never force `st app disp lcd` / `st app disp auto` transitions mid-shoot, and restored `efl_end` cleanly on menu exit (**221/221** Docker/QEMU tests pass).

## [1.5.0] — 2026-12-04 (7Hack Web Studio v3)
### Added
- **Offline Local Web Studio PWA (`payload/www/index.html`, `manifest.json`)**: complete responsive Italian UI served from the camera's built-in `busybox httpd` on port `8080` over Wi-Fi (`mlan0`) or USB RNDIS (`192.168.77.1:8080`), with zero external CDN dependencies and default service credentials (`7hack` / `sev7en@lab`).
- **Live View Studio & Client-Side Canvas Overlays**: live frame/MJPEG stream, Tap-to-AF, Fullscreen mode, and real-time client-side Canvas overlays for Frame Guides, RGB/Luma Histogram, Zebras, and Edge Peaking without saturating the camera's `496 MB` RAM.
- **Full Remote Controls & Virtual NX1 Keypad (`payload/www/cgi-bin/7h`)**:
  - **Capture & Computational Modes**: Shutter trigger (`SEVENH_TRIGGER_DIRECT=1` for instant remote capture), Drive/Quality/Trigger mode controls, Super-Resolution (`56MP` / `112MP` / `28MP Clean`), ND/GND/Astro/Focus Merge/Composite stacks, Bulb Timer, Intervalometer, HDR, Virtual NX1 Keypad (`key` whitelist), and background job status bar with **STOP** (`job_stop`).
  - **Focus Pro**: AF mode switching, CDAF/Starry/Precision/Trap Pro (`af_pro`), A/B/INF memory (`focus_mem`), and Cinema Rack pull (`rack`).
  - **Look & Video**: 17 built-in & `.cube` LUTs (live LCD HUD & JPEG bake), `.7hr` Recipe export/slot apply, bitrate presets, and LCD-HUD overlays.
  - **SD Gallery & File Browser (`7h-viewer --list-json`)**: browse `7HACK` outputs, `DCIM`, and `ALL SD` including **hidden dotfiles/folders** sorted newest-first by default, with filter tabs, inline Lightbox preview (image/text/video), direct download, and confirmation-guarded deletion (`del`).
  - **System & Telemetry**: live battery/SD/Wi-Fi telemetry, Browser-to-Camera RTC Clock Sync, GPS EXIF tagger, mod & boot-auto (`auto/`) toggles (`off_webremote.sh`), Hardware Self-Test runner, and live log inspector.
- **Menu & Staging Updates (`menu.7hm`, `webremote.sh`, `start.sh`)**: updated `CONN > Web Remote` (`Start Web Studio v3` / `Web Studio at Boot`) and ensured executable `www/cgi-bin/7h` permissions during payload staging (**220/220** Docker/QEMU tests pass).

## [1.4.1] — 2026-12-04 (Live NX1 Assessment & Hotfix)
### Fixed (Verified Live on Physical NX1 `192.168.188.52`, fw 1.41)
- **Missing `7h-viewer` Staging on Boot/Install (`boot.sh`, `installer/install-7hack.sh`)**: added `7h-viewer` to both hardcoded binary copy lists so cold-boot RAM staging (`MODE=start`) and `MODE=install` always copy `7h-viewer` into `/opt/usr/7hack/bin/`.
- **High-Capacity SD Indexing (`src/dyn/7h-viewer.c`)**: raised `MAX_ENTRIES` from `1024` to `6144` with dynamic heap allocation (`calloc`) and oldest-eviction under `SORT_NEWEST` so large cards (`3,372` DCIM files / `1,168` images tested live) never truncate before sorting, while keeping `.bss` `<1.5 MB` for `ld-2.13.so` compatibility.
- **Zero-Frame-Buffer Streaming JPEG Viewer (`src/dyn/7h-viewer.c`)**: replaced full-frame `malloc(ow * oh * 3)` in `2x` zoom with single-scanline (`<10 KB`) streaming into `view_fb` for `56MP`/`112MP` viewing under NX1's `496 MB` RAM budget.
- **Busybox `timeout` Compatibility (`start.sh`) & Hardware Self-Test (`selftest.sh`, `save_logs.sh`, `env.sh`)**: replaced bare `timeout 30` with `$BB timeout 30`, added `7h-viewer --probe` to `selftest.sh` (**6/6 PASS** live), archived `viewer.log` in `save_logs.sh`, and made countdown popups synchronous in `run_countdown5()`. Added packaging completeness test (`219/219` QEMU tests PASS).

## [1.4.0] — 2026-12-04 (Shutter-Armed Trigger & Native File Browser/Viewer)
### Added
- **User-Triggered Shooting (`7h-ctl wait-shutter`, `env.sh`, `trigger_mode.sh`, `stack_common.sh`)**: Selecting Super-Resolution (`56MP` / `112MP` / `28MP Clean`), `Smart Stack A->B`, `Focus Bracket`, `HDR`, `Bulb Timer`, or `Intervalometer` no longer fires immediately. The camera arms cleanly without `EVIOCGRAB` so native half-press `S1` AF/metering works normally, waits for your physical Shutter `S2` press (`MENU`/`PB`/`DEL` cancels with 0 shots fired), captures Frame 1 from your own `S2` click, and shoots any remaining burst frames automatically.
- **Automatic 5-Second Countdown Fallback (`run_countdown5`, `trigger_mode.sh`)**: If `S2` shutter-wait is unavailable or when switching to `Trigger: 5s Countdown` in `Shooting > Super-Res`, runs an on-screen `5..4..3..2..1` timer so you can focus and steady the camera before exposure begins.
- **Native EFL File Browser & Fullscreen Viewer (`src/dyn/7h-viewer.c`, `viewer.sh`)**: Explore `7HACK` outputs (`DCIM/1017HACK`, `7HACK`, logs), full `DCIM`, and the entire SD card (`ALL SD`) including **hidden dotfiles & folders (`.*`)** — sorted **newest shot first (`mtime DESC`) by default**. Supports filtering (`ALL`, `IMG`, `SR`, `LUT`, `VID`, `TXT`, `HID`), fast DCT-downscaled JPEG viewing via `libjpeg.so.8` + `2x` center zoom + `Prev`/`Next`, embedded JPEG preview for `.SRW` RAWs, scrollable log/text viewing, and delete confirmation (`OK` confirm / `MENU` cancel). Added entries in `Shooting > Super-Res`, `Look & Color > Live LUT`, and `System > Status & Log`, plus `218/218` Docker/QEMU tests passing and all 7 dynamic binaries audited (`ET_EXEC`, `EABI5 softfp`, `<= GLIBC_2.13`).

## [1.3.4] — 2026-12-04 (Live NX1 Hardware Verified)
### Fixed (Verified Live on Physical NX1 `192.168.188.52`, fw 1.41)
- **Live-View PPU `0xFB2E4AE0` Support (`nx7_lv.c`, `7h-vision.c`)**: live hardware telemetry revealed the DRIMe V primary Live-View framebuffer sits at `0xFB2E4AE0` (`c=0xFB335B70`, `720×404` NV12) — above our previous `0xF8000000` ceiling. Widened DDR physical upper bound to `0xFFF00000U`, switched `copy_phys()` to unsigned `syscall(SYS_mmap2, ...)` page offsets (preventing 32-bit `off_t` sign-extension on `>= 0x80000000`), and added Case 5 to `7h-vision ppu-test`.
- **Real Wi-Fi Interface `mlan0` (`env.sh`, `telnet_now.sh`, `webremote.sh`)**: NX1 exposes Wi-Fi on `mlan0` rather than `wlan0`. Added `net_ip()` checking `mlan0`, `wlan0`, `uap0`, `usb0` with IPv4 fallback so Telnet and Web Remote accurately display the camera IP and persist `telnet_ip.txt` / `webremote_ip.txt` on SD.
- **Default Service Auth on Web Remote (`webremote.sh`, `usb_rndis.sh`)**: auto-seeds `7hack` / `sev7en@lab` (or SD override `7hack/webremote_pass.txt`) in `httpd.conf` so Web Remote `:8080` works out-of-the-box without needing the virtual keyboard popup.
- **Missing `busybox nice` Applet (`stack_common.sh`)**: real NX1 `busybox` lacks the `nice` applet (`nice: applet not found`), blocking `run_stack` for Super-Resolution, LUT Develop, Auto-LUT, Focus Merge, Astro, Live ND/GND/Composite, and JPEG Recompress. Replaced with `/usr/bin/nice -n 10` (fallback direct execution).
- **Live Hardware Test Results**: `selftest.sh` **5/5 PASS** (`MONITOROUT=LCD`, `LV_TAP_0x20830000`, `AF_POS=1540`), `7h-vision hist`/`ettr` (`rc=0`), `7h-hud` Waveform & Live LUT running, Web Remote `HTTP/1.1 200 OK`, real 28 MP→56 MP Super-Res (`DCIM/1017HACK/SR560001.JPG`, `9072×5108`, `11.6 MB`), real 3D LUT bake (`DCIM/1017HACK/LUT_0001.JPG`, `6480×3648`, `6.1 MB`), and **215/215** QEMU suite tests passing.

## [1.3.3] — 2026-12-04 (Engineering Telnet & Persistent SD Trace)
### Added
- **Default Engineering Telnet Password (`telnet_start.sh`)**: auto-seeds salted SHA-256 `sev7en@lab` when `$D/state/telnet.pw` is absent (overridable anytime via SD `7hack/telnet_pass.txt` or menu), keeping `tlogin.sh` password-authenticated.
- **Crash-Safe `popup_entry` Guards (`telnet_pw.sh`, `webremote_pw.sh`)**: added `menu_settle`, `monitor_sure_lcd`, and `efl_begin`/`efl_end` to prevent virtual-keyboard crashes on EVF or mid-transition.
- **Persistent SD Action Tracing (`7h-menu.c`, `save_logs.sh`)**: every menu action logs timestamp, duration (`ms`), exit code, and `stdout`/`stderr` with `fsync` to `SD/7hack/logs/trace.log` (and errors to `actions.log`); extended `save_logs.sh` to collect `7h-popup.log`, `trace.log`, `actions.log`, and `telnet_ip.txt`.
- **Mac/Linux Live Telnet Harness (`tools/cam-test.py`)**: pure-Python stdlib `--scan`, `--diag`, `--cmd`, and fast `--push` helper (`214/214` tests).

## [1.3.2] — 2026-12-04 (EFL Overlay & Capture Hardening)
### Fixed
- **EFL Notification Window Type & Alpha (`7h-hud.c`, `7h-popup.c`, `7h-button.c`)**: disassembly of real `vendor/bin/onscreen_key` (`0x9030`), `libelementary.so.1` (`0xf4de4`), and `libgui.so` (`0x4620..0x4694`) confirmed `ELM_WIN_NOTIFICATION = 11` (not `4`), zero `elm_win_layer_set`, and `elm_win_alpha_set(1)` + `elm_win_borderless_set(1)` for transparent Live-View overlays.
- **Fail-Fast HUD & Menu Error Popups (`7h-hud.c`, `hud.sh`, `7h-menu.c`, `env.sh`)**: `7h-hud` exits non-zero when initial Live-View grab fails instead of staying blank; `UI.touch_in_col3` reset in `on_hit_row_down()`; `7h-popup` fallback on exec `126`/`127`.
- **Empty-SD `awk` Bug & Shutter Fallbacks (`stack_common.sh`, `superres.sh`, `bulb.sh`, `hdr.sh`, `www/cgi-bin/7h`)**: fixed `awk 'NR==FNR...'` discarding all captured frames when `DCIM` had zero prior JPGs (`FILENAME==ARGV[1]`); added lowercase `s1`/`s2` physical shutter fallback and explicit `RAW-only (.SRW)` alert (`212/212` tests).

## [1.3.1] — 2026-12-02 (Audit Hardening & Non-Destructive EXIF)
### Fixed & Added
- Streaming `<160 KB` non-destructive `7h-exif` preserving original `IFD0`, `IFD1` thumbnail, and Samsung MakerNote across `II`/`MM` JPEGs.
- Real NX1 kernel sysfs `/sys/class/usb_mode/usb0` for `usb_rndis.sh`, `%5.1f Mbps` / `MB/s * 8` parsing in `bitrate.sh bench`, clean `scopes none` HUD shutdown, Bilinear+USM `RING_H=4` Super-Res to `DCIM/1017HACK`, premultiplied Evas alpha, `syscall(SYS_clock_gettime)` wake guard, Starry AF 3-point fine pass, safe `7h-lut3d hw-probe` disarm, and `209/209` QEMU tests.

## [1.3.0] — 2026-12-02
- Hardware overhaul: standardized DCF 2.0 `DCIM/1017HACK/*.JPG` outputs, `auto_lut.sh`, `film_mode` & `nopoweroff` `st` commands, and `selftest.sh`.

## [1.1.1] – [1.2.0] — 2026-12-01 (JPEG Pro, Ghost HUD & `? GUIDE`)
- 4-tier JPEG compression (`Q100 4:4:4` to `Q75 4:2:0` + `recompress`), zero-CPU Ghost Onion-Skin (`38%` Full + `30%` Pano Edge R/L/Down), interactive `? GUIDE` modal (`DEL`/`FN`/`AEL`/touch), and `GUIDA-UTENTE-IT.md` (`200/200` tests).

## [1.1.0] — 2026-11-30 (Focus & Super-Resolution Pro)
- Handheld `56 MP` (`1.4×`), `112 MP` (`2.0×`), and `28 MP Clean` Super-Res (`7h-stack superres`), Precision CDAF Lock & Eye-Zone AF, Focus-Trap Catch-AF, Dual-Color Peaking + Sharpness Gauge, Cinema S-Curve Rack A→B (`rack-ease`), Smart `bracket-ab`, `3×3` Laplacian Focus-Merge, and Cinema 4K 200M / FHD120 (`195/195` tests).

## [1.0.0] – [1.0.3] — 2026-11-29 – 2026-11-30 (Cutting Edge 2026 & HD Sony UI)
- Complete dynamic `softfp` glibc 2.13 EFL 3-column Sony Alpha UI (`7h-menu`, `7h-popup`, `7h-button`, `7h-hud`), `/dev/event0`+`1`+`2` D-Pad/3-dial/touch navigation, clean OSD default, 14 LUMIX/Fuji `.cube` LUTs with live LCD preview, Web Remote v2, `.7hr` recipes, Film Mode, and USB RNDIS.

## [0.1.0] – [0.9.0] — 2026-11-28 – 2026-11-29 (Foundations & Hardware Discovery)
- Verified `info.tg` cold-boot trigger, RAM-launched `MODE=backup` (`15/15` SHA-256 checksums), Safety Stop protecting `p10` from ext4 corruption, `MODE=start` on `p14`, `7h-keys` Method B touch gestures, Docker `crt0-dyn.S` `glibc 2.13` dynamic toolchain, and `libmmutil_movie` bitrate caps.
