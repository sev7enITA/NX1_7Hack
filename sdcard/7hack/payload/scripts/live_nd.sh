#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
. "$D/scripts/stack_common.sh"

N=${1:-4}
busy_guard "Live ND" || exit 1
OUT=$(dcf_next "LVND")
FILES=$(latest_jpgs "$N")
FRAMES=$(jpeg_count "$FILES")
[ "$FRAMES" -ge 2 ] || { msg "Need >=2 JPEGs in DCIM first" 4; exit 1; }
busy_watch_start "Live ND" "Averaging $FRAMES frames..." || exit 1
msg "Averaging $FRAMES frames (Live ND)..." 2
if run_stack_frames "$FILES" nd "$OUT"; then
  busy_watch_stop
  echo "live_nd_ok frames=$FRAMES out=$OUT"
  msg "Saved 1017HACK/$(basename "$OUT") - Open 7Hack Browser!" 4
else
  busy_watch_stop
  msg "Live ND failed" 4; exit 1
fi
