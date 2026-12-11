#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
# Set M and BULB on the camera first. Only the timer holds the shutter.
N=${1:-}
[ -n "$N" ] || N=$(popup_entry "Bulb seconds (mode M, shutter BULB)" OK Cancel 30 number) || exit 0
case "$N" in ''|*[!0-9]*) exit 2 ;; esac
[ "$N" -ge 1 ] && [ "$N" -le 3600 ] || exit 2
busy_watch_start "Bulb ${N}s" "Arming..." || exit 1
# On this firmware a physical S2 press can itself start an exposure.
if [ "$SEVENH_TRIGGER_DIRECT" != 1 ] && [ "$SEVENH_FAST_TEST" != 1 ]; then
  run_countdown5 "Bulb ${N}s" || exit 1
fi
busy_stage "Exposing ${N}s..."
job_shutter_push s1 || exit 1
job_run busybox sleep 1 || exit 1
job_shutter_push s2 || exit 1
job_run busybox sleep "$N" || exit 1
busy_watch_stop || { msg "Bulb ended. Shutter release could not be verified." 5; exit 1; }
msg "Bulb timer ended (${N}s)" 3
