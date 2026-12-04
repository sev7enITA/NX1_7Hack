# 03 — Market analysis: distinctive firmware features, November 2026 vs Samsung NX1

Launch dates for 2025–2026 bodies were checked against web sources on 2026-11-29. Rumors are
labelled as rumors. Full source list at the bottom.

## 1. Reference bodies

| Brand | Bodies considered (status) |
|---|---|
| Sony | A1 II (fw 4.00, Oct 2025), A9 III, **A7 V** (Dec 2025, fw 2.00 May 2026), **A7R VI** (May 2026), FX2/FX3/FX30, ZV-E10 II |
| Canon | R1, R5 II (fw 1.3.0 adds false color, May 2026), **R6 III** (Nov 2025, 7K open gate), **R8 II** (Sep 2026), R50 V · *R7 II = rumor* |
| Nikon | Z9, Z8, Zf, Z6III, Z5II, **ZR** (RED partnership; fw 2.00 on 2026-11-23), **Z5IIC** (Sep 2026) · *Z9 II / Z7 III = rumor* |
| Fujifilm | X-H2S/X-H2, X-T5, GFX100RF, X half, **X-E5** (recipe dial), X-T30 III, GFX ETERNA 55 · *X-T6 teased for X Summit 2026-12-02, not announced* |
| Panasonic | G9II, S5II/S5IIX, GH7, S1RII, **S1II**, **L10** (May 2026), **SHX1** (Nov 2026, BRAW) |
| OM System | OM-1 II, **OM-3 / OM-3 ASTRO**, OM-5 II, **PEN** (Sep 2026) · *OM-1 III = rumor* |
| Others | Leica M11-P / SL3-S (C2PA in hardware), Ricoh GR IV, Sigma BF, Pixel 10 (C2PA in the camera app) |

## 2. NX1 baseline (2014, fw 1.41)

28 MP APS-C BSI · 205 PDAF points + face/eye detection · 15 fps mechanical · 4K/UHD 30p H.265 ·
1080p120 · zebra, peaking, Gamma DR, timecode · Wi-Fi + Bluetooth · native "Samsung Auto Shot".
**No IBIS, no AI accelerator, no internal 10-bit, no stacked sensor.**
> Correction from the on-camera diagnostics: Linux runs on a **Cortex-A9** (not A15) with ~27 MB of free RAM.
> Every "M" item involving pixel processing (stacking, LUTs, waveform) must be designed for
> downscaled data or streaming/tiled processing. Feasibility scores for #3, #4, #6, #10, #11 and #15 are
> optimistic until benchmarked on the camera.
With mods (NX-KS2 etc.): silent shutter, focus-stack *capture*, time-lapse, bitrate mods, no rec limit,
key remapping, telnet/SSH/FTP, PTP.

## 3. Gap analysis by category

