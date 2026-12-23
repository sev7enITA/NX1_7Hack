#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
SD=${SEVENH_SD:-$SD}
T=$SD/7hack-logs/$(date +%Y%m%d-%H%M%S); mkdir -p "$T" || exit 1
cp -R $D/log/. $T/ 2>/dev/null; cp /tmp/7hack-wake.log $T/ 2>/dev/null; dmesg > $T/dmesg.txt 2>/dev/null
# 0.8: what the key and gesture watcher sees (devices, counters, raw events if "Input debug log" is on) and where
# it runs: on a real camera this is the file that tells whether the touchscreen delivers events to a second reader
cp /tmp/7h-keys.status $T/ 2>/dev/null; cp /tmp/7h-keys.log $T/ 2>/dev/null
cp /tmp/7h-power.log /tmp/7h-menu.log /tmp/7h-popup.log /tmp/7h-hud.log /tmp/7h-motion.log /tmp/7h-precap.log /tmp/7h-focustrap.log /tmp/7h-autolut.log $T/ 2>/dev/null
cp "$SD/7hack/logs/actions.log" "$SD/7hack/logs/trace.log" "$SD/7hack/logs/viewer.log" "$SD/7hack/logs/telnet_ip.txt" "$SD/7hack-logs/selftest.txt" $T/ 2>/dev/null
{
  cat /proc/bus/input/devices 2>/dev/null; echo
  for p in $(pidof 7h-keys 7h-hud 7h-menu 7h-viewer 7h-button onscreen_key mod_gui telnetd 2>/dev/null); do
    echo "$p: $(tr '\0' ' ' < /proc/$p/cmdline 2>/dev/null) | $(grep name=systemd /proc/$p/cgroup 2>/dev/null)"
  done
} > $T/processes.txt 2>/dev/null
[ -f "$T/processes.txt" ] && [ -s "$T/processes.txt" ] || { msg "Incomplete log export" 4; exit 1; }
sync
msg "Process report and available logs: ${T#$SD/}" 4
