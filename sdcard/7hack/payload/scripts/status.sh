#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

ST_CMD=${SEVENH_ST:-/usr/bin/st}
SD_ROOT=${SEVENH_SD:-$SD}
battery=
sd_free=
sd_total=
temperature=

version=$(cat "$D/VERSION" 2>/dev/null)
firmware=$(sed -n '1p' /etc/version.info 2>/dev/null)
model=$(sed -n '2p' /etc/version.info 2>/dev/null)
display=$(busybox timeout -s KILL 2 "$ST_CMD" cap capdtm getusr MONITOROUT 2>/dev/null | tr -d '\0')
case "$display" in
  *EVF*) echo 'camera_status_result=EVF'; exit 1 ;;
  *LCD*) display=LCD ;;
  *) echo 'camera_status_result=NO_LCD'; exit 1 ;;
esac
if battery_raw=$(busybox timeout -s KILL 2 "$ST_CMD" bat get_soc 2>/dev/null); then
  battery=$(printf '%s\n' "$battery_raw" | tr -c '0-9.\n' ' ' |
    awk '{for (i=1; i<=NF; i++) if ($i ~ /^[0-9]+([.][0-9]+)?$/ && $i+0 <= 100) {printf "%d%%", $i; exit}}')
fi

internal_free=$(df -Pm /opt/usr 2>/dev/null | awk 'NR==2 && $4 ~ /^[0-9]+$/ {printf "%s MiB", $4}')
sd_mount=$(busybox readlink -f "$SD_ROOT" 2>/dev/null)
if [ -n "$sd_mount" ] && awk -v path="$sd_mount" '$2 == path { found=1 } END { exit !found }' /proc/mounts; then
  sd_stats=$(df -Pm "$sd_mount" 2>/dev/null)
  sd_free=$(printf '%s\n' "$sd_stats" | awk 'NR==2 && $4 ~ /^[0-9]+$/ {printf "%s MiB", $4}')
  sd_total=$(printf '%s\n' "$sd_stats" | awk 'NR==2 && $2 ~ /^[0-9]+$/ {printf "%s MiB", $2}')
fi
memory_free=$(awk '/^MemAvailable:/{printf "%.0f MiB available", $2/1024; found=1; exit}
  /^MemFree:/{free=$2} END{if (!found && free != "") printf "%.0f MiB free", free/1024}' /proc/meminfo 2>/dev/null)
uptime=$(awk 'NR==1 && $1 ~ /^[0-9]+([.][0-9]+)?$/ {
  printf "%dh %02dm %02ds", $1/3600, ($1%3600)/60, $1%60 }' /proc/uptime 2>/dev/null)
load=$(awk 'NR==1 && $1 ~ /^[0-9]+([.][0-9]+)?$/ {print $1}' /proc/loadavg 2>/dev/null)

cpu=/sys/devices/system/cpu/cpu0/cpufreq
clock=$(awk 'NR==1 && $1 ~ /^[0-9]+$/ && $1>0 {printf "%.0f MHz", $1/1000}' "$cpu/scaling_cur_freq" 2>/dev/null)
governor=$(cat "$cpu/scaling_governor" 2>/dev/null)
for zone in /sys/class/thermal/thermal_zone*; do
  [ -r "$zone/type" ] || continue
  case "$(cat "$zone/type" | tr '[:upper:]' '[:lower:]')" in
    *cpu*|*soc*)
      temperature=$(awk 'NR==1 && $1 ~ /^-?[0-9]+$/ {printf "%.1f C", $1/1000}' "$zone/temp" 2>/dev/null)
      [ -z "$temperature" ] || break
      ;;
  esac
done
startup=0
for script in "$D"/scripts/auto/*.sh; do
  [ ! -f "$script" ] || startup=$((startup + 1))
done
job="No job registered"
if busy_read "$(busy_file_path)"; then job=${BUSY_LABEL:-Running}; fi

# The action starts while the original menu is releasing its window and lock.
menu_settle
monitor_sure_lcd || { echo "camera_status_result=NO_LCD"; exit 1; }
exec "$D/bin/7h-touch-session" "$D/bin/7h-menu" --status "$version" "$firmware" "$battery" "$display" \
  "$sd_free" "$internal_free" "$memory_free" "$uptime" "$clock" "$governor" \
  "$temperature" "$load" "$sd_total" "$startup" "$job" "$model"
