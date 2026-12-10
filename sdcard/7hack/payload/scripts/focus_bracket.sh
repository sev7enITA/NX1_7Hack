#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
N=$(popup_entry "Shots" OK Cancel 10 number) || exit 0
STEP=$(popup_entry "Focus step" OK Cancel 20 number) || exit 0
busy_guard "Focus Bracket ($N)" || exit 1
busy_watch_start "Focus Bracket ($N)" "Arming..." || exit 1
arm_shutter_or_countdown "Focus Bracket ($N)" 30 || { busy_watch_stop; exit 0; }
if [ "$ARMED_TRIGGER" = "shutter" ] && [ -z "$SEVENH_FAST_TEST" ]; then
  busybox sleep 1.0 2>/dev/null || sleep 1
fi
busy_stage "Shooting $N steps..."
"$D/bin/7h-ctl" bracket-focus "$N" "$STEP"; rc=$?
busy_watch_stop
if [ $rc = 0 ]; then msg "Focus bracket done: $N shots, AF mode restored" 3
elif [ $rc = 2 ]; then msg "Focus bracket done: $N shots. Set the AF mode back on the camera (it is in MF)" 6
else msg "Focus bracket failed (code $rc)" 4; fi
