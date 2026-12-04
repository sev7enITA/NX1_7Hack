#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

PIDF=/tmp/7h-focustrap.pid
if [ -f "$PIDF" ] && kill -0 "$(cat "$PIDF" 2>/dev/null)" 2>/dev/null; then
  kill "$(cat "$PIDF" 2>/dev/null)" 2>/dev/null
  rm -f "$PIDF"
  echo "focus_trap=stopped"
  msg "Focus Trap stopped" 3
  exit 0
fi

MULT=${1:-1.45}
ROI=${2:-center}
MAX_SHOTS=${3:-20}
busybox setsid "$D/bin/7h-vision" focus-trap "$MULT" 180 1500 "$ROI" "$MAX_SHOTS" >/tmp/7h-focustrap.log 2>&1 < /dev/null &
echo $! > "$PIDF"
echo "focus_trap=armed pid=$(cat "$PIDF") roi=$ROI mult=$MULT"
msg "Focus Trap armed (${ROI}, x${MULT})" 4
