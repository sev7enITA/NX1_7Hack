#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

SYSFS_USB=${SEVENH_SYSFS_USB:-/sys/class/usb_mode/usb0}
IP_CMD=${SEVENH_IP:-/usr/sbin/ip}
[ -f /tmp/7h-udhcpd.pid ] && kill "$(cat /tmp/7h-udhcpd.pid 2>/dev/null)" 2>/dev/null
rm -f /tmp/7h-udhcpd.pid /tmp/7h-udhcpd.conf
"$IP_CMD" link set usb0 down >/dev/null 2>&1 || true
if [ -f "$SYSFS_USB/funcs_fconf" ] && [ -w "$SYSFS_USB/funcs_fconf" ]; then
  [ -w "$SYSFS_USB/enable" ] && echo 0 > "$SYSFS_USB/enable" 2>/dev/null || true
  echo mtp > "$SYSFS_USB/funcs_fconf" 2>/dev/null || true
  [ -w "$SYSFS_USB/enable" ] && echo 1 > "$SYSFS_USB/enable" 2>/dev/null || true
elif [ -d "$SYSFS_USB/g1" ] && [ -w "$SYSFS_USB/g1/functions" ]; then
  echo mtp > "$SYSFS_USB/g1/functions" 2>/dev/null || true
elif [ -f "$SYSFS_USB/functions" ] && [ -w "$SYSFS_USB/functions" ]; then
  echo mtp > "$SYSFS_USB/functions" 2>/dev/null || true
fi
mod_off_record usb_rndis.sh
echo "usb_rndis=off"
is_auto || msg "USB RNDIS OFF" 3
