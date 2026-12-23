#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
card=${SEVENH_SD:-$SD}
dir="$card/7hack/logs"
[ -d "$card/7hack" ] && mkdir -p "$dir" || { msg "No 7Hack card" 3; exit 1; }
log="$dir/power-$(date +%Y%m%d-%H%M%S)-$$.txt"
{
  echo "7Hack $(cat "$D/VERSION")"
  cat /etc/version.info /proc/uptime /tmp/7h-keys.status "$(busy_file_path)" /tmp/7h-power.log 2>/dev/null
  for pref in '0x22c display_timer' '0x230 power_timer' '0x64c af_lamp'; do
    set -- $pref
    printf '%s ' "$2"
    busybox timeout -s KILL 2 prefman get 0 "$1" l || echo unknown
  done
  monitor_sure_lcd && echo display=LCD || echo display=EVF_or_unknown
  for f in /sys/class/leds/*/brightness /sys/class/backlight/*/actual_brightness /sys/class/backlight/*/bl_power; do
    [ ! -r "$f" ] || echo "$f=$(cat "$f")"
  done
  for path in /proc/[0-9]*/comm; do
    read -r name < "$path" || continue
    case "$name" in 7h-*|dfmsd|st|di-camera-app|dropbear*|httpd|telnetd) echo "$path $name";; esac
  done
  echo end
} >"$log" 2>&1
[ "$(tail -1 "$log")" = end ] || { msg "Power report incomplete" 4; exit 1; }
msg "Saved 7hack/logs/${log##*/}" 4
