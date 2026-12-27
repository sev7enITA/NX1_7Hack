#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

SCOPE=${1:-7hack}
FILTER=${2:-all}
SORT=${3:-newest}
SD_ROOT=${SEVENH_SD:-$SD}

menu_settle
mkdir -p "$SD_ROOT/7hack/logs"
echo "viewer.sh scope=$SCOPE filter=$FILTER sort=$SORT" >> "$SD_ROOT/7hack/logs/actions.log"

if [ ! -x "$D/bin/7h-viewer" ]; then
  msg "7h-viewer binary missing" 4
  exit 1
fi

EFL_NO_SWITCH=1
export EFL_NO_SWITCH
monitor_sure_lcd || { echo "viewer_result=NO_LCD"; exit 1; }
efl_begin
if [ -x "$D/bin/7h-touch-session" ]; then
  "$D/bin/7h-touch-session" "$D/bin/7h-viewer" --root "$SD_ROOT" --scope "$SCOPE" --filter "$FILTER" --sort "$SORT" 2>>"$SD_ROOT/7hack/logs/viewer.log"
else
  "$D/bin/7h-viewer" --root "$SD_ROOT" --scope "$SCOPE" --filter "$FILTER" --sort "$SORT" 2>>"$SD_ROOT/7hack/logs/viewer.log"
fi
rc=$?
efl_end

if [ "$rc" != "0" ]; then
  echo "viewer.sh err rc=$rc" >> "$SD_ROOT/7hack/logs/actions.log"
  msg "File Viewer failed (rc=$rc)" 4
  exit "$rc"
fi
echo "viewer_ok scope=$SCOPE filter=$FILTER sort=$SORT"
