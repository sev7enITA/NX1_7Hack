#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
# Bulb timer: holds the shutter for N seconds. Set mode M and shutter speed BULB on the camera first.
N=$(popup_entry "Bulb seconds (mode M, shutter BULB)" OK Cancel 30 number) || exit 0
[ "$N" -gt 0 ] 2>/dev/null || exit 0
busy_guard "Bulb ${N}s" || exit 1
busy_watch_start "Bulb ${N}s" "Arming..."
arm_shutter_or_countdown "Bulb ${N}s" 30 || { busy_watch_stop; exit 0; }
if [ "$ARMED_TRIGGER" = "shutter" ] && [ -z "$SEVENH_FAST_TEST" ]; then
  busybox sleep 1.0 2>/dev/null || sleep 1
fi
busybox killall mod_gui 2>/dev/null; sleep 1
busy_stage "Exposing ${N}s..."
${SEVENH_ST:-/usr/bin/st} key push s1; sleep 1; ${SEVENH_ST:-/usr/bin/st} key push s2; sleep "$N"; ${SEVENH_ST:-/usr/bin/st} key release s2; ${SEVENH_ST:-/usr/bin/st} key release s1
busy_watch_stop
msg "Bulb ${N}s complete" 3
