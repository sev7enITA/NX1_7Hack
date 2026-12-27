# 06: Stock NX1 1.41 → NX-KS2 2.88 → 7Hack 2026

Study base: NX-KS2 2.88 (KinoSeed, 2017-02-02), reconstructed in
[ge0rg/nx-ks-mod](https://github.com/ge0rg/nx-ks-mod) @ `e2c52e2`. The live NX-KS2 install on the reference body is in
`re-notes/nx1-live-1.41.md`. **NX-KS2 has no licence file**, so 7Hack copies none of its scripts. Each
feature is re-specified and rewritten (C via `nx7`, or our own scripts), with credit in `CREDITS.md`.

Legend: Wave = 7Hack roadmap wave where the item lands. **P** = parity rewrite (with improvements), **N** = new in 7Hack.

## A. Architecture (where NX-KS2 is weakest)

| Area | Stock 1.41 | NX-KS2 2.88 | 7Hack 2026 | Wave |
|---|---|---|---|---|
| Install | – | SD `info.tg` → `install.sh`; **replaces `/usr/sbin/bluetoothd`** with a stub | SD installer with pre-flight checks and dry run; one documented hook; NX-KS2/nx-on-wake cleanup | 1 |
| Start-up | – | Only when **Bluetooth** starts; its wrapper never runs the real `bluetoothd` (BT broken) | `7hack-wake` (udev rule): starts on every SD mount (cold boot **and** warm wake) regardless of BT; stock `bluetoothd` restored; kill switch `7hack-off` on the SD (`08-install-mode.md`). Own hibernation snapshot: research (wave 5) | 1 |
| Backup | – | none (FullSave = prefman only) | **Calibration/pref partitions (p1, p2, p3, p5, p8) + prefman + settings backed up to SD with SHA-256**, before anything is written | 1 |
| Uninstall / restore | Firmware update | Re-run installer / menu "Uninstall"; prefman flags survive | **Uninstall 7Hack** (removes only 7Hack files + hook, also resets the prefman flags 7Hack set) + **`RESTORE.md`** step-by-step guide to the official firmware (no Samsung files shipped) | 1 |
| Patching method | – | `poker` writes **hard-coded RAM addresses** in `di-camera-app`, without checking | **Symbol-verified patches**: offsets come from `di-camera-app`'s own C++ symbols (e.g. `UI_Set_Attr_Movie_Size`); expected bytes are checked before writing; dry-run mode; refuse on mismatch | 1 |
| Code base | ~140 bash scripts, `systemctl set-environment` as state store | Small static C binaries (`nx7` runtime, msg-queue IPC, no fork per command) + a single config file | 0–1 |
| Delivery model | – | Rootfs wrapper on `p10` | **SD-boot extension** running from `/opt/usr/7hack` (`p14`) on official Samsung firmware `1.41` (zero firmware/rootfs flashing) | 1 |
| Security | – | Root telnet + anonymous FTP on EV+MOBILE; plaintext credentials | Services **off by default**; password; AP-only option; credentials in a 0600 file | 2 |
| UI | – | `mod_gui` 2-column buttons; NX1 menu on EV+OK; "[NX-KS]" overlay button; black-screen bugs | One EFL menu (touch + keys), live state, EVF-readable; NX1-native look; no overlay button needed | 1 |

## B. Features

| Feature | Stock 1.41 | NX-KS2 2.88 | 7Hack 2026 (improvement) | Wave | Type |
|---|---|---|---|---|---|
| **Video bitrate** | Fixed per quality (Pro 4K ≈ 80 Mbps) | 35–400 Mbps RAM patch; defaults Pro4K 160 / ProHD 180 / HQ 90; ceiling ~160–220 Mbps or "card too slow" | **Bitrate profiles validated against measured card speed** (benchmark at install), safe ceiling per card, per-mode presets, heat/battery warning | 1 | P |
| **Resolution "channel swap"** | – | Jump-table patch: DC↔UHD, →1080p, VGA→DC/UHD | Same, but symbol-verified; clear naming in the movie-size menu | 2 | P |
| **No rec limit** | 29:59 (DEV menu only) | prefman `0x306d`=1; "issues > 70 min files" | Toggle + **auto-split** at a safe size with continuous recording (wave 0 `log_watcher` idea); temperature watchdog | 1 | P |
| **Batch / stealth recording** | – | Loop record start/stop, black screen, LED off; 2 s gaps | Stealth mode + seamless batch via auto-split (shorter gaps) | 2 | P |
| **Camcorder mode** (half = pause, full = REC) | – | ✓ via `shutter_to_rec` | Part of **gimbal profile** (remap set) | 1 | P |
| **Focus pull A↔B** | – | EV+S1 toggles two positions, speed 1–255 | **Rack focus** with N stored points, ease-in/out curve, duration in seconds, silent speed from the lens noise table | 4 | P+N |
| **Focus stacking / bracketing** | – | Otto's `focus_stack` (near/far/steps) | `7h-ctl bracket-focus` + **in-camera low-res merge preview** (OM-style) | 1 / 3 | P+N |
| **Focus memory** | – | `focus_buttons` (tap/long-press) | Named focus presets incl. **∞ for astro**, recall on boot | 1 | P |
| **Refocus on boot / Hibernate** | – | Saves AF position, hybrid-sleep | Built into instant-on; per-lens memory | 1 | P |
| **Sleep / power** | Power save | EV+LEFT: LCD off, 720 s | Smart sleep with wake on any key; battery estimator | 2 | P |
| **Interval / time-lapse** | Interval Capture (no ramp) | Wake Lapse (RTC wake), Mod Lapse (Smooth EV), **Ramping** (quadratic, prefman Tv) | **Holy-grail time-lapse**: shot-count *or* duration, ETTR-guided ramp of Tv **and** ISO, deflicker metadata, RTC-wake scheduling, LCD-off | 1 | P+N |
| **Bulb timer** | – | (2025 fork only) | Bulb timer up to hours, with **live composite** option | 1 / 3 | N |
| **HDR** | AE bracket ±3 EV | 5 fixed shots (1/15…1/6000) | Extended bracketing (up to 9 × ±3 EV, centred on metered EV) + **in-camera merge** | 1 / 3 | P+N |
| **ZoomZoom** (zoom during exposure) | – | power-zoom lens only | Kept as a "creative" item; adds focus-pull-during-exposure | 3 | P |
| **Profiles** | C1/C2 custom modes | EV+UP/DOWN prefman snapshots; FullSave | **Recipes** (look + exposure bundles), named, shareable `.7hr`, 6 slots, phone editing | 1 | P+N |
| **Touchscreen toggle** | menu | EV+RIGHT | Remap table (any key → any action) | 1 | P |
| **Silent shutter** | – | NX500 only | Research: validate `ADJUSTSHUTTERTYPE` on NX1; fallback = 4K/120p frame grab | 5 | N |
| **No Lens Release** | – | prefman `0x3071`=1 | Same + **manual-lens profiles** (focal length / aperture in EXIF) | 1 | P+N |
| **Overlays** | Guide lines | PNG overlay, 3×3, 2.35:1 (unreachable on NX1) | Frame lines (2.39, 1.85, 9:16, 4:5), **anamorphic desqueeze**, safe areas, custom PNG | 1 | P+N |
| **Telnet / FTP** | – | Root, no auth | Off by default, authenticated, SFTP (dropbear) | 2 | P |
| **Remote control** | Samsung app (dead) | mewlips nx-remote-controller (web UI) | **7Hack Web Remote**: live view, settings, recipes, gallery, geotag, time sync | 2 | N |
| **Remote Save** | – | nx-netfs (separate install) | **Auto-upload** FTP/SFTP/WebDAV with queue and retry | 2 | P+N |
| **Custom button / checkbox** | – | `/sdcard/mod/cButton.sh` | User scripts folder + My Menu | 1 | P |
| **Real Bluetooth** | ✓ | broken by the hook | Untouched (7Hack doesn't hook BT) | 1 | fix |

## C. 2026 features with no NX-KS2 counterpart (from `03-market-analysis-2026.md`)
Live Composite, Live ND/GND, astro stack + dark frame, Starry-Sky AF, motion trigger, waveform/false color,
monitor LUT, stills LUT/film looks, ETTR, pre-capture ring buffer, time sync and geotag from the phone,
self-signed C2PA (research). These are scheduled in `ROADMAP.md`, waves 2–5.

## D. User wishes NX-KS2 never delivered → 7Hack position
| Wish | 7Hack |
|---|---|
| Fast start without Bluetooth (hibernation) | **Wave 1 core goal** |
| Silent shutter on NX1 | Wave 5 research |
| 2.5K / cropped 4K on NX1 | Investigate with symbol-guided analysis of `UI_Set_Attr_Movie_Size` (wave 2) |
| Save video resolution in custom modes | Part of Recipes (wave 1) |
| Touch-AF on LCD while using EVF | Investigate (`UI_Set_Select_Display_Evf_Lcd`) (wave 2) |
| Shot-count wake-lapse/ramping | Included (wave 1) |
| Lower sharpening/NR, custom gamma/LUT in video | Wave 4 research (ISP tables) |
