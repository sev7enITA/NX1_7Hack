# 10 · 2026 Cutting-Edge Features: Hardware Feasibility Study & Architecture (DRIMe V / fw 1.41)

**Target hardware**: Samsung NX1 (`NX1GLU0APD1`, fw `1.41`, kernel `Linux 3.5.0 #1456`, Tizen 2.2 userland with `glibc 2.13`, `Xorg :0 -ac`, `EFL 1.7.99`).  
**Compute budget**: `1x ARM Cortex-A9 @ 600 MHz` (NEON SIMD, **no Linux SMP**, `508 MB` total RAM, ~27 MB typical free + `zram0`), `4x ARM Cortex-A7` running `T-Kernel RTOS` (`rom.bin`), `1x ARM Cortex-M4` + `MICOM`.  
**Safety model**: *Zero-Rootfs-Write* (`MODE=start` on `/opt/usr/7hack`, partition `p14`), preserving `p10` read-only integrity and official `1.41 -> 1.41` restore compatibility.

---

## 1. Evidence-Backed Platform Capabilities Discovered in Firmware 1.41

1. **Direct Live-View Y/C Buffer Tap (`0x20830000`, verified in `libsystem-tools.so`)**:
   - Disassembly of `get_display_screen` (`libsystem-tools.so`, `0xa48..0xcc0`) proves the DP PPU register bank lives at physical address **`0x20830000` (`4096 B`)**:
     - `+0x400`: `mainctrl` (bit 8 `0x100` selects NV16 YUV422 vs NV12 YUV420 for primary; bit 9 `0x200` for secondary)
     - `+0x438`: `hpos` (bit-packed active width formula `720 - ((hpos & 0xffff) * 2)`)
     - `+0x43c`: `vpos` (bit-packed active height formula `480 - ((vpos & 0xffff) * 2)`)
     - `+0x428` / `+0x440` (primary/secondary) + `+0x1000`: physical Y plane DMA address
     - `+0x430` (`+0x1000`): physical C (interleaved UV) plane DMA address
   - Opening `/dev/mem` **`O_RDONLY | O_SYNC`** lets any root 7Hack tool sample live 720x480 YUV frames safely read-only in ~1–2 ms with zero injection into `di-camera-app`.
2. **Camera-Native Dynamic Linking (`glibc 2.13` + `crt0-dyn.S`)**:
   - All sysroot `.so` libraries carry ARM `EABI5` flags (`0x5000002`, no VFP hard/soft conflict) and `glibc <= 2.13` symbols.
   - Using our minimal `_start` assembly stub (`toolchain/crt0-dyn.S`), `make` compiles directly against the camera's own **`libelementary.so.1`**, **`libevas.so.1`**, **`libecore.so.1`**, **`libjpeg.so.8`** (libjpeg-turbo/SIMD), and **`libudd5.so`** (verified under QEMU with `/lib/ld-2.13.so`, zero `GLIBC >= 2.14` imports).
3. **Hardware 3D-LUT Engine (`libudd5.so` + `rom.bin`)**:
   - Disassembly of `d5_ep_3dlut_op_init`, `d5_ep_3dl_load_lut`, and `d5_ep_3dl_save_lut` (`libudd5.so`, `0x1929c..0x19560`) confirms two hardware 3D LUT slots (`0` and `1`), RGB/YUV formats (`0..1`), SRAM-backed physical DMA via `d5_ep_sma_virt_to_phys` (`ep_3dlut_reg_base`). Reading current SRAM tables via `d5_ep_3dl_save_lut` is read-only; *writing* requires confirming table stride/channel order (`uint16` vs `uint32` packing and color matrix interaction) on hardware first.
4. **USB 3.0 RNDIS Ethernet Gadget + `busybox httpd`**:
   - Kernel `uImage` builds `CONFIG_USB_G_SLP` (`rndis`, `acm`, `sdb`, `mtp`) alongside `drimex-xhci`. Wired USB RNDIS (`usb0`) gives high-bandwidth HTTP/MJPEG live-view without Wi-Fi latency or `deviced` Mass-Storage SD unmount.
5. **High-Level `st` IPC (`0x8828`) & `prefman` NVD Section 0**:
   - Direct SysV message queue IPC (`nx7_st`, < 1 ms latency) controls capture, focus motor (`cap iq af mv`), `AFMODE`, display routing (`st app disp`, `st app bb`), `cap lockinfo` metering, `rtc set time`, and `util wperf` SD benchmarking.
   - `prefman` section 0 safely controls 651 verified keys (including `0x210 Q_VIEW`, `0x310 Tv`, `0x330/0x338` movie size/quality, `0x604/0x608` NR, `0x306d` rec limit, `0x3071` no-lens, and Picture Wizard `0x3a0..`).

