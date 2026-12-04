#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
N=$(popup_entry "Frames" OK Cancel 100 number) || exit 0
S=$(popup_entry "Interval (s)" OK Cancel 5 number) || exit 0
arm_shutter_or_countdown "Interval ${N}x${S}s" 30 || exit 0
7h-ctl shoot "$N" $((S*1000)) &
msg "Intervalometer: $N x ${S}s" 2
