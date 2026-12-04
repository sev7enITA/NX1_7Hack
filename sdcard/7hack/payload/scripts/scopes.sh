#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
SD_ROOT=${SEVENH_SD:-$SD}
# scopes.sh <waveform|parade|falsecolor|zebra|peaking|histogram|lut:chrome|none|snap [mode]>

case "${1:-waveform}" in
  none)
    exec "$D/scripts/hud.sh" scope none
    ;;
  snap)
    M=${2:-waveform}
    mkdir -p "$SD_ROOT/7hack/logs"
    OUT="$SD_ROOT/7hack/logs/scope_${M}.ppm"
    "$D/bin/7h-vision" scope-ppm "$M" "$OUT"
    msg "Saved $OUT" 3
    ;;
  *)
    exec "$D/scripts/hud.sh" scope "$1"
    ;;
esac