---

## 2. Complete 25-Feature + Hardware Ceiling Matrix (v1.0.0 "Cutting Edge 2026 Suite")

Status legend:
- **IMPLEMENTED (QEMU-Verified)**: Complete ARM binary/script built & tested end-to-end under QEMU (`glibc 2.13` / synthetic YUV & JPEG pixels); awaiting first real-camera field trial.
- **PROTOTYPE / SAFE HW PROBE**: Safe read-only diagnostic probe + CLI/ring infrastructure built; full activation gated on on-camera hardware capture/log verification.
- **HW CEILING (Out of Scope)**: Physically impossible on 2014 DRIMe V silicon via firmware.

| # | Feature (2026 Benchmark) | Feasibility | RAM / CPU Budget | Implementation in 7Hack v1.0.0 | What Needs On-Camera Validation |
|---|---|---|---|---|---|
| **1** | **Shareable Recipes / Looks (`.7hr`)** | **High (5/5)** | < 1 MB / Instant | **IMPLEMENTED**: `recipe_share.sh` + 4 portable `.7hr` presets (`ClassicChrome`, `GammaDR_Cine`, `PortraWarm`, `TriX_Mono`) mapping Picture Wizard RGB/Sat/Sharp/Contrast/Hue, Gamma DR, WB & movie size (`prefman`). | Confirm visual color/WB indices on NX1 1.41. |
| **2** | **Web Remote v2 PWA + Live View** | **High (4/5)** | ~4 MB / 5–10 fps | **IMPLEMENTED**: `7h-vision mjpeg/snap` (pure-C JPEG from `0x20830000`) + `www/index.html` PWA + `www/cgi-bin/7h` (`frame`, `ettr`, `shoot`, `rec`, `af`, `focus`, `recipe`, `time`, `gps`, `status`) + `usb_rndis.sh`. | Verify `0x20830000` live buffer addresses & RNDIS `usb0` bring-up under `fw 1.41`. |
| **3** | **Live Composite / Star Trails** | **High (4/5)** | ~8 MB streaming | **IMPLEMENTED**: `7h-stack composite` (`crt0-dyn.S` + `libjpeg.so.8`) computes per-pixel `max(R,G,B)` (Lighten) scanline-by-scanline across arbitrarily high-MP JPEGs in constant RAM + `live_composite.sh` burst trigger. | Benchmark burst-to-stack throughput on 28 MP JPEGs. |
| **4** | **Live ND (ND2–ND64burst average)** | **High (4/5)** | ~10 MB streaming | **IMPLEMENTED**: `7h-stack nd` accumulates 16-bit per-channel scanline sums across up to 64 JPEGs for shot-noise/motion-blur ND simulation + `live_nd.sh`. | Measure thermal & burst write timing on UHS-I SD. |
| **5** | **Holy-Grail Time-Lapse + Bulb** | **High (5/5)** | ~2 MB / < 1% | **IMPLEMENTED**: `7h-holygrail` reads live LV luma + `st cap lockinfo` with hysteresis deadband, ramps `Tv -> ISO` smoothly + logs CSV curve; `bulb.sh` already shipped. | Confirm `capdtm` set commands / `Tv` index step direction during live shoot. |
| **6** | **Waveform, RGB Parade, False Color, Zebra, Peaking** | **High (4/5)** | ~5 MB / 5–8 fps | **IMPLEMENTED**: `7h-vision` + `7h-hud` (Method A `crt0-dyn.S` + `evas_object_image` click-through ARGB8888 overlay) render IRE Waveform, RGB Parade, 12-band False Color, Zebra, and Sobel Focus Peaking. | Verify Xorg alpha compositing (`elm_win_alpha_set`) over Samsung live-view layer & FPS. |
| **7** | **Auto-Upload (FTP / Phone Web Pull)** | **High (4/5)** | ~2 MB / async | **IMPLEMENTED**: `upload.sh` (timestamp-tracked `ftpput` queue); **SFTP/Frame.io direct TLS upload** stays Wave 2 (`dropbear`/`curl` TLS bundle). | Field test Wi-Fi station + FTP throughput. |
| **8** | **Motion-Triggered Auto Capture** | **High (5/5)** | ~1.5 MB / < 5% | **IMPLEMENTED**: `7h-vision motion` uses ROI SAD + EMA background adaptation directly on LV luminance (`0x20830000`) with configurable threshold, ROI, and cooldown → `app nx capture single`. | Confirm trigger latency vs RTOS shutter lag. |
| **9** | **Programmed A↔B Rack Focus** | **High (4/5)** | < 1 MB / smooth | **IMPLEMENTED**: `rack.sh` (v0.7+) + calibrated step increments via `nx7_focus_move(step, speed)`; silent ease-in/out lens speed LUT stays Wave 4 per lens ID. | Verify backlash repeatability on NX 16-50mm S / 45mm. |
| **10** | **Monitor LUT for Gamma DR (View Assist)** | **High (4/5)** | ~3 MB / 5–10 fps | **IMPLEMENTED (SW + HW Probe)**: `7h-hud --mode lut` + `7h-vision scope-ppm lut` run integer trilinear `.cube` 17³/33³ transforms (5 built-in looks); `7h-lut3d` provides read-only `libudd5.so` SRAM probe (`d5_ep_3dl_save_lut`). | Capture SRAM LUT dump on real NX1 via `7h-lut3d --hw-probe` to unlock zero-CPU HW LUTs. |
| **11** | **Stills 3D-LUT / Film-Sim Develop** | **High (5/5)** | ~3 MB streaming | **IMPLEMENTED**: `7h-stack lut <.cube|builtin:chrome|cine|portra|tri-x|rec709>` applies trilinear `.cube` 3D LUTs scanline-by-scanline to 28 MP JPEGs with `libjpeg.so.8` (`EXIF/quant` friendly). | Color-calibrate `.7hr` + `.cube` pairs on NX1 JPEGs. |
| **12** | **Anamorphic Guides, Shutter Angle & Vertical Flag** | **High (5/5)** | ~1 MB / < 1% | **IMPLEMENTED**: `7h-hud --guide <239|185|916|11|thirds>` (click-through EFL frame lines) + `angle.sh` + `7h-exif vertical` (lossless JPEG APP1 Orientation=6 flag). | Verify HUD overlay redraw stability during half-shutter/menu transitions. |
| **13** | **Phone Time Sync & GPS Geotagging** | **High (5/5)** | < 1 MB / on-demand | **IMPLEMENTED**: Web Remote `?a=gps&lat=..&lon=..&alt=..` saves `state/gps.csv`; `7h-exif gps` losslessly injects standard EXIF GPS IFD into recent `DCIM` JPEGs without re-encoding pixels. | Verify EXIF tag acceptance in Lightroom/Apple Photos on real NX1 JPEGs. |
| **14** | **Starry Sky AF** | **Med-High (4/5)** | ~1.5 MB / on-demand | **IMPLEMENTED**: `7h-vision starry-af` sweeps focus in coarse then fine steps using `nx7_focus_move`, scoring center ROI sharpness + concentrated high-contrast star peaks, then returns to optimal position. | Tune settle delay & step size under night sky on 16mm/30mm/45mm lenses. |
| **15** | **Astro Stack + Dark Frame (Star-Eater Bypass)** | **Med-High (4/5)** | ~10 MB streaming | **IMPLEMENTED**: `7h-stack astro` subtracts master dark frame (clamped >= 0) per scanline, computes robust clipped mean rejecting hot pixels/satellites; pairs with `prefman HIGH_ISO_NR=0` / `LONG_TERM_NR=0`. | Verify JPEG/sRGB stacking vs future 14-bit SRW Demosaic pipeline. |
| **16** | **Auto-ETTR (Highlight Metering)** | **High (4/5)** | ~1 MB / instant | **IMPLEMENTED**: `7h-vision ettr` measures real 256-bin Y histogram P99.5, channel clipping (R/G/B/Y > 250), headroom EV to 95% IRE target, and `st cap lockinfo` readout. | Calibrate LV Y-to-RAW highlight headroom (~0.7–1.3 EV offset depending on Picture Wizard). |
| **17** | **Live GND (Graduated ND)** | **High (4/5)** | ~6 MB streaming | **IMPLEMENTED**: `7h-stack gnd <horizon%> <feather%> <out> <bright> <dark>` performs smooth cubic Hermite transition blending between bright foreground and dark sky exposures in streaming RAM. | Verify horizon line alignment visually with HUD guide. |
| **18** | **Extended Bracketing + HDR** | **High (5/5)** | ~6 MB | **IMPLEMENTED**: `hdr.sh` burst + `focus_bracket.sh` + `7h-stack nd/gnd` streaming merge. | Measure burst write cadence. |
| **19** | **Method A Translucent `7Hack` HUD (`7h-hud`)** | **High (5/5)** | ~2 MB / < 1% | **IMPLEMENTED**: `src/dyn/7h-hud.c` replaces/complements legacy `onscreen_key` with single-process translucent EFL pill (`crt0-dyn.S`), EVF guard (`monitor_is_lcd`), click-through canvas overlays & HUD/Menu toggle. | **Priority #1 field trial** on real `Xorg :0 -ac` & Enlightenment stack. |
| **20** | **Pre-Capture Ring Buffer** | **Low-Med (3/5)** | ~10 MB `/tmp` | **PROTOTYPE IMPLEMENTED**: `7h-precapture` maintains an N-slot ring of 720x480 JPEGs in `/tmp/7h-ring` and flushes to `DCIM/7H_PRECAP` on trigger; full-res 28 MP pre-capture needs T-Kernel `CAP_TYPE_PRE_CAPTURE` IPC hook in `rom.bin`. | Test LV grab rate & RTOS `CAP_TYPE_PRE_CAPTURE` symbols. |
| **21** | **Film-Camera Mode (No Review, 36-Shot Roll)** | **High (5/5)** | < 1 MB / 0% | **IMPLEMENTED**: `film_mode.sh` / `off_film_mode.sh` saves original `APPPREF_Q_VIEW (0x210)` to `prefs.orig`, disables playback review (`0`), optionally locks a Recipe, and tracks shots mod 36. | Verify `0x210 = 0` suppression of instant review in `di-camera-app`. |
| **22** | **In-Camera Focus-Stack Merge** | **Med (3/5)** | ~12 MB streaming | **IMPLEMENTED**: `7h-stack focus-merge` computes sliding 3x3 high-pass contrast energy per scanline strip across bracketed JPEGs, selecting/blending sharpest pixels per pixel without full-image buffers. | Validate alignment tolerance handheld vs tripod on macro bursts. |
| **23** | **Handheld Super-Resolution** | **Low (2/5)** | Exceeds 27 MB | **CAPTURE SUPPORTED, MERGE DESKTOP**: burst capture (`7h-ctl shoot` / continuous drive) supported; sub-pixel multiframe Drizzle alignment at 28 MP exceeds 508 MB Linux RAM budget → offload to desktop. | Desktop workflow only. |
| **24** | **C2PA Content Credentials** | **Low (2/5)** | High / Untrusted | **DEFERRED**: self-signed ARMv7 `c2pa-rs` yields untrusted manifests without a hardware-backed private key enclave. | Not recommended on 2014 silicon. |
| **25** | **AI Subject Detection / Tracking** | **Low-Med (3/5)** | ~18 MB / < 4 fps | **DEFERRED TO WAVE 5**: stock `libface.so` already provides hardware-tuned `Detect_Face_Eye` inside `di-camera-app`; running custom INT8 CNNs (e.g. YuNet on 720x480) is feasible only at ~2–4 fps on single Cortex-A9 without NPU and is kept out of v1.0.0 hot path. | Requires dedicated `libface` hook or `libcapture` `GET_LV_FD_WORK_ADDR` benchmark. |

