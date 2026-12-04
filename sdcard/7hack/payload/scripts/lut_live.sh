#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
# lut_live.sh <name|off> - Real-time LUT preview on NX1 rear LCD (7h-hud scope lut:...).

ARG=${1:-lumix_blockbuster}
SD_ROOT=${SEVENH_SD:-$SD}
if [ "$ARG" = "off" ] || [ "$ARG" = "none" ]; then
  rm -f "$D/state/active_lut"
  exec "$D/scripts/hud.sh" scope none
fi

case "$ARG" in
  builtin:*|/*)
    RES="$ARG"
    ;;
  *)
    BASE=${ARG%.cube}
    if [ -f "$SD_ROOT/7hack/luts/$BASE.cube" ]; then
      RES="$SD_ROOT/7hack/luts/$BASE.cube"
    elif [ -f "$D/luts/$BASE.cube" ]; then
      RES="$D/luts/$BASE.cube"
    else
      RES="builtin:$BASE"
    fi
    ;;
esac

mkdir -p "$D/state"
echo "$ARG" > "$D/state/active_lut"
exec "$D/scripts/hud.sh" scope "lut:$RES"
