#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
. "$D/scripts/stack_common.sh"

ARG=${1:-lumix_blockbuster}
SD_ROOT=${SEVENH_SD:-$SD}
case "$ARG" in
  builtin:*|/*)
    LUT="$ARG"
    ;;
  *)
    BASE=${ARG%.cube}
    if [ -f "$SD_ROOT/7hack/luts/$BASE.cube" ]; then
      LUT="$SD_ROOT/7hack/luts/$BASE.cube"
    elif [ -f "$D/luts/$BASE.cube" ]; then
      LUT="$D/luts/$BASE.cube"
    else
      LUT="builtin:$BASE"
    fi
    ;;
esac

busy_guard "LUT $ARG" || exit 1
SRC=$(latest_jpgs 1)
[ -n "$SRC" ] || { msg "No JPEG found in DCIM" 4; exit 1; }
OUT=$(dcf_next "LUT_")
mkdir -p "$D/state"
echo "$ARG" > "$D/state/active_lut"
busy_watch_start "LUT $ARG" "Baking $(basename "$SRC")..." || exit 1
msg "Baking $ARG LUT on $(basename "$SRC")..." 2
if run_stack lut "$LUT" "$OUT" "$SRC"; then
  busy_watch_stop
  KB=$(busybox wc -c < "$OUT" 2>/dev/null | awk '{printf "%d", ($1+512)/1024}')
  echo "lut_develop_ok lut=$LUT in=$SRC out=$OUT kb=$KB"
  msg "LUT OK: 1017HACK/$(basename "$OUT") (${KB:-?}KB) - Open 7Hack Browser!" 5
else
  busy_watch_stop
  msg "LUT bake failed" 4; exit 1
fi
