#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
N=$(popup_entry "Frames" OK Cancel 100 number) || exit 0
S=$(popup_entry "Interval (s)" OK Cancel 5 number) || exit 0
busy_guard "Interval ${N}x${S}s" || exit 1
busy_watch_start "Interval ${N}x${S}s" "Arming..." || exit 1
arm_shutter_or_countdown "Interval ${N}x${S}s" 30 || { busy_watch_stop; exit 0; }
busy_stage "Shooting $N x ${S}s..."
if job_run "$D/bin/7h-ctl" shoot "$N" $((S*1000)); then
  busy_watch_stop
  msg "Intervalometer finished issuing requests" 3
else
  msg "Intervalometer failed" 4
  exit 1
fi
