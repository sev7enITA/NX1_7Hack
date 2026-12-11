#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
. "$D/scripts/stack_common.sh"

case "${1:-0}" in
  ''|*[!0-9]*) exit 2 ;;
esac
delay=${1:-0}
[ "$delay" -le 15 ] || exit 2

busy_guard 'Remote shot' || exit 1
busy_watch_start 'Remote shot' 'Waiting for camera' || exit 1
if [ "$delay" -gt 0 ]; then
  job_run busybox sleep "$delay" || exit 1
fi

PRE_LIST=$(busybox mktemp /tmp/7h-remote-before.XXXXXX) || exit 1
CUR_LIST=$(busybox mktemp /tmp/7h-remote-after.XXXXXX) || exit 1
capture_inventory media > "$PRE_LIST" || exit 1

# Hold half-press through the native full press and release both on failure or cancellation.
if ! job_shutter_push s1 >/dev/null                 ||
   ! job_run busybox sleep 0.7                      ||
   ! job_shutter_push s2 >/dev/null                 ||
   ! job_run busybox sleep 0.25                     ||
   ! job_shutter_release >/dev/null; then
  printf '%s\n' 'Comando di scatto o rilascio non riuscito.'
  exit 1
fi

busy_stage 'Waiting for SD write' || exit 1
if capture_poll_jpg "$PRE_LIST" "$CUR_LIST" 32 0.25 media; then
  sync || exit 1
  busy_watch_stop || exit 1
  printf 'Scatto salvato sulla SD: %s\n' "${NEWF##*/}"
else
  printf '%s\n' 'Scatto remoto senza esito: nessun nuovo JPEG o RAW rilevato sulla SD.'
  exit 1
fi
