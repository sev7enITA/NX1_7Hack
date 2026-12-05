#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
# HDR bracket with the camera's own AE bracketing (range set in Samsung menu > AE bracket settings):
# switch drive to bracket, hold the shutter for the burst, put the drive back to single.
B=$(popup_entry "How many bursts (3 frames each)" OK Cancel 1 number) || exit 0
busy_guard "HDR (${B:-1}x)" || exit 1
busy_watch_start "HDR (${B:-1}x)" "Arming..."
arm_shutter_or_countdown "HDR (${B:-1}x)" 30 || { busy_watch_stop; exit 0; }
if [ "$ARMED_TRIGGER" = "shutter" ] && [ -z "$SEVENH_FAST_TEST" ]; then
  busybox sleep 1.0 2>/dev/null || sleep 1
fi
busybox killall mod_gui 2>/dev/null; sleep 1
${SEVENH_ST:-/usr/bin/st} app drive bracket >/dev/null 2>&1; sleep 1
i=0; while [ $i -lt "${B:-1}" ]; do busy_stage "Burst $((i+1))/${B:-1}..."; ${SEVENH_ST:-/usr/bin/st} key push s1; sleep 1; ${SEVENH_ST:-/usr/bin/st} key push s2; sleep 3; ${SEVENH_ST:-/usr/bin/st} key release s2; ${SEVENH_ST:-/usr/bin/st} key release s1; sleep 2; i=$((i+1)); done
${SEVENH_ST:-/usr/bin/st} app drive single >/dev/null 2>&1
busy_watch_stop
msg "HDR: $B burst(s) taken" 3
