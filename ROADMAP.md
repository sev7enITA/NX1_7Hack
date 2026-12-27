# NX1 7Hack — Roadmap by waves

Each wave ships as an SD-card release (tier T0). `#n` = rank in `docs/03-market-analysis-2026.md`.
Each wave starts with the **RE tasks** that unblock it. Features stay "experimental" until they've been
tested on a real NX1 running fw 1.41.

## Wave 0: Foundations (v0.1, this commit)
- [x] Repo, GPLv3, credits, docs (state of the art, build, market analysis, safety)
- [x] `tools/slpfw.py`: SLP firmware info / verify / extract / repack / roundtrip, plus tests
- [x] Docker cross-toolchain (ARMv7-A armel → glibc 2.13); sysroot from `platform.img`
- [x] `nx7` runtime: native `st` IPC (msg queue 0x8828), focus, logging
- [x] SD loader (`info.tg` or nx-on-wake), firmware allow-list or safe mode, EV-double-click menu
- [x] `7h-ctl`: shoot N / interval, focus pos/move, focus bracketing
- [x] `slpfw.py roundtrip` on the real `nx1.bin` 1.41: byte-identical (CRC mode `noxor`)
- [x] Partition map, rootfs/opt/hibernation identified (`docs/re-notes/firmware-1.41.md`)
- [x] `version.info` format, glibc 2.13, kernel 3.5.0, shell tools checked against the real rootfs
- [x] Sysroot from the real rootfs + emulated camera userland (`make run-cam`)
- [x] Bundled static busybox (stock fw has no telnetd)
- [x] **On-camera:** `info.tg` boot path works (DFMS args < 20 chars), msg queue 0x8828 present,
      `/dev/event0-1` = keys, static 7h-ctl + busybox run (`docs/re-notes/nx1-live-1.41.md`)
- [x] On-camera: IPC write test (LED blink via 0x8828), `st` read parsing (focus pos 1215), single Cortex-A9 core
- [ ] NX-KS2 coexistence plan (installed on the reference body) + first interactive menu boot
- [x] **Touch access without any overlay** (v0.8.0, "option B"): `7h-keys` (static C, no EFL, no threads) reads the
      touchscreen `/dev/event2` read-only next to the keys: a swipe down from the top edge (y < 25, > 120 px, < 1 s) and a
      two-finger tap open the menu; +/- twice and +/- held + key too. Emulated with real MT-protocol-B event streams.
      On the camera: not yet seen
