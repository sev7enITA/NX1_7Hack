#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
SD_ROOT=${SEVENH_SD:-$SD}

mkdir -p "$SD_ROOT/7hack/logs"
DYN=${SEVENH_DYN_RUN:-}
OUT="$SD_ROOT/7hack/logs/lut3d-slot0.bin"
V=$($DYN "$D/bin/7h-lut3d" --version 2>&1 | tr '\n' ' ')
I=$($DYN "$D/bin/7h-lut3d" inspect builtin:chrome 2>&1)
echo "$V"
echo "$I"
if [ -c /dev/mem ] && [ -w "$SD_ROOT/7hack/logs" ]; then
  $DYN "$D/bin/7h-lut3d" hw-probe 0 "$OUT" 2>&1 || true
fi
msg "3D-LUT probe ok: see 7hack/logs" 4
