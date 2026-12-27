#!/bin/sh
# A Linux KEY_POWER press is advisory. Never change stock power state, LEDs or timers.
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
export SEVENH_QUIET=1
power_phase() {
  read -r up rest < /proc/uptime
  printf '%s up=%s pid=%s rc=%s\n' "$1" "$up" "$$" "$2" > "/tmp/7h-power.phase.$$" &&
    mv -f "/tmp/7h-power.phase.$$" /tmp/7h-power.phase
}
power_phase entered pending
trap 'rc=$?; power_phase finished "$rc"' EXIT
: > /tmp/7h-hud.stop
{
  echo "KEY_POWER down uptime=$(cat /proc/uptime)"
  if busy_read "$(busy_file_path)"; then
    echo "job=$BUSY_LABEL pid=$BUSY_PID"
    case "$BUSY_LABEL" in
      'Camera mod'|'Pause') echo "allow preference operation to finish" ;;
      *) /bin/sh "$D/scripts/stop_job.sh" "$BUSY_PID" "$BUSY_TOKEN" ;;
    esac
  else
    echo "no registered job"
  fi
} >> /tmp/7h-power.log 2>&1
