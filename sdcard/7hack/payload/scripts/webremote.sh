#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

runtime=${SEVENH_STUDIO_RUN:-/tmp/7h-studio}
umask 077
mkdir -p "$runtime" || exit 1

running() {
  pid=$(cat "$runtime/pid" 2>/dev/null)
  case "$pid" in ''|*[!0-9]*) return 1 ;; esac
  case "$(busybox readlink "/proc/$pid/exe" 2>/dev/null)" in
    "$D/bin/busybox") kill -0 "$pid" 2>/dev/null ;;
    *) return 1 ;;
  esac
}

case "${1:-start}" in
  stop)
    if running; then kill "$pid" || exit 1; fi
    rm -f "$runtime/pid" "$runtime/nonce"
    msg "Web Studio stopped" 3
    exit 0
    ;;
  status)
    if running; then status='Web Studio ready on the SSH tunnel.'; else status='Web Studio is stopped.'; fi
    printf '%s\n' "$status"
    msg "$status" 4
    exit 0
    ;;
  start) ;;
  *) exit 2 ;;
esac

if ! [ -f "${SEVENH_SD:-$SD}/7hack-ssh" ]; then
  msg "Web Studio requires the 7hack-ssh marker and an SSH tunnel." 5
  exit 1
fi
running && exit 0
mkdir "$runtime/starting" 2>/dev/null || exit 0
trap 'rmdir "$runtime/starting" 2>/dev/null' 0

nonce=$(busybox head -c 32 /dev/urandom | busybox sha256sum | busybox cut -d ' ' -f1)
[ "${#nonce}" = 64 ] || exit 1
printf '%s\n' "$nonce" > "$runtime/nonce" || exit 1
printf 'A:127.0.0.1\nD:*\n' > "$runtime/httpd.conf" || exit 1
SEVENH_D="$D" SEVENH_SD="${SEVENH_SD:-$SD}" SEVENH_STUDIO_RUN="$runtime"   "$D/bin/busybox" httpd -f -p 127.0.0.1:8080 -h "$D/www" -c "$runtime/httpd.conf"   > "$runtime/httpd.log" 2>&1 </dev/null &
pid=$!
printf '%s\n' "$pid" > "$runtime/pid"
sleep 1
if ! running; then
  msg "Web Studio could not start. See its HTTP log." 4
  exit 1
fi
msg "Web Studio ready. Open 127.0.0.1:8080 through SSH." 5
