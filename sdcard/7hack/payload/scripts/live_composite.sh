#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
. "$D/scripts/stack_common.sh"

N=${1:-4}
busy_guard "Live Composite" || exit 1
OUT=$(dcf_next "COMP")
FILES=$(latest_jpgs "$N")
FRAMES=$(jpeg_count "$FILES")
[ "$FRAMES" -ge 2 ] || { msg "Need >=2 JPEGs in DCIM first" 4; exit 1; }
busy_watch_start "Live Composite" "Blending $FRAMES frames..." || exit 1
msg "Blending $FRAMES light-trail frames..." 2
if run_stack_frames "$FILES" composite "$OUT"; then
  busy_watch_stop
  echo "live_composite_ok frames=$FRAMES out=$OUT"
  msg "Saved 1017HACK/$(basename "$OUT") - Open 7Hack Browser!" 4
else
  busy_watch_stop
  msg "Live Composite failed" 4; exit 1
fi
