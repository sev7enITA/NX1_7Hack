#!/bin/sh
# Short-path launcher (/mnt/mmc/7h.sh) called by nx_cs.adj. DFMS arguments must stay < 20 chars.
mkdir -p /mnt/mmc/7hack/logs
echo "7h.sh started $(date) uptime=$(cut -d' ' -f1 /proc/uptime) usb=$(cat /sys/devices/platform/jack/usb_online 2>/dev/null)" >> /mnt/mmc/7hack/logs/started.txt
sync
exec /bin/sh /mnt/mmc/7hack/boot.sh
