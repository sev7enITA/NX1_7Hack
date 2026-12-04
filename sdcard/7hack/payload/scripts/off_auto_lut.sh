#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

PIDF=/tmp/7h-autolut.pid
[ -f "$PIDF" ] && kill "$(cat "$PIDF" 2>/dev/null)" 2>/dev/null
rm -f "$PIDF" /tmp/7h-autolut.seen
mod_off_record auto_lut.sh
echo "auto_lut=off"
is_auto || msg "Auto-LUT New Shots OFF" 2
