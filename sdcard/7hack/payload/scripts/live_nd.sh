#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
. "$D/scripts/stack_common.sh"

N=${1:-4}
OUT=$(dcf_next "LVND")
FILES=$(latest_jpgs "$N")
[ -n "$FILES" ] || { msg "Need JPEGs in DCIM first" 4; exit 1; }
msg "Averaging $N frames (Live ND)..." 2
if run_stack nd "$OUT" $FILES; then
  echo "live_nd_ok out=$OUT"
  msg "Saved 1017HACK/$(basename "$OUT") - Open 7Hack Browser!" 4
else
  msg "Live ND failed" 4; exit 1
fi
