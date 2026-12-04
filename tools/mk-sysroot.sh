#!/bin/sh
# Build a cross-compilation sysroot from an extracted NX1 firmware (slpfw.py extract).
# On NX1 fw 1.41 the rootfs is partition 06: lzop-compressed ext4, volume "rootfs".
# The partition is found by content (ext4 volume name), never by index.
set -e
SRC=$1; DST=$2
ROOTFS=""
for f in "$SRC"/[0-9]*; do
  case "$f" in *.img) continue;; esac
  if file -b "$f" | grep -q "lzop compressed"; then
    out="${f%.bin}.img"; [ -f "$out" ] || lzop -dc "$f" > "$out"; f="$out"
  fi
  if file -b "$f" | grep -q 'ext4.*volume name "rootfs"'; then ROOTFS=$f; break; fi
done
[ -n "$ROOTFS" ] || { echo "rootfs (ext4 'rootfs') not found in $SRC"; exit 1; }
echo "rootfs: $ROOTFS"
mkdir -p "$DST/usr"
debugfs -R "rdump /lib $DST" "$ROOTFS" 2>/dev/null
debugfs -R "rdump /usr/lib $DST/usr" "$ROOTFS" 2>/dev/null
debugfs -R "rdump /usr/include $DST/usr" "$ROOTFS" 2>/dev/null || true
# debugfs keeps absolute symlinks; make them sysroot-relative so the linker resolves them
find "$DST" -type l | while read -r l; do
  t=$(readlink "$l"); case "$t" in /*) ln -sfn "$DST$t" "$l";; esac
done
echo "sysroot ready in $DST ($(du -sh "$DST" | cut -f1)); glibc: $(ls "$DST"/lib/libc-*.so)"
