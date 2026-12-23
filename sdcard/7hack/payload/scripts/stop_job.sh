#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

job_file=$(busy_file_path)
if ! busy_read "$job_file" || [ "$BUSY_PID" = "$$" ]; then
  echo "stop_job_ok stopped=0"
  msg "No cancellable 7Hack job running" 2
  exit 0
fi
# An asynchronous power event must never cancel a newer job.
if [ -n "$1" ] && { [ "$BUSY_PID" != "$1" ] || [ "$BUSY_TOKEN" != "$2" ]; }; then
  echo "stop_job_ok stopped=0 reason=job_changed"
  exit 0
fi
job_pid=$BUSY_PID
job_token=$BUSY_TOKEN
job_label=$BUSY_LABEL
identity="$BUSY_GROUP $BUSY_SESSION $job_token"

# Only dedicated job sessions are signalled as a group. Never sweep process names.
target=$job_pid
if [ "$BUSY_GROUP" = "$job_pid" ] && [ "$BUSY_SESSION" = "$job_pid" ]; then
  target="-$job_pid"
fi
if [ "$(job_identity "$job_pid" 2>/dev/null)" != "$identity" ]; then
  echo "stop_job_ok stopped=0"
  msg "7Hack job already ended" 2
  exit 0
fi

if ! kill -TERM "$target" 2>/dev/null; then
  echo "stop_job_failed label=$job_label"
  msg "Could not signal job. Check camera controls." 4
  exit 1
fi

for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
  result=$(cat "$job_file.result" 2>/dev/null)
  case "$result" in
    "$job_pid $job_token 0")
      echo "stop_job_ok stopped=1 label=$job_label"
      msg "Stopped: $job_label" 3
      exit 0
      ;;
    "$job_pid $job_token 1") break ;;
  esac
  [ "$(job_identity "$job_pid" 2>/dev/null)" = "$identity" ] || break
  busybox sleep 0.25
done
echo "stop_job_unconfirmed label=$job_label"
msg "Stop unconfirmed. Check camera controls and wait for cleanup." 5
exit 1
