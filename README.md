# Samsung NX1 · 7Hack

[![Firmware](https://img.shields.io/badge/Samsung%20NX1-fw%201.41-0ea5e9)](#quick-start-default-package-modestart)
[![License](https://img.shields.io/badge/License-GPLv3%20%2F%20AGPL--3.0-f59e0b)](#credits)

7Hack is an experimental SD-boot extension for Samsung NX1 running official firmware **1.41**. It provides an on-camera SD file browser, rear-LCD overlays, JPEG development with project LUTs, and several experimental capture and JPEG processing tools.

**Read before downloading or installing.** 7Hack is experimental and may cause camera or SD card damage, boot failure, or data loss. Installation, updates and use are at your own risk. The software is provided as is, without warranty, to the extent permitted by law. Read the [risk notice](sdcard/WARNINGS.txt), including the limitation of liability for Fabrizio Degni and contributors, and the [recovery instructions](RESTORE.md).

[Project site](https://fabriziodegni.com/NX1/) · [7Hack v1.5.4 GM downloads](https://github.com/sev7enITA/NX1_7Hack/releases/tag/v1.5.4) · [Full changelog](CHANGELOG.md)

**7Hack v1.5.4 GM** is the stable release for Samsung NX1 on official firmware **1.41**. The SD package includes the offline session review tool. A physical NX1 accepted and confirmed the signed OTA from 1.5.3 after the menu, physical shutter, playback and SD JPEG checks. [Session review guide](sdcard/REVIEW-SESSION.txt) · [GM test result](RELEASE-NOTES-v1.5.4.md) · [SD recovery guide](sdcard/RESTORE.txt)

## 1.6.2 field-test prerelease

For Samsung NX1 on official firmware 1.41. **Save Logs to SD** reports failed copies and records each result in `export-status.tsv`. The `power-b4.tsv` copy failure was reproduced and checked under ARM/QEMU. Physical verification of this build is pending.

[Full English SD ZIP and checksum](https://github.com/sev7enITA/NX1_7Hack/releases/tag/v1.6.2) · [Release notes](RELEASE-NOTES-v1.6.2.md) · [Italian field-test video checklist](docs/1.6.2-AGENDA-VIDEO-IT.md)

## Experimental 1.6.0 Beta 2

**English SD package refresh.** The version remains 1.6.0-beta.2. The same download now contains English guides, Web Studio, capture messages and the offline session report. Use the updated [SHA-256 list](https://github.com/sev7enITA/NX1_7Hack/releases/download/v1.6.0-beta.2/SHA256SUMS-1.6.0-beta.2.txt). The 28 packaged programs in `7hack/bin` are unchanged.

[Quick guide](sdcard/7hack/USER-GUIDE.txt) · [Test on the NX1](sdcard/TEST-NX1.txt) · [Restore settings](sdcard/RESTORE.txt) · [SSH and Web Studio](sdcard/SSH-NX1.txt) · [Session review](sdcard/REVIEW-SESSION.txt)

[Explore the touch menu](https://fabriziodegni.com/NX1/menu-beta2.html) · [SD package, all 228 renders and checksums](https://github.com/sev7enITA/NX1_7Hack/releases/tag/v1.6.0-beta.2) · [Release notes](RELEASE-NOTES-v1.6.0-beta.2.md) · [Lab setup](docs/BETA-2-LAB.md)

This experimental SD build targets NX1 firmware 1.41. It adds a touch menu, Mods, Video, JPEG result feedback and two Camera Status pages. All 98 entries were exercised in ARM emulation with simulated inputs. Shutdown, AF light, display, touch and JPEG results still require physical testing. Use a spare SD, read the [test procedure](sdcard/TEST-NX1.txt) and keep [recovery instructions](RESTORE.md) handy.

[![Beta 2 menu preview with simulated status readings](website/assets/beta2-menu.png)](https://fabriziodegni.com/NX1/menu-beta2.html)

### Previous releases

**7Hack 1.6.0 Beta 1** is available as a public SD-card prerelease for Samsung NX1 firmware 1.41. It adds panorama guides and export, single-shot confirmation, automatic Web Studio gallery refresh and SD diagnostics. Physical validation of this beta is pending. [Download Beta 1](https://github.com/sev7enITA/NX1_7Hack/releases/tag/v1.6.0-beta.1) · [Test and recovery guide](docs/BETA-1.6.0-IT.md) · [Research notes](docs/RICERCA-1.6.0-IT.md)

A private NX1 reported 1.5.3 confirmed. The remote shutter and JPEG path fixes have an ARM emulation test. Physical SD capture with the revised shutter remains to be verified. In an earlier camera test, the live LUT overlay produced no visible change on the rear LCD. The supported test workflow uses a captured JPEG for comparison and export. See the [changelog](CHANGELOG.md) and [project wiki](https://github.com/sev7enITA/NX1_7Hack/wiki).

The 1.5.3 code includes a signed RSA-3072 OTA bootstrap for the 7Hack user-partition payload (`/opt/usr/7hack` on `p14`), native NX1 `/sbin/reboot` support, and Dropbear `ssh-ed25519` private Wi-Fi SSH (`:2222`) tunneling to loopback Web Studio (`127.0.0.1:8080`). See the [OTA setup and recovery guide](docs/OTA-NX1.md).

## Verification status

| Workflow | Available evidence |
|---|---|
| SD browser and basic hardware probes | Project-reported trial on an NX1 running 7Hack v1.4.1 |
| Live-view feed, LCD overlay and JPEG processing | Project-reported trials in v1.3.4. One four-JPEG merge produced 9072×5108 pixels and one LUT export produced 6480×3648 pixels |
| v1.5.1 menu, display and jobs | Historical project suite reports 221 checks in Docker/QEMU, including synthetic input and simulated camera commands. Physical checks of this build remain pending |
| GitHub Actions | Five firmware-container tests, syntax checks and static guards |

The JPEG merge aligns, blends and optionally upscales existing JPEGs. Output dimensions depend on the input. The mechanism does not move the sensor. Contrast AF uses fixed focus regions, ETTR gives a manual suggestion, and the live-view buffer is saved on request. The Web Studio prototype polls JPEG previews and its click sends general autofocus without positional targeting. In this camera-test build, SSH is included in the standard package. Web Studio uses an SSH tunnel, and manual Telnet is available for an isolated test network. See the [remote access guide](sdcard/SSH-NX1.txt).

## Quick start (default package, `MODE=start`)

1. Use a spare, backed-up SD card and a charged NX1 battery. Confirm firmware **1.41** in the Samsung menu and disconnect the USB cable from the camera.
2. Extract the experimental ZIP to the root of the SD card. The root should include `info.tg`, `nx_cs.adj`, `7h.sh` and `7hack/`.
3. With the camera switched off, remove the battery for five seconds, reinsert it and switch on. Observe the startup messages.
4. To open the menu, swipe down from the top of the rear LCD or hold `+/-` and press `OK`. Logs are available under `7hack/logs/` on the SD card.
5. To disable autostart, power off and remove the SD card before the next cold boot, or add an empty `7hack-off` to the SD root. See [recovery notes](RESTORE.md) for what persists. The v1.5.1 Stop Active Job path can terminate a long operation before its normal camera-state cleanup. Use Bulb and bracket views only in controlled testing.

The default mode keeps its payload in `/opt/usr/7hack` on p14. The other modes `backup` and `diag` are read-only body utilities. The rootfs-writing install/uninstall modes are disabled on camera. Compatibility with existing mods and their key bindings should be checked separately.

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
| `docs/04-safety-and-recovery.md` | Safety rules, SD-only policy, and recovery paths on official Samsung firmware 1.41 |
| `docs/05-standalone-plan.md` | Standalone SD-boot extension architecture: body backup, p14 isolation, and stock restore |
| `RESTORE.md` | How to go back to the stock Samsung firmware (instructions only; no Samsung files shipped) |
| `docs/06-nxks2-vs-7hack.md` | Stock vs NX-KS2 vs 7Hack 2026 matrix |
| `docs/07-team-questions.md` | Open questions for partner teams |
| `docs/re-notes/` | Verified reverse-engineering facts (firmware, updater, live camera) |
| `CREDITS.md` | Study base and credits (independent release) |
| `ROADMAP.md` | Feature waves |
| `tools/slpfw.py` | SLP firmware tool: info / verify / extract / repack / roundtrip |
| `toolchain/` | Docker cross-compiler (ARMv7-A armel, glibc 2.13 target) |
| `src/common/` | `nx7` runtime: native `st` IPC, focus, logging |
| `src/dyn/`, `toolchain/crt0-dyn.S` | "Camera-dynamic" `softfp` builds (`make all` / `make dyn`): `7h-menu`, `7h-hud`, `7h-popup`, `7h-button`, `7h-stack`, `7h-lut3d`, `7h-viewer` linked against the camera's own glibc 2.13, EFL 1.7.99, libjpeg8, and libudd5 |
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
