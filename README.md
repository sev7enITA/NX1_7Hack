# Samsung NX1 · 7Hack (`v1.3.4`)

[![Firmware](https://img.shields.io/badge/Samsung%20NX1-fw%201.41-0ea5e9)](#quick-start-default-package-modestart)
[![Verification](https://img.shields.io/badge/Tests-215%2F215%20QEMU%20%2B%20Live%20NX1-10b981)](#live-hardware-verification-v134)
[![License](https://img.shields.io/badge/License-GPLv3%20%2F%20AGPL--3.0-f59e0b)](#credits)

**Bringing the 2014 Samsung NX1 flagship (DRIMe V / Tizen Linux) safely to a 2026 feature set — zero rootfs writes on `p10`, verified live on real NX1 hardware.**

Repository: **https://github.com/sev7enITA/NX1_7Hack** · Full Changelog: [`CHANGELOG.md`](CHANGELOG.md) · Release Notes: [`RELEASE-NOTES-v1.3.4.md`](RELEASE-NOTES-v1.3.4.md) · Italian User Guide: [`docs/GUIDA-UTENTE-IT.md`](docs/GUIDA-UTENTE-IT.md)

7Hack is a standalone, community firmware-extension project for the Samsung NX1 (`NX1GLU0APD1` / fw `1.41`). It builds on a decade of NX modding (`nx500_nx1_modding`, `samsung-nx-hacks`, `nx-patch`, `nx-on-wake`, `NX-KS2`) and adds native `softfp` EFL overlays, computational multi-frame stacking, 14 real-time 3D LUTs, non-destructive EXIF geotagging, and live Wi-Fi diagnostics.

> ⚠️ **Experimental. Use at your own risk.** Read [`docs/04-safety-and-recovery.md`](docs/04-safety-and-recovery.md) first.
> The default package copies 7Hack exclusively into the camera's **user data partition** (`/opt/usr/7hack` on `p14`) and starts it from the SD card on every cold boot. It **never** writes the rootfs (`p10`), the kernel, `boot0`, or Samsung's firmware files.

---

## Live Hardware Verification (`v1.3.4`)

Validated directly over live Wi-Fi (`mlan0` @ `192.168.188.52`) on a physical **Samsung NX1 (fw 1.41)** in addition to **215/215** cross-compiled QEMU checks (`5` SLP firmware + `143` installer + `67` cutting-edge):

| Subsystem | Verification Result | Notes |
|---|---|---|
| Hardware Self-Test (`selftest.sh`) | **PASS (5/5)** | `MONITOROUT=LCD`, `LV_TAP_0x20830000`, `AF_POS=1540`, `7h-hud elm_init=1`, `7h-stack ok` |
| Live-View PPU Tap (`7h-vision hist`) | **PASS (`rc=0`)** | Real PPU buffer at `0xFB2E4AE0` (`720x404` NV12) via unsigned `SYS_mmap2` |
| Live HUD (`scopes.sh waveform`, `lut_live.sh`) | **PASS (`rc=0`)** | `ELM_WIN_NOTIFICATION=11` + `libgui.so`-matched `alpha`/`borderless` (zero `layer_set`) |
| Super-Resolution (`superres.sh merge 1.4 4`) | **PASS (`rc=0`)** | 4× real 28 MP frames fused into `DCIM/1017HACK/SR560001.JPG` (`9072x5108`, `11.6 MB`) |
| 3D LUT Develop (`lut_develop.sh`) | **PASS (`rc=0`)** | `fuji_classic_neg.cube` baked onto `6480x3648` JPEG (`DCIM/1017HACK/LUT_0001.JPG`, `6.1 MB`) |
| Wi-Fi Telnet & Web Remote (`:23`, `:8080`) | **PASS (`HTTP 200`)** | Auto-detects `mlan0`; default engineering password `sev7en@lab` (override on SD) |

---

## Quick start (default package, `MODE=start`)
1. Camera on official firmware **1.41**. Battery charged, USB cable **unplugged from the camera**.
2. Unpack `NX1-7Hack-1.3.4-sdcard.zip` cleanly to the SD card root:
   ```bash
   tools/copy-to-sd.sh build/NX1-7Hack-1.3.4-sdcard.zip /Volumes/<card>
   ```
   The card root must show `info.tg`, `nx_cs.adj`, `7h.sh`, `7hack/` and `nx-on-wake/`.
3. **Cold boot**: switch off, remove the battery for 5 s, reinsert, and switch on. A normal off/on only resumes SWSUSP1 hibernation and does not execute the SD trigger.
4. On boot you will briefly see green factory OSD text (`7Hack 1.3.4: SD trigger OK...`), then the 4-second *7Hack 1.3.4 active* popup. Every action executed from the Sony-style 3-column menu (`7h-menu`) is logged persistently to `SD/7hack/logs/trace.log` (and errors to `SD/7hack/logs/actions.log`).
5. **Open the 7Hack menu**: swipe down from the top edge of the LCD, tap with two fingers, press **`+/-` twice**, or hold **`+/-` + `OK`**. Exit with **MENU** or half-press shutter. Press **`DEL` / `FN` / `AEL`** (or tap **`? GUIDE`**) on any of the 187 items for built-in usage help.
6. **Wi-Fi Engineering Access (`v1.3.4`)**:
   - **Telnet (`:23`)**: `CONN > Telnet Shell > Telnet Now + IP` — default password **`sev7en@lab`** (override by placing a 6+ char line in `SD/7hack/telnet_pass.txt`). Run live tests from macOS/Linux via `python3 tools/cam-test.py --scan 192.168.188 --diag`.
   - **Web Remote (`:8080`)**: default credentials **`7hack`** / **`sev7en@lab`** (override via `SD/7hack/webremote_pass.txt` or menu).
7. **Disable / Uninstall**: create an empty file `7hack-off` in the SD root (kill switch), or remove the SD card cleanly (`MODE=uninstall` is disabled on-camera for rootfs safety; see `RESTORE.md`).

Note on coexistence (`docs/re-notes/nx1-live-1.41.md`): If `NX-KS2` is installed, its `[NX-KS]` button remains functional while key combos are handled by `7h-keys`. Video bitrate overrides (160 / 180 / 90 Mbps) apply purely in RAM until cold boot.

The other SD modes (`7hack/MODE`): `backup` (read-only body backup with `15/15` SHA-256 verification), `diag` (read-only diagnostics), or `install`/`uninstall` (emulated CI only; disabled on-camera, see `docs/08-install-mode.md`).

## Old flow (backup package, `MODE=backup`)
1. Camera on official firmware **1.41**.
2. Unzip `NX1-7Hack-<ver>-sdcard.zip` to the root of the SD card.
   **Unplug the USB cable from the camera** (unplugging it only from the computer is not enough: the camera
   still detects the cable) before powering on: with USB connected the camera hands the SD card to the
   computer ~39 s after boot and terminates every program using it (the installer refuses to run then).
3. **Cold boot**: switch off, take the battery out for 5 s, put it back, switch on. A normal off/on only
   resumes the camera and does not start 7Hack. Settings you change are saved only by a normal switch-off,
   so change them *before* switching off.
4. Backup installer: wait for the "7Hack backup DONE" popup (~1–3 min). **If the camera switches itself off,
   cold-boot it again**: each start continues the backup where it stopped. A step that ever brings the camera
   down is skipped and reported, and after 6 attempts the installer disarms itself.
5. The Samsung *Device information* screen still shows firmware 1.41: 7Hack runs next to the stock firmware and keeps its version on purpose (so the official file can always restore it). 7Hack's own version is in the menu: System > Status.
6. To disable: remove the card or delete `/7hack`, `info.tg`, `nx_cs.adj`.

## Repository layout
| Path | Content |
|---|---|
| `docs/01-state-of-the-art.md` | What the NX1 community already achieved and how |
| `docs/02-build-guide.md` | Toolchain, sysroot, build targets, install tiers |
| `docs/03-market-analysis-2026.md` | Competitor features (Nov 2026) vs NX1 |
| `docs/04-safety-and-recovery.md` | Rules, recovery paths, gates for custom `nx1.bin` |
| `docs/05-standalone-plan.md` | Standalone release: installer, body backup, uninstall, 7Hack `nx1.bin` |
| `RESTORE.md` | How to go back to the stock Samsung firmware (instructions only; no Samsung files shipped) |
| `docs/06-nxks2-vs-7hack.md` | Stock vs NX-KS2 vs 7Hack 2026 matrix |
| `docs/07-team-questions.md` | Open questions for partner teams |
| `docs/re-notes/` | Verified reverse-engineering facts (firmware, updater, live camera) |
| `CREDITS.md` | Study base and credits (independent release) |
| `ROADMAP.md` | Feature waves |
| `tools/slpfw.py` | SLP firmware tool: info / verify / extract / repack / roundtrip |
| `toolchain/` | Docker cross-compiler (ARMv7-A armel, glibc 2.13 target) |
| `src/common/` | `nx7` runtime: native `st` IPC, focus, logging |
| `src/dyn/`, `toolchain/crt0-dyn.S` | "Camera-dynamic" `softfp` builds (`make all` / `make dyn`): `7h-menu`, `7h-hud`, `7h-popup`, `7h-button`, `7h-stack`, `7h-lut3d` linked against the camera's own glibc 2.13, EFL 1.7.99, libjpeg8, and libudd5 |
| `src/mods/` | Native mods (one C file per binary) |
| `sdcard/` | SD payload: loader, menus, scripts |

## Build
```bash
make test                       # firmware-tool tests
./toolchain/build.sh sysroot    # needs firmware/nx1.bin
./toolchain/build.sh vendor all sdcard
```

## Credits
Otto Kiksmaler, Vasile Dumitrescu (nx-patch, nx-on-wake), KinoSeed (NX-KS2), Georg Lukas
(samsung-nx-hacks, SLP format), WApaperplane (boot0 anatomy), REVPKD, and the DPReview / EOSHD
NX communities. 7Hack's own code: GPLv3. Bundled helpers from nx500_nx1_modding: AGPL-3.0, with source
(`LICENSES/THIRD-PARTY.md`).
