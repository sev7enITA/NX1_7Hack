#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

sdroot=${SEVENH_SD:-$SD}
logdir="$sdroot/7hack/logs"
mkdir -p "$logdir" || exit 1
log="$logdir/remote-diag-$(date '+%Y%m%d-%H%M%S').txt"

{
  echo '=== Version and uptime ==='
  cat "$D/VERSION" /etc/version.info /proc/uptime 2>/dev/null
  echo '=== WLAN and routes ==='
  ipcmd=${SEVENH_IP:-/usr/sbin/ip}
  [ -x "$ipcmd" ] || ipcmd=$(command -v ip)
  if [ -n "$ipcmd" ]; then
    "$ipcmd" -4 addr show dev mlan0
    "$ipcmd" -4 route show
  fi
  echo '=== Listening addresses (kernel format) ==='
  awk 'NR==1 || $4=="0A"' /proc/net/tcp
  echo '=== 7Hack SSH ==='
  for file in listener.pid status daemon.log; do
    [ ! -r "/tmp/7h-ssh/$file" ] || tail -n 15 "/tmp/7h-ssh/$file"
  done
  echo '=== Firewall input policy ==='
  iptables_cmd=$(command -v iptables)
  [ -z "$iptables_cmd" ] || busybox timeout 2 "$iptables_cmd" -S INPUT
  echo '=== Display, power saving and AF lamp ==='
  for item in '0x22c DISPLAY_SAVE' '0x230 POWER_SAVE' '0x64c AF_LAMP'; do
    set -- $item
    printf '%s: ' "$2"
    busybox timeout 2 prefman get 0 "$1" l
  done
  for name in MONITOROUT AFMODE; do
    printf '%s: ' "$name"
    busybox timeout 2 "${SEVENH_ST:-/usr/bin/st}" cap capdtm getusr "$name" | tr -d '\000'
    echo
  done
  echo '=== LED and backlight readings ==='
  for item in /sys/class/leds/* /sys/class/backlight/*; do
    [ -d "$item" ] || continue
    for value in brightness actual_brightness bl_power trigger; do
      [ ! -r "$item/$value" ] || printf '%s %s=%s\n' "${item##*/}" "$value" "$(cat "$item/$value")"
    done
  done
} > "$log" 2>&1 || { msg "Could not save diagnostics to SD." 4; exit 1; }
msg "Saved 7hack/logs/${log##*/}" 5
