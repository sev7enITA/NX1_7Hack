#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
# USB 3.0 RNDIS Ethernet Gadget + Web Remote Bridge (192.168.77.1/24)
# Uses real NX1 kernel slp.c sysfs (/sys/class/usb_mode/usb0/{enable,funcs_fconf}), overridable via SEVENH_SYSFS_USB.

SYSFS_USB=${SEVENH_SYSFS_USB:-/sys/class/usb_mode/usb0}
IP_CMD=${SEVENH_IP:-/usr/sbin/ip}
UDHCPD_CONF=/tmp/7h-udhcpd.conf

mkdir -p "$D/state"
if [ -f "$SYSFS_USB/funcs_fconf" ] && [ -w "$SYSFS_USB/funcs_fconf" ]; then
  [ -w "$SYSFS_USB/enable" ] && echo 0 > "$SYSFS_USB/enable" 2>/dev/null || true
  echo rndis > "$SYSFS_USB/funcs_fconf" 2>/dev/null || true
  [ -w "$SYSFS_USB/enable" ] && echo 1 > "$SYSFS_USB/enable" 2>/dev/null || true
elif [ -d "$SYSFS_USB/g1" ] && [ -w "$SYSFS_USB/g1/functions" ]; then
  echo rndis > "$SYSFS_USB/g1/functions" 2>/dev/null || true
elif [ -f "$SYSFS_USB/functions" ] && [ -w "$SYSFS_USB/functions" ]; then
  echo rndis > "$SYSFS_USB/functions" 2>/dev/null || true
fi

IFACE_OK=0
if "$IP_CMD" link show usb0 >/dev/null 2>&1 || grep -q "usb0" "${SEVENH_PROC_NET:-/proc/net/dev}" 2>/dev/null; then
  "$IP_CMD" addr flush dev usb0 >/dev/null 2>&1 || true
  "$IP_CMD" addr add 192.168.77.1/24 dev usb0 >/dev/null 2>&1 || true
  "$IP_CMD" link set usb0 up >/dev/null 2>&1 || true
  IFACE_OK=1
fi

cat > "$UDHCPD_CONF" <<'EOF'
start 192.168.77.20
end   192.168.77.40
interface usb0
option subnet 255.255.255.0
option lease 3600
EOF

if [ "$IFACE_OK" = 1 ]; then
  if command -v busybox >/dev/null 2>&1; then
    busybox setsid busybox udhcpd -f "$UDHCPD_CONF" >/dev/null 2>&1 < /dev/null &
    echo $! > /tmp/7h-udhcpd.pid
  fi
  [ ! -f /tmp/7hack-httpd.pid ] && "$D/scripts/webremote.sh" >/dev/null 2>&1
  echo "usb_rndis=up ip=192.168.77.1"
  is_auto || msg "USB RNDIS up: http://192.168.77.1:8080" 6
else
  echo "usb_rndis=standby ip=192.168.77.1 (plug USB OTG/host cable)"
  is_auto || msg "RNDIS standby (plug USB cable to bring up usb0 192.168.77.1)" 5
fi
mod_off_clear usb_rndis.sh
