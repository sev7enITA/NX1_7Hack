# 02 — Build guide

## 1. Prerequisites
- macOS/Linux with Docker (the build runs in `toolchain/Dockerfile`: Debian bookworm,
  `arm-linux-gnueabi-gcc`, armel, ARMv7-A, `-mfloat-abi=softfp -mfpu=neon`).
- Official firmware `nx1.bin` v1.41 placed in `firmware/` (not committed: Samsung copyright).
  Mirror: <https://nxfiles.nx.tc/> — verify the SHA-256 in `firmware/SHA256SUMS` once recorded.
- Samsung NX1 GPL/OSS source package (kernel + Tizen libs) from the same mirror, for headers.

## 2. Targets

| Command | What it does |
|---|---|
| `make test` | Synthetic tests for the firmware tool (no firmware needed) |
| `make fw-info` | Parse `firmware/nx1.bin`, print partitions, verify CRCs |
| `./toolchain/build.sh sysroot` | Extract `platform.img` → `build/sysroot` (camera glibc 2.13 + libs) |
| `./toolchain/build.sh all` | Cross-compile `src/mods/*.c` → `build/bin/` |
| `./toolchain/build.sh vendor` | Fetch GPLv3 helpers (keyscan, mod_gui, popups, focus_stack) at a pinned commit |
| `./toolchain/build.sh sdcard` | Assemble `build/NX1-7Hack-<ver>-sdcard.zip` |

> Binaries are **static by default** (~650 KB). Camera kernel is 3.5.0, so static glibc (≥ 3.2) is fine.
> `DYNAMIC=1` builds need `GLIBC_2.34` from Debian's crt and **fail** on the camera's glibc 2.13.
> This was verified by running them with the firmware's own `ld-2.13.so`.
>
> `make run-cam BIN=... ARGS=...` (inside the container) runs a binary with the camera's own
> glibc/libs from `build/sysroot` under qemu-user: a quick smoke test without the camera.

## 3. Install tiers (from safest to most invasive)

| Tier | How | Writes to camera flash? | Undo |
|---|---|---|---|
| **T0 – SD only** | unzip the sdcard zip to a FAT32/exFAT card; `info.tg` triggers `7hack/boot.sh` | No | remove card |
| **T1 – nx-on-wake** | one-time upstream master mod, then SD `/nx-on-wake/on-wake` | Yes, tiny hook | reflash stock fw |
| **T2 – hibernation image** | bake mods into the snapshot (upstream doc) | Yes | reflash stock fw |
| **T3 – SLP container research** | `slpfw.py info / verify / extract` (offline inspection of official `nx1.bin`) | Not flashed (research-only) | N/A |

7Hack ships strictly as a **T0 SD-boot extension** running on official Samsung firmware **1.41** (keeping its userland payload on `p14`, with zero firmware or rootfs modifications). T3 below documents offline SLP container inspection only.

## 4. SLP container inspection workflow (T3, offline research only)
```bash
python3 tools/slpfw.py info firmware/nx1.bin
python3 tools/slpfw.py verify firmware/nx1.bin
python3 tools/slpfw.py roundtrip firmware/nx1.bin      # verifies lossless SLP container parsing on 1.41
python3 tools/slpfw.py extract firmware/nx1.bin -o build/fw
```
On 1.41 the rootfs is partition 06 (lzop-compressed ext4): decompress with `lzop -d`, edit, recompress
with the same LZO1X-1 level. Partition 09 is a **hibernation snapshot**; see `docs/re-notes/firmware-1.41.md`
before expecting rootfs changes to take effect.
Keep the modified partition the **same size** whenever possible: partitions then keep stock
offsets and the bootloader sees a layout identical to Samsung's.

## 5. Developing a mod
- Use `src/common/nx7.h`: `nx7_st()` sends `st` commands directly to `di-camera-app`
  through SysV message queue `0x8828` (no fork; 10 args × 19 chars max).
- Prototype interactively over telnet (`connect` menu) before writing C.
- Each mod: one C file in `src/mods/` (→ binary) + a script/menu entry in `sdcard/7hack/scripts/`.
- Memory budget: assume < 8 MB RSS per daemon; Linux has ~115 MB total.
