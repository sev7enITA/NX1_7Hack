#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
runtime=/tmp/7h-telnet-lab
pid=$(cat "$runtime/pid" 2>/dev/null)
case "$pid" in
  ''|*[!0-9]*) ;;
  *)
    if [ "$(busybox readlink "/proc/$pid/exe" 2>/dev/null)" = "$D/bin/busybox" ]; then
      kill "$pid" 2>/dev/null || true
    fi
    ;;
esac
rm -f "$runtime/pid"
msg "Lab Telnet stopped. Existing sessions close at power-off." 4
