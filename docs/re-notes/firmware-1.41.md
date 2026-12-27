# NX1 firmware 1.41: container and partition map

Verified 2026-11-29 on `NX1.bin` from `NX1_FW_v1.41.zip` (nxfiles.nx.tc mirror; checksums in
`firmware/SHA256SUMS`). Tool: `tools/slpfw.py`.

## SLP header
- Meta: magic `SLP\0`, version `1.41`, project `NX1`, date field `NX1GLU0APD1`, reserved `VER_PR1`.
- Layout **v2**: the `has_pcache` byte holds the partition count (10). Entries are 24 bytes
  `(len, crc, offset, flags, name[8])`, starting at 0x40. Partition data starts at offset 304.
- **Checksum = CRC-32 without the final XOR** (`~zlib.crc32`, mode `noxor`). All 10 partitions match.
- `slpfw.py roundtrip` → **byte-identical** rebuild (390,877,181 bytes).
- No signature block was found in the header. Unknown: whether the bootloader or the updater
  checks anything beyond these CRCs. This is only proven by flashing a donor body.

## Partitions
| # | Offset | Size | Header "flags" | Content (identified) | Probable role |
|---|---|---|---|---|---|
| 00 | 304 | 6.4 MB | ffffffff | uImage, Linux-3.5.0, ARM, uncompressed | main kernel |
| 01 | 6441080 | 54 KB | 7fffffff | ARM vector table; name `ECEC865` (also in version.info) | coprocessor/MICOM firmware |
| 02 | 6496609 | 3.2 MB | 65ffffff | uImage, Linux-3.5.0 | small kernel: recovery / update (`rImage`?) |
| 03 | 9745481 | 6.5 MB | 543fffff | uImage, Linux-3.5.0 | alternate kernel (hibernation resume?) |
| 04 | 16267617 | 128 KB | 4321ffff | table of little-endian u32s | parameter / index table (TBD) |
| 05 | 16398449 | 11.2 MB | 32100fff | ARM code (branch vector table) | RTOS / image-pipeline (DSP_NX1…) firmware |
| 06 | 28150193 | 282 MB (lzop) → 534 MB | 210000ff | **ext4 "rootfs"** | Tizen root filesystem |
| 07 | 323378920 | 5.6 MB (lzop -9) → 100 MB | 1000000f | **ext4 "opt"** | `/opt` (needs journal recovery) |
| 08 | 329228301 | 36 KB | ffffffff | mostly zeros | reserved / env |
| 09 | 329265165 | 59 MB (lzop) → 150 MB | 7fffffff | **Linux swap with `SWSUSP1` image** | **factory hibernation snapshot** |

The "flags" column is a shrinking nibble pattern. It looks like a target-partition or update-order mask, not a magic value.

## Key facts for 7Hack
- `/etc/version.info`: line 1 `1.41`, line 2 `NX1`, then `NX1GLU0APD1`, `DSP_NX1GLU0APD1_SR1`, `ECEC865`.
- glibc **2.13** (`/lib/ld-2.13.so`), kernel **3.5.0**. Static ARM binaries built for kernel ≥ 3.2 are OK.
- Present: `/usr/bin/st`, `dfmsd` (parses `info.tg`), `prefman`, `bluetoothd`, `bash`, `pgrep`, `killall`,
  `/usr/sbin/ip`, `zip`.
- **Absent: `telnetd`, `busybox`.** 7Hack bundles Debian `busybox-static:armel`.
- Upstream helper binaries (keyscan, mod_gui, focus_stack, popup_*, poker) resolve every library
  against this rootfs (checked with the camera's `ld-2.13.so --list` under qemu).
- **Hibernation:** the firmware ships a ready-made snapshot (part. 09). Modifying rootfs (part. 06) alone
  may never be seen by processes restored from that snapshot unless part. 09 is regenerated or invalidated (untested).
  For this reason, 7Hack leaves Samsung's official firmware and snapshot untouched and runs as an SD-boot extension from `/opt/usr/7hack` (`p14`).
