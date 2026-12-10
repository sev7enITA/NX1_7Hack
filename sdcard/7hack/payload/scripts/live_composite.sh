#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
. "$D/scripts/stack_common.sh"

N=${1:-4}
busy_guard "Live Composite" || exit 1
OUT=$(dcf_next "COMP")
FILES=$(latest_jpgs "$N")
[ -n "$FILES" ] || { msg "Need JPEGs in DCIM first" 4; exit 1; }
busy_watch_start "Live Composite" "Blending light trails..." || exit 1
msg "Blending light trails..." 2
if run_stack composite "$OUT" $FILES; then
  busy_watch_stop
  echo "live_composite_ok out=$OUT"
  msg "Saved 1017HACK/$(basename "$OUT") - Open 7Hack Browser!" 4
else
  busy_watch_stop
  msg "Live Composite failed" 4; exit 1
fi
