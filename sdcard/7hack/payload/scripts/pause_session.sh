#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
# Manual isolation test. Do not stop services or writes that may be in use.
JOB_NO_PILL=1
busy_guard 'Pause' && busy_watch_start 'Pause' 'Checking tasks' || exit 1
for f in /tmp/7h-ssh/listener.pid /tmp/7h-studio/pid /tmp/7h-telnet-lab/pid; do
  if [ -s "$f" ] && job_identity "$(cat "$f")" >/dev/null 2>&1; then
    busy_watch_stop; msg "Stop remote services first" 4; exit 1
  fi
done
SEVENH_QUIET=1 sh "$D/scripts/hud.sh" off || exit 1
pid=$(cat /tmp/7h-keys.pid 2>/dev/null)
case "$pid" in ''|*[!0-9]*) busy_watch_stop; msg "Watcher PID unavailable" 3; exit 1;; esac
if [ "$(busybox readlink "/proc/$pid/exe")" = "$D/bin/7h-keys" ] && kill -TERM "$pid"; then
  busybox sleep 0.4
  if ! job_identity "$pid" >/dev/null 2>&1; then
    busy_watch_stop
    msg "Watcher and HUD stopped until cold boot. Wait for SD writes before OFF." 5
    exit 0
  fi
fi
busy_watch_stop
msg "Watcher stop unconfirmed. See power report." 4
exit 1
