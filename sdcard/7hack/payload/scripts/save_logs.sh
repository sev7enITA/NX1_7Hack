#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
SD=${SEVENH_SD:-$SD}
T=$SD/7hack-logs/$(date +%Y%m%d-%H%M%S); mkdir -p "$T" || exit 1
cp -R $D/log/. $T/ 2>/dev/null; cp /tmp/7hack-wake.log $T/ 2>/dev/null; dmesg > $T/dmesg.txt 2>/dev/null
# Export input watcher, menu, touch-session and power recorder logs into one timestamped support bundle
cp /tmp/7h-keys.status $T/ 2>/dev/null; cp /tmp/7h-keys.log $T/ 2>/dev/null
cp /tmp/7h-menu.touch /tmp/7h-viewer.touch /tmp/7h-menu.location /tmp/7h-power.phase $T/ 2>/dev/null
cp /tmp/7h-power.log /tmp/7h-menu.log /tmp/7h-popup.log /tmp/7h-hud.log /tmp/7h-motion.log /tmp/7h-precap.log /tmp/7h-focustrap.log /tmp/7h-autolut.log $T/ 2>/dev/null
cp "$SD/7hack/logs/actions.log" "$SD/7hack/logs/trace.log" "$SD/7hack/logs/viewer.log" \
   "$SD/7hack/logs/touch-s3.log" "$SD/7hack/logs/power-b4.tsv" "$SD/7hack/logs/power-b4.tsv.1" \
   "$SD/7hack/logs/power-trace.tsv" "$SD/7hack/logs/power-trace.tsv.1" \
   "$SD/7hack/logs/panorama.tsv" "$SD/7hack/logs/samsung-look.log" \
   "$SD/7hack/logs/started.txt" "$SD/7hack/logs/ssh-access.txt" \
   "$SD/7hack/logs/telnet_ip.txt" "$SD/7hack-logs/selftest.txt" $T/ 2>/dev/null
for sl in "$SD"/7hack/logs/start-*.txt "$SD"/7hack/logs/power-*.txt; do
  [ -r "$sl" ] && cp "$sl" "$T/" 2>/dev/null
done
{
  cat /proc/bus/input/devices 2>/dev/null; echo
  for p in $(pidof 7h-keys 7h-hud 7h-menu 7h-viewer 7h-touch-session 7h-cliprate 7h-button onscreen_key mod_gui telnetd dropbear 2>/dev/null); do
    echo "$p: $(tr '\0' ' ' < /proc/$p/cmdline 2>/dev/null) | $(grep name=systemd /proc/$p/cgroup 2>/dev/null)"
  done
} > $T/processes.txt 2>/dev/null
[ -f "$T/processes.txt" ] && [ -s "$T/processes.txt" ] || { msg "Incomplete log export" 4; exit 1; }
sync
msg "Process report and available logs: ${T#$SD/}" 4
