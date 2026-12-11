#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
. "$D/scripts/stack_common.sh"

N=${1:-4}
busy_guard "Live ND" || exit 1
OUT=$(dcf_next "LVND")
FILES=$(latest_jpgs "$N")
set -- $FILES
[ $# -ge 2 ] || { msg "Need >=2 JPEGs in DCIM first" 4; exit 1; }
busy_watch_start "Live ND" "Averaging $# frames..." || exit 1
msg "Averaging $# frames (Live ND)..." 2
if run_stack nd "$OUT" "$@"; then
  busy_watch_stop
  echo "live_nd_ok out=$OUT"
  msg "Saved 1017HACK/$(basename "$OUT") - Open 7Hack Browser!" 4
else
  busy_watch_stop
  msg "Live ND failed" 4; exit 1
fi
