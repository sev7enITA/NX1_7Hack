#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

PIDF=/tmp/7h-motion.pid
if [ -f "$PIDF" ] && kill -0 "$(cat "$PIDF" 2>/dev/null)" 2>/dev/null; then
  kill "$(cat "$PIDF" 2>/dev/null)" 2>/dev/null
  rm -f "$PIDF"
  echo "motion=stopped"
  msg "Motion Trap stopped" 3
  exit 0
fi

THRESH=${1:-18}
COOLDOWN=${2:-1200}
ROI=${3:-center}
MAX_SHOTS=${4:-20}
busybox setsid "$D/bin/7h-vision" motion "$THRESH" "$COOLDOWN" "$ROI" "$MAX_SHOTS" >/tmp/7h-motion.log 2>&1 < /dev/null &
echo $! > "$PIDF"
echo "motion=armed pid=$(cat "$PIDF") roi=$ROI thresh=$THRESH"
msg "Motion Trap armed ($ROI, thresh $THRESH)" 4
