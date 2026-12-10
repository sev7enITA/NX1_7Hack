#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
. "$D/scripts/stack_common.sh"

N=${1:-5}
busy_guard "Focus Merge" || exit 1
OUT=$(dcf_next "FMRG")
FILES=$(latest_jpgs "$N")
set -- $FILES
[ $# -ge 2 ] || { busy_watch_stop; msg "Need >=2 focus-bracket JPEGs" 4; exit 1; }
busy_watch_start "Focus Merge" "Merging $# frames..." || exit 1
msg "Focus-merging $# frames..." 2
if run_stack focus-merge "$OUT" $@; then
  busy_watch_stop
  echo "focus_merge_ok out=$OUT"
  msg "Saved 1017HACK/$(basename "$OUT") - Open 7Hack Browser!" 4
else
  busy_watch_stop
  msg "Focus Merge failed" 4; exit 1
fi
