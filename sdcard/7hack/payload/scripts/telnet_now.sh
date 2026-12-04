#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"; . "$D/scripts/telnet_start.sh"
telnet_start || exit 0
IP=$(net_ip)
SD_ROOT=${SEVENH_SD:-$SD}
mkdir -p "$SD_ROOT/7hack/logs"
{ date 2>/dev/null || true; echo "ip=${IP:-none}"; } > "$SD_ROOT/7hack/logs/telnet_ip.txt" 2>/dev/null || true
sync 2>/dev/null || true
msg "Telnet ${IP:-no Wi-Fi yet}:23 ready (default: sev7en@lab)" 10