Feasibility: **E** easy (script/prefman) · **M** medium (C userland + RE'd APIs) · **H** hard (ISP/encoder/kernel/heavy NEON) · **X** impossible (missing hardware). ✓ = already exists in community mods.

### Autofocus
| Competitor feature | Who | NX1 | Feas. |
|---|---|---|---|
| AI subject detection (animal/bird/vehicle, pose) | Sony, Canon, Nikon, Fuji, Panasonic, OM | face/eye only | **H** (tiny CNN on NEON, research) |
| Registered-person priority / Action Priority / eye-control AF | Sony A7 V, Canon R1 / R5 II | — | H / X |
| Focus breathing compensation | Sony, Canon, Nikon, Panasonic | — | H |
| Focus bracketing | all | ✓ | — |
| In-camera focus-stack merge | OM, Panasonic | — | M/H (slow, low-res) |
| Starry Sky AF | OM | — | **M** |
| Preset focus A↔B / focus transition | Sony, Panasonic | — | **M** |

### Computational photography
| Competitor feature | Who | Feas. |
|---|---|---|
| Pre-capture / Pro Capture | Sony, Canon, Nikon, Fuji, OM, Panasonic | M/H (4K/120p ring buffer, not full-res) |
| Live ND, Composite RAW | OM, Panasonic, Sony A7 V | **M** |
| Live GND | OM | **M** |
| Live Composite / Live Bulb | OM, Panasonic | **M** (Live Time = X) |
| Pixel-shift high-res (tripod) | Sony, Nikon, Fuji, Panasonic, OM | X (needs IBIS) |
| Handheld high-res | OM, Panasonic, Pixel | H (process on desktop) |
| HDR merge / extended bracketing | all | E/M |
| Astro stacking + dark frame | OM-3 ASTRO, Pixel | **M** (alignment H) |
| Motion-triggered auto capture | Nikon Z8/Z9/Z6III | **M** |
| AI upscaling / NR | Canon R5 II / R1 | H |

### Video
| Competitor feature | Who | Feas. |
|---|---|---|
| Log profiles | everyone (ZR fw 2.0: Log3G10 in H.265) | H (ISP gamma tables — investigate) |
| LUT view assist | Panasonic, Sony, Canon, Fuji, Nikon ZR | **M** |
| Real-time LUT baked into files | Panasonic | H video / M stills |
| RAW video, open gate, internal 10-bit, dual base ISO, 32-bit float audio | many | X |
| Waveform / vectorscope / false color | Panasonic, Fuji, Nikon, Canon R1 (2026), Sony | **M** |
| Anamorphic desqueeze, shutter-angle display, vertical-video flag | Sony, Panasonic, Canon R50 V | **E** |
| Proxy recording | Sony, Canon, Panasonic, Fuji | H (single encoder) |
| Auto-framing | Sony | H |
| Camera-to-cloud (Frame.io) | Fuji, Panasonic, Canon | **M** |
| Selectable H.265 NR levels | Nikon ZR fw 2.0 | M (prefman / ISP parameters) |

### Colour and looks
| Competitor feature | Who | Feas. |
|---|---|---|
| Film simulations | Fuji, Ricoh GR IV | M stills / H video |
| Recipe slots / profile dial | Fuji X-E5, OM-3 / PEN, Leica Looks | **E** |
| Imaging Recipes cloud, Flexible Color | Nikon | E/M |
| User LUTs for stills | Panasonic, Canon R6 III | **M** |
| Film-camera mode (no review, frame counter) | Fuji X half | **E** |

### Connectivity and workflow
| Competitor feature | Who | Feas. |
|---|---|---|
| C2PA content credentials | Leica (HW), Sony, Canon (2026), Pixel 10; Nikon revoked Sep 2025 | M technically, **low trust** (self-signed) |
| Auto FTP/SFTP/cloud upload | Sony, Canon, Nikon, Fuji | **M** (FTP server ✓) |
| USB UVC/UAC webcam | all | H (old Tizen kernel gadget); clean HDMI as alternative |
| Phone app remote + live view | all | **M** (browser web app served by the camera) |
| Phone GPS geotagging | all | **M** |
| Tethering | all | ✓ PTP partial |

### Usability and UI
| Competitor feature | Feas. |
|---|---|
| My Menu / quick menu | E/M (mod_gui) |
| Bulb timer, exposure ramping ("holy grail" time-lapse) | E / M |
| Auto ETTR | M |
| Star-eater fix (manual dark frame) | M |
| Pixel shift | X |

## 4. Top 25 by value × feasibility (1–5 each)

| # | Feature (inspired by) | V | F | Score | Wave |
|---|---|---|---|---|---|
| 1 | Recipe / look bundles, shareable (Fuji X-E5, Nikon Imaging Recipes, OM dial) | 5 | 5 | 25 | 1 |
| 2 | Wi-Fi web-app remote with live view (Sony M&C, Lumix Lab) | 5 | 4 | 20 | 2 |
| 3 | Live Composite / star trails (OM, Panasonic) | 4 | 5 | 20 | 3 |
| 4 | Live ND / Composite RAW (OM, Sony A7 V) | 4 | 5 | 20 | 3 |
| 5 | Exposure-ramping time-lapse + bulb timer (Nikon, Pentax) | 4 | 5 | 20 | 1 |
| 6 | Waveform / RGB parade / false color (Panasonic, Canon R1) | 5 | 4 | 20 | 4 |
| 7 | Background FTP / SFTP / Frame.io upload (Sony A7 V fw 2.0) | 4 | 4 | 16 | 2 |
| 8 | Motion-triggered auto capture (Nikon Z8/Z9) | 4 | 4 | 16 | 3 |
| 9 | Programmed rack focus A↔B (Panasonic, Sony) | 4 | 4 | 16 | 4 |
| 10 | Monitor LUT for Gamma DR (Panasonic, Nikon ZR fw 2.0) | 5 | 3 | 15 | 4 |
| 11 | Stills LUT develop / film simulations (Fuji, Panasonic) | 5 | 3 | 15 | 4 |
| 12 | Desqueeze, shutter angle, vertical flag (Sony, Panasonic, Canon R50 V) | 3 | 5 | 15 | 1 |
| 13 | Phone GPS geotagging (SnapBridge-style) | 3 | 5 | 15 | 2 |
| 14 | Starry Sky AF (OM) | 4 | 3 | 12 | 3 |
| 15 | Astro stacking + dark frame, star-eater bypass (OM-3 ASTRO) | 4 | 3 | 12 | 3 |
| 16 | Auto ETTR (Magic Lantern, Nikon highlight metering) | 4 | 3 | 12 | 4 |
| 17 | Live GND (OM) | 3 | 4 | 12 | 3 |
| 18 | Extended bracketing + HDR merge | 3 | 4 | 12 | 1 |
| 19 | My Menu / quick menu | 3 | 4 | 12 | 1 |
| 20 | Pre-capture from 4K / 120p ring buffer (Sony, Canon, OM) | 5 | 2 | 10 | 5 |
| 21 | Film-camera mode (Fuji X half) | 2 | 5 | 10 | 1 |
| 22 | In-camera focus-stack merge (OM) | 3 | 3 | 9 | 3 |
| 23 | Handheld multi-frame super-resolution (OM, Pixel) | 3 | 2 | 6 | 5 |
| 24 | Self-signed C2PA (Leica, Sony, Pixel 10) | 2 | 3 | 6 | 5 |
| 25 | Lightweight CNN subject detection for AF (Sony, Canon, Nikon) | 5 | 1 | 5 | 5 |

**Hardware ceiling (out of scope):** pixel shift / IBIS features, RAW or internal 10-bit video, open gate,
dual base ISO, 32-bit float audio, eye-control AF, full-resolution real-time pre-capture,
real-time bird/insect AI AF.

## Sources
- Sony A7 V: https://petapixel.com/2025/12/02/sony-a7-v-has-new-33mp-partially-stacked-sensor-and-faster-processor · fw 2.00: https://petapixel.com/2026/05/20/new-firmware-gives-sony-a7-v-a-major-filmmaking-upgrade/
- Sony A7R VI: https://petapixel.com/2026/05/13/sony-a7r-vi-has-a-stacked-66-8mp-sensor-and-captures-30-fps-bursts/
- Sony A1 II / A9 III fw 4.0: https://www.cined.com/sony-a1-ii-and-a9-iii-firmware-4-0-released-af-new-film-looks-and-workflow-tweaks/
- Sony C2PA: https://petapixel.com/2025/01/15/sony-seeks-image-authenticity-with-a1-a1-ii-and-a9-iii-firmware-updates · https://petapixel.com/2025/10/30/sony-is-the-first-camera-company-to-verify-authenticity-of-video-content
- Canon R6 III: https://www.usa.canon.com/newsroom/2025/20251106-consumer · R8 II: https://www.newsshooter.com/2026/09/15/canon-announces-eos-r8-mark-ii-adds-in-body-stabilization-keeps-24-2mp-sensor/
- Canon C2PA: https://www.canon-europe.com/press-centre/press-releases/2026/05/canon-introduces-c2pa-compliant-authenticity-imaging-system-for-news-organisations/
- Nikon ZR: https://www.nikon.com/company/news/2025/0910_imaging_01/ · fw 2.00: https://www.cined.com/nikon-zr-firmware-2-00-detailed-log3g10-in-h-265-selectable-high-iso-nr-and-3d-lut-over-hdmi/
- Nikon Z5IIC: https://www.nikon.com/company/news/2026/0924_01/ · Nikon C2PA revocation: https://www.digitalcameraworld.com/photography/photojournalism/nikon-revokes-all-c2pa-image-authenticity-certificates-after-major-vulnerability-exposed
- Fujifilm X-T6 status: https://phototrend.fr/en/2026/11/fujifilm-x-summit-paris-x-t6/ · https://camerajabber.com/photography-news/fujifilm-x-t6-delayed-again-as-19-november-launch-date-is-scrapped/
- Panasonic SHX1: https://news.panasonic.com/global/press/en261117-1 · L10: https://petapixel.com/2026/05/12/the-lumix-l10-is-a-new-fixed-lens-compact-in-the-spirit-of-the-lx100/ · GH7: https://www.cined.com/panasonic-lumix-gh7-announced-pdaf-internal-prores-raw-32-bit-float-audio-and-more/
- OM-3: https://www.dpreview.com/reviews/4468156269/3 · OM PEN: https://petapixel.com/2026/09/08/om-system-revives-and-reimagines-the-legendary-pen/
- Leica SL3-S C2PA: https://contentauthenticity.org/blog/content-credentials-arrives-in-the-leica-sl3-s-camera · Pixel 10: https://blog.google/security/pixel-android-trusted-images-c2pa-content-credentials/
- Ricoh GR IV: https://petapixel.com/2025/08/20/nearly-every-aspect-of-the-ricoh-gr-iv-compact-camera-is-new/ · Sigma BF fw: https://www.sigma-global.com/en/news/2026/02/19/012040/
