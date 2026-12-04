# Samsung NX1 · 7Hack v1.3.4 Release Notes

**Live NX1 Hardware Verified (`192.168.188.52`, fw 1.41) · 215/215 QEMU Tests Passing**

- **Package**: `NX1-7Hack-1.3.4-sdcard.zip`
- **SHA-256**: `ee8c063f8de506565609d75383af14caa039d59adaf3eda7dbca7161a4033814`
- **Repository**: https://github.com/sev7enITA/NX1_7Hack

---

## Highlights (`v1.3.2 → v1.3.4`)

1. **Verified End-to-End on Physical Samsung NX1 (fw 1.41)**:
   - Discovered physical DRIMe V PPU Live-View address at **`0xFB2E4AE0`** (`c=0xFB335B70`, `720×404` NV12). Extended DDR range to `[0x40000000, 0xFFF00000)` using unsigned `syscall(SYS_mmap2, ...)` page offsets (`nx7_lv.c`).
   - Replaced missing `busybox nice` applet with `/usr/bin/nice -n 10` in `stack_common.sh`, unblocking Super-Resolution, LUT Develop, Auto-LUT, Focus Merge, Astro, Live ND/GND/Composite, and JPEG Recompress.
   - Live outputs confirmed on camera: `selftest.sh` **5/5 PASS**, `7h-vision hist`, `7h-hud` Waveform & Live LUT, **`DCIM/1017HACK/SR560001.JPG` (`9072×5108`, `11.6 MB`)**, **`DCIM/1017HACK/LUT_0001.JPG` (`6480×3648`, `6.1 MB`)**, Web Remote `HTTP 200 OK`.
2. **Real EFL Overlay Parity (`ELM_WIN_NOTIFICATION=11` + Alpha)**:
   - Verified directly against `vendor/bin/onscreen_key`, `libelementary.so.1`, and `libgui.so`: restores transparent `elm_win_alpha_set(1)` + `elm_win_borderless_set(1)` with `ELM_WIN_NOTIFICATION=11` and no `elm_win_layer_set`.
3. **Zero-Keyboard Engineering Access & Persistent SD Trace**:
   - Auto-detects NX1 Wi-Fi interface `mlan0` (`net_ip()`).
   - Default service credentials **`sev7en@lab`** for Telnet (`:23`) and **`7hack` / `sev7en@lab`** for Web Remote (`:8080`), overridable via SD `7hack/telnet_pass.txt` and `7hack/webremote_pass.txt`.
   - Every menu action traces timestamp, runtime, exit code, and output to `SD/7hack/logs/trace.log`; added `tools/cam-test.py` for live testing from macOS/Linux.
4. **Robust Multi-Shot Capture**:
   - Fixed `awk 'NR==FNR'` bug on empty SD cards (`FILENAME==ARGV[1]`), added `s1`/`s2` shutter fallback, and immediate `RAW-only (.SRW)` detection.

## Install / Upgrade
1. Extract `NX1-7Hack-1.3.4-sdcard.zip` cleanly to the root of your SD card (e.g., `tools/copy-to-sd.sh NX1-7Hack-1.3.4-sdcard.zip /Volumes/<card>`).
2. Remove battery for 5 s, reinsert, and power on (cold boot upgrades `/opt/usr/7hack` automatically).
3. Verify on LCD with **`System > Hardware Self-Test`** (`7hack-logs/selftest.txt`).
