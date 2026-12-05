#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
N=$(popup_entry "Frames" OK Cancel 100 number) || exit 0
S=$(popup_entry "Interval (s)" OK Cancel 5 number) || exit 0
busy_guard "Interval ${N}x${S}s" || exit 1
busy_watch_start "Interval ${N}x${S}s" "Arming..."
arm_shutter_or_countdown "Interval ${N}x${S}s" 30 || { busy_watch_stop; exit 0; }
busy_stage "Shooting $N x ${S}s..."
"$D/bin/7h-ctl" shoot "$N" $((S*1000))
busy_watch_stop
msg "Intervalometer finished ($N shots)" 3
