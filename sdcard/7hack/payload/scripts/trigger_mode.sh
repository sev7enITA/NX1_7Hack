#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

ARG=${1:-status}
store_trigger() {
  path="$D/config/trigger_mode"
  if mkdir -p "$D/config" && [ ! -d "$path" ] &&
      printf '%s\n' "$1" > "$path.$$" && mv -f "$path.$$" "$path"; then return 0; fi
  rm -f "$path.$$"
  msg "Could not save trigger" 3
  exit 1
}
case "$ARG" in
  shutter|s2)
    store_trigger shutter
    echo "trigger_mode=shutter"
    msg "Trigger: Shutter S2 (arm + 5s fallback)" 4
    ;;
  countdown|countdown5|timer|5s)
    store_trigger countdown5
    echo "trigger_mode=countdown5"
    msg "Trigger: 5s Countdown (5..4..3..2..1)" 4
    ;;
  *)
    CUR=$(trigger_mode_get)
    echo "trigger_mode=$CUR"
    msg "Trigger mode: $CUR" 3
    ;;
esac
