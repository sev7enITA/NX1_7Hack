#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
SD_ROOT=${SEVENH_SD:-$SD}

LAST=$(busybox find "$SD_ROOT/DCIM" -maxdepth 2 -type f \( -iname '*.jpg' -o -iname '*.jpeg' \) ! -path "$SD_ROOT/DCIM/1017HACK/*" ! -path "$SD_ROOT/DCIM/7HACK/*" ! -path "$SD_ROOT/DCIM/7H_PRECAP/*" 2>/dev/null | sort | tail -n 1)
[ -n "$LAST" ] || { msg "No JPEG in DCIM to tag" 4; exit 1; }

if [ "$1" = "vertical" ]; then
  "$D/bin/7h-exif" vertical "$LAST" "${2:-6}"
  rc=$?
  [ "$rc" = 0 ] && msg "Vertical orientation tagged" 3 || msg "Exif tag failed" 4
  exit $rc
fi

CSV="$D/state/gps.csv"
[ -s "$CSV" ] || { msg "No phone GPS yet (open Web Remote v2)" 4; exit 1; }
LINE=$(tail -n 1 "$CSV")
IFS=, read -r LAT LON ALT <<EOF
$LINE
EOF
"$D/bin/7h-exif" gps "$LAST" "$LAT" "$LON" "${ALT:-0}"
rc=$?
[ "$rc" = 0 ] && msg "GPS tagged $(basename "$LAST")" 3 || msg "GPS tag failed" 4
exit $rc
