#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
. "$D/scripts/pref.sh"

case "$1" in
  help)
    msg "Samsung MENU > Shooting > Picture Wizard. Turn Smart Filter off. Compare Standard and Classic in the live view." 7
    exit 0
    ;;
  sample) ;;
  *) exit 2 ;;
esac

PREFMAN=$(command -v prefman)
[ -x "$PREFMAN" ] || { msg "Samsung preferences are unavailable" 3; exit 1; }
prefman() { busybox timeout 2 "$PREFMAN" "$@"; }

pw=$(pref_read 0x3a4) || { msg "Could not read the active Samsung Picture Wizard style" 4; exit 1; }
sf=$(pref_read 0x3a0) || sf=unavailable
af=$(pref_read 0x64c) || af=unavailable
logdir="${SEVENH_SD:-$SD}/7hack/logs"
mkdir -p "$logdir" &&
  printf '%s pw_type=%s smart_filter=%s af_lamp=%s\n' "$(date '+%Y-%m-%d %H:%M:%S')" "$pw" "$sf" "$af" >> "$logdir/samsung-look.log" ||
  { msg "Could not save Samsung Look log to SD" 4; exit 1; }
msg "Samsung style recorded. See samsung-look.log on the SD." 3
