#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
sd=${SEVENH_SD:-$SD}
clip=$(busybox find "$sd/DCIM" -maxdepth 2 -type f -iname '*.mp4' ! -name '._*' \
        -exec busybox stat -c '%Y %n' '{}' + 2>/dev/null |
        busybox sort -rn | busybox head -1 | busybox cut -d' ' -f2-)
[ -n "$clip" ] || { msg "No MP4 in DCIM" 4; exit 1; }
rate=$("$D/bin/7h-cliprate" "$clip") || { msg "Cannot read this MP4. Finish recording first." 4; exit 1; }
msg "${clip##*/}: $rate (whole file)" 6
