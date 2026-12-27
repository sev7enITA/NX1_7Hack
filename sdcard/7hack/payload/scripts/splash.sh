#!/bin/sh
# A cold-boot banner on a ready rear LCD. Never change the camera's display mode.
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

[ "$NX7_BOOT" = 1 ] || exit 0
version=$(cat "$D/VERSION" 2>/dev/null)
[ -n "$version" ] || exit 1
attempt=0
while [ "$attempt" -lt 6 ]; do
  monitor=$(busybox timeout 1 "${SEVENH_ST:-/usr/bin/st}" cap capdtm getusr MONITOROUT 2>/dev/null | tr -d '\0')
  case "$monitor" in
    *EVF*) echo "splash_result=SKIPPED_EVF"; exit 0 ;;
    *LCD*)
      mkdir "${SEVENH_SPLASH_MARKER:-/tmp/7hack-splash.done}" 2>/dev/null || exit 0
      SEVENH_SPLASH_VERSION="$version" busybox timeout 5 "$D/bin/7h-popup" --splash "$D/art/startup.rgb" </dev/null || exit 1
      echo "splash_result=SHOWN version=$version"
      exit 0
      ;;
  esac
  attempt=$((attempt + 1))
  sleep 1
done
echo "splash_result=NO_LCD"
