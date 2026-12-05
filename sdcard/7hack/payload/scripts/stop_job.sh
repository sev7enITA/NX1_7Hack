#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
BF=${SEVENH_BUSY_FILE:-/tmp/7h-busy}
PPID_F=/tmp/7h-busy-pill.pid
B_PID=""
B_PGID=""
B_LBL=""
STOPPED=0

if [ -r "$BF" ]; then
  B_PID=$(sed -n 's/^PID=//p' "$BF" 2>/dev/null | head -n 1)
  B_PGID=$(sed -n 's/^PGID=//p' "$BF" 2>/dev/null | head -n 1)
  B_LBL=$(sed -n 's/^LABEL=//p' "$BF" 2>/dev/null | head -n 1)
fi

kill_target() {
  T_PID=$1
  T_PGID=$2
  [ -n "$T_PID" ] || return 1
  kill -0 "$T_PID" 2>/dev/null || return 1
  if [ -n "$T_PGID" ] && [ "$T_PGID" -gt 1 ] 2>/dev/null; then
    kill -TERM "-$T_PGID" 2>/dev/null || true
  fi
  kill -TERM "$T_PID" 2>/dev/null || true
  i=0
  while kill -0 "$T_PID" 2>/dev/null && [ "$i" -lt 5 ]; do
    busybox sleep 0.1 2>/dev/null || sleep 1
    i=$((i + 1))
  done
  if kill -0 "$T_PID" 2>/dev/null; then
    if [ -n "$T_PGID" ] && [ "$T_PGID" -gt 1 ] 2>/dev/null; then
      kill -KILL "-$T_PGID" 2>/dev/null || true
    fi
    kill -KILL "$T_PID" 2>/dev/null || true
  fi
  return 0
}

if kill_target "$B_PID" "$B_PGID"; then
  STOPPED=1
fi

if [ -r "$PPID_F" ]; then
  OLDP=$(cat "$PPID_F" 2>/dev/null || true)
  [ -n "$OLDP" ] && kill "$OLDP" 2>/dev/null || true
  rm -f "$PPID_F"
fi

if [ -z "$SEVENH_FAST_TEST" ]; then
  for proc_pat in "7h-ctl wait-shutter" "7h-stack" "7h-vision"; do
    for P in $(find_own_proc "$proc_pat"); do
      [ "$P" = "$$" ] && continue
      kill -TERM "$P" 2>/dev/null || true
      STOPPED=1
    done
  done
fi

rm -f "$BF"
echo "stop_job_ok stopped=$STOPPED label=${B_LBL:-none}"
if [ "$STOPPED" = "1" ]; then
  msg "Stopped: ${B_LBL:-active job}" 3
else
  msg "No active job running" 2
fi
