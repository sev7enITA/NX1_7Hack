#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
# The operator selects Samsung's AE Bracket drive mode before running this timer.
# Leave drive mode untouched, including after cancellation.
B=${1:-}
[ -n "$B" ] || B=$(popup_entry "Bursts (set Samsung AE Bracket first)" OK Cancel 1 number) || exit 0
case "$B" in ''|*[!0-9]*) exit 2 ;; esac
[ "$B" -ge 1 ] && [ "$B" -le 10 ] || exit 2
busy_watch_start "AE bracket trigger" "Arming..." || exit 1
# A physical S2 press would already start a bracket burst. Use the timer, or
# direct triggering when the explicitly started local Web Studio calls this script.
if [ "$SEVENH_TRIGGER_DIRECT" != 1 ] && [ "$SEVENH_FAST_TEST" != 1 ]; then
  run_countdown5 "AE bracket" || exit 1
fi
i=0
while [ "$i" -lt "$B" ]; do
  busy_stage "Burst $((i+1))/$B..."
  job_shutter_push s1 || exit 1
  job_run busybox sleep 1 || exit 1
  job_shutter_push s2 || exit 1
  job_run busybox sleep 3 || exit 1
  job_shutter_release || exit 1
  i=$((i + 1))
  [ "$i" -eq "$B" ] || job_run busybox sleep 2 || exit 1
done
busy_watch_stop || exit 1
msg "AE bracket trigger sequence ended" 3