- [x] **Camera-dynamic toolchain** (v0.9.0): `make DYNAMIC=1 build/dyn/<name>` links our code against the camera's own
      glibc 2.13 and EFL 1.7.99 with our start code (`toolchain/crt0-dyn.S`; Debian's crt needs GLIBC_2.34), hard-float
      like upstream's tools. Proven under qemu with the camera's loader: `src/dyn/efl-probe.c` starts and runs `elm_init`
- [ ] **`7h-hud`** ("option A", Wave 1): one EFL daemon that merges key/gesture watching, a translucent auto-hiding
      pill and a pre-created menu window (auto-hide on half-shutter, native menus, EVF proximity, HDMI, HEVC recording).
      The linking works (above); still needed: the EFL 1.7.99 headers (not in the rootfs), the program, a run on the camera;
      `7h-keys` is written so its gesture code can move into it
- [x] **Bitrate** (v0.9.0, `scripts/bitrate.sh`): the five caps of `mm_util_movie_video_bit_rate()` in the stock
      `libmmutil_movie` of fw 1.41 rewritten in RAM, at the places and with the bytes NX-KS2 uses on this firmware
      (`poker`, upstream); every write verified against the stock instruction, address from `/proc/<pid>/maps`; menu Video,
      off by default. On the camera: not yet

## Wave 1: "Standalone 7Hack" (v1.0): installer, restore, NX-KS2 parity (rewritten)
Design: `docs/05-standalone-plan.md`. Feature mapping: `docs/06-nxks2-vs-7hack.md`.
Toolchain: glibc-2.13-compatible dynamic linking done (0.9.0, custom start code); the EFL 1.7.99 headers are still
needed for EFL-linked mods.
RE: map `prefman` IDs (Picture Wizard, WB shift, DR, NR, sharpening, drive, bracketing, movie size/quality
`0x330`/`0x338`, Tv `0x310`, rec limit `0x306d`, no-lens `0x3071`); symbol-locate bitrate and movie-size code in `di-camera-app`.
- [x] Installer **backup mode** (v0.2.0): stock-first pre-flight, mod detection, verified raw backup of
      p1/p2/p3/p5/p8 + eMMC boot0/boot1, /opt settings, prefman dump; emulated tests `tests/installer/run.sh` (19/19)
- [x] **Backup mode validated on the reference NX1** (v0.2.12, 2026-11-29): `result=OK`, 15/15 checksums,
      trigger disarmed, camera not modified. Field hardening on the way (0.2.1→0.2.12): RAM launch, USB guard
      (`usb_online` 1 and 2), cold-boot requirement, throttled reads, resume across boots, crash guard + attempt cap,
      `prefman` section 0 only (section 1 resets the camera). History: `docs/re-notes/nx1-live-1.41.md`
- [ ] Root cause of the self power-off under heavy I/O (watchdog suspected; heartbeat + kernel log in place)
- [x] **Install mode designed + implemented, emulated** (v0.3.0): `install-dryrun`, `install`, `uninstall`;
      hook = udev rule starting the own `7hack-wake` daemon (runs `/opt/usr/7hack/init` on every SD mount, kill switch `7hack-off`; a systemd unit cannot work: the camera restores a factory image where multi-user.target is already reached);
      NX-KS2 moved aside, stock `bluetoothd` restored only on a hash match; atomic writes in one short rw window;
      crash guard; 78/78 emulated tests. Design: `docs/08-install-mode.md`
- [x] **7Hack menu in the payload** (v0.4.0): double-click EV → main menu (Mods on/off, Photo, Video, Focus,
      Time-lapse, Look, Display, Connect, System, Status). Mod manager = `mod_gui` checkboxes (state in
      `scripts/auto`, re-applied at every cold boot). Working now: focus bracketing/stack/memory, intervalometer,
      display modes (`st app bb`), telnet, status, logs, help. Every 2026 roadmap feature is listed in its
      category with its wave ("W1"…"W5") and a description, never as a fake toggle
- [ ] On camera: read-only diag of the boot model (✅) → `install-dryrun` → `install` → `uninstall` → `install`
- **Installer** (info.tg path, verified): pre-flight → **body backup** (p1/p2/p3/p5/p8 + prefman + NX-KS2 tar) →
  NX-KS2/nx-on-wake cleanup → `/opt/usr/7hack` payload → single hook → re-snapshot (instant-on)
- **Uninstall 7Hack** (own files + hook only) and the **`RESTORE.md`** guide back to stock. 7Hack ships no Samsung firmware; version kept at 1.41 so the official file is always accepted
- **Symbol-verified patch engine** (replaces blind `poker` addresses)
- Parity, rewritten: bitrate profiles with card benchmark · no-rec-limit + auto-split · focus bracketing/memory ·
  refocus on boot · camcorder/gimbal remap · profiles → **Recipes** (#1) · touchscreen toggle/remap ·
  No Lens Release + manual-lens EXIF · overlays/frame lines + desqueeze (#12) · user scripts
- New quick wins: **holy-grail time-lapse** (shot-count or duration; Tv ramp via `pref 0x310` implemented in `7h-holygrail`, ISO ramp planned) and bulb timer (#5),
  extended bracketing (#18), My Menu (#19), film mode (#21), shutter-angle display, vertical flag

## Wave 2: "Connected" (M)
Parity, rewritten: resolution channel-swap (symbol-verified), stealth/batch recording, smart sleep,
secure telnet/SFTP (off by default) replacing NX-KS2 root telnet/anonymous FTP, Web Remote replacing nx-remote-controller.
RE: Wi-Fi station bring-up from a script (`doc/Start_WiFi_Scanning.md`), a lightweight HTTP server (busybox httpd or a C one), a capture-done event (`log_watcher`).
- #2 **7Hack Web Remote**: phone-browser UI for shutter, settings, recipes and a gallery, plus **live view** as MJPEG (needs the live-view buffer RE)
- #7 **Auto-upload**: FTP/SFTP/WebDAV after each shot (inotify on DCIM, queue, retry)
- #13 **Phone GPS geotag**: browser geolocation → camera → EXIF write in the background
- Tethering: PTP mode toggle from the menu

## Wave 3: "Computational stills" (M)
RE: fastest raw/JPEG access after a burst; NEON JPEG decode (libjpeg-turbo cross-compiled); free RAM budget in Linux (~115 MB).
- #3 **Live Composite / star trails** (lighten blend, progressive preview)
- #4 **Live ND** (mean of an N-frame burst, ND2–ND64 equivalent)
- #17 **Live GND** (bracket + gradient mask)
- #15 **Astro stack** (mean/median + dark frame, NR off: "star-eater" bypass)
- #14 **Starry Sky AF** (focus sweep + FWHM score on magnified LV)
- #8 **Motion trigger** (frame difference inside a zone of LV)
- #22 **Focus-stack merge** at reduced resolution (background job)

## Wave 4: "Video pro tools" (M/H)
RE (critical): **read access to the live-view YUV buffer** (`/dev/mem` maps in `di-camera-app`, DRM/TBM buffers) and an overlay layer that doesn't tear.
- #6 **Waveform / RGB parade / false color** overlay
- #10 **Monitor LUT** (17³ .cube, NEON) for Gamma DR
- #11 **Stills LUT develop / film-sim library**
- #9 **Rack focus A↔B** with speed curve (uses the lens noise/speed table to keep it silent)
- #16 **Auto ETTR** (v1.3.1: Live View 95% IRE headroom metering/advisory; automatic dial shift planned)
- Investigate: ISP gamma tables → custom log-like curve; H.265 NR level via prefman

## Wave 5: Research (H, no promises)
- #20 Pre-capture from a 4K / 1080p120 ring buffer
- #25 Tiny CNN (int8, NEON) subject detection feeding the AF point
- #23 Handheld multi-frame super-resolution (capture in camera, merge on desktop)
- #24 Self-signed C2PA manifests (`c2pa-rs` on ARMv7). Low trust; see the Nikon revocation case
- Offline SLP container & hibernation research notes (tier T3, research-only; 7Hack ships strictly as an SD-boot extension on official Samsung firmware 1.41)
- USB UVC webcam gadget (needs the kernel from Samsung's NX1 OSS release)

## Out of scope (hardware limits)
Pixel shift / IBIS, RAW or internal 10-bit video, open gate, dual base ISO, 32-bit float audio,
eye-control AF, real-time bird/insect AI AF.

## Removed from the menu in 0.7.0 (no placeholders): research items

Since 0.7.0 the camera menu only lists features that exist. These need research first (live-view buffer access,
drawing on the screen, RAW stacking or firmware patches); each comes back to the menu only when it works.

| Feature | What blocks it | Path (assessment) |
|---|---|---|
| Bitrate profiles validated against card speed | the five caps can be raised (0.9.0, `bitrate.sh`); the card benchmark and per-mode presets are not done | `st util wperf`, `prefman` 0x330/0x338 |
| Frame lines / desqueeze, waveform / false colour, monitor LUT | drawing over the live view needs an EFL program built against the camera's glibc 2.13 (toolchain, Wave 1) | `7h-hud` (assessment option A) |
| Live ND / GND, live composite, astro stack | need the RAW / live-view tap and on-camera stacking | 5.3: `st cap live setpath 2`, `get_display_screen()` |
| ETTR assist, starry-sky AF | need histogram / edge-count from the capture framework | 5.3: `GET_HISTOGRAM`, `GET_FRAME_EDGE_COUNT` |
| Pre-capture | ring buffer of frames before the shutter | research |
| Silent shutter | `APPPREF_E_SHUTTER` meaning on NX1 unclear | research |
| Wake-lapse (RTC) | `st rtc set alarm` semantics not verified; risk of a camera that does not wake | prove on the bench first |
| SFTP server, geotag | no SFTP server binary; no GPS source | dropbear (static) / phone app |
