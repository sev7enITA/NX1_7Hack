#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
SD_ROOT=${SEVENH_SD:-$SD}

PIDF=/tmp/7h-precap.pid
if [ -f "$PIDF" ] && kill -0 "$(cat "$PIDF" 2>/dev/null)" 2>/dev/null; then
  case "$1" in
    flush) kill -USR1 "$(cat "$PIDF" 2>/dev/null)" 2>/dev/null; msg "Pre-Capture flushed to DCIM/1017HACK" 3; exit 0 ;;
    off)   kill "$(cat "$PIDF" 2>/dev/null)" 2>/dev/null; rm -f "$PIDF"; echo "precapture=off"; is_auto || msg "Pre-Capture buffer stopped" 3; exit 0 ;;
    *)     if is_auto; then echo "precapture=on"; exit 0; fi
           kill "$(cat "$PIDF" 2>/dev/null)" 2>/dev/null; rm -f "$PIDF"; echo "precapture=off"; msg "Pre-Capture buffer stopped" 3; exit 0 ;;
  esac
fi

if [ "$1" = "off" ]; then
  echo "precapture=off"; exit 0
fi

OUT_DIR="$SD_ROOT/DCIM/1017HACK"
mkdir -p /tmp/7h-ring "$OUT_DIR"
busybox setsid "$D/bin/7h-precapture" /tmp/7h-ring "$OUT_DIR" "${1:-10}" "${2:-78}" >/tmp/7h-precap.log 2>&1 < /dev/null &
echo $! > "$PIDF"
echo "precapture=on pid=$(cat "$PIDF") out=$OUT_DIR"
is_auto || msg "Pre-Capture ring armed (10 frames in RAM)" 4