### Explicitly Out of Scope — 2014 DRIMe V Hardware Ceiling
These capabilities cannot be added in software on the NX1 regardless of mod quality:
- **In-Body Image Stabilization (IBIS) & Sensor-Shift Pixel Shift** (no 5-axis piezo sensor actuator).
- **True Silent Full-Electronic Rolling Shutter** (`APPPREF_E_SHUTTER` maps to `eSHUTTER_OP_MODE_EFS` Electronic First Curtain only — physical rear curtain still closes).
- **Internal 10-bit 4:2:2 / ProRes RAW / 32-bit Float Audio / Open Gate 3:2 Video** (fixed 8-bit 4:2:0 HW HEVC/H.264 ASIC registers and ADC topology).
- **Sub-5ms Phase-Detect AI Bird/Insect Eye-AF** (205-point 2014 on-sensor PDAF + single 600 MHz Cortex-A9).

---

## 3. Verification Architecture (QEMU + Real Camera Syscall Safety)

- All new native binaries (`7h-vision`, `7h-holygrail`, `7h-exif`, `7h-precapture`, `7h-hud`, `7h-stack`, `7h-lut3d`) support deterministic offline emulation env vars (`SEVENH_LV_FILE`, `SEVENH_ST`, `SEVENH_PREFMAN`, `SEVENH_CAPTURE_CMD`) and run under `build/sysroot/lib/ld-2.13.so` + `qemu-arm` in Docker.
- Every dynamic binary must pass `arm-linux-gnueabi-readelf -V` verifying zero `GLIBC >= 2.14` symbol dependencies.
- Hardware registers (`/dev/mem` at `0x20830000`) are opened **exclusively `O_RDONLY | O_SYNC`**, and hardware 3D LUT SRAM probing (`7h-lut3d`) only performs read-only `d5_ep_3dl_save_lut` behind an explicit `--hw-probe` switch.
