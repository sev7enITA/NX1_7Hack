#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
. "$D/scripts/stack_common.sh"

HORIZ=${1:-45}
FEATH=${2:-20}
busy_guard "Live GND" || exit 1
OUT=$(dcf_next "LGND")
set -- $(latest_jpgs 2)
[ $# = 2 ] || { msg "Need 2 bracket JPEGs (bright + dark)" 4; exit 1; }
busy_watch_start "Live GND" "Blending (${HORIZ}%)..." || exit 1
msg "Blending GND (${HORIZ}%)..." 2
if run_stack gnd "$HORIZ" "$FEATH" "$OUT" "$1" "$2"; then
  busy_watch_stop
  echo "live_gnd_ok out=$OUT"
  msg "Saved 1017HACK/$(basename "$OUT") - Open 7Hack Browser!" 4
else
  busy_watch_stop
  msg "Live GND failed" 4; exit 1
fi
