#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

# Smart A -> B focus bracket + in-camera 3x3 Laplacian Focus Merge
FA="$D/state/focus.A"
FB="$D/state/focus.B"
[ -f "$FA" ] && [ -f "$FB" ] || { msg "Set Focus A and Focus B first" 4; exit 1; }
PA=$(cat "$FA" 2>/dev/null)
PB=$(cat "$FB" 2>/dev/null)
N=${1:-7}

menu_settle
arm_shutter_or_countdown "Smart Stack A->B ($N)" 30 || exit 0
if [ "$ARMED_TRIGGER" = "shutter" ] && [ -z "$SEVENH_FAST_TEST" ]; then
  busybox sleep 1.0 2>/dev/null || sleep 1
fi
msg "Smart Stack A->B ($N shots)..." 3
"$D/bin/7h-ctl" bracket-ab "$PA" "$PB" "$N" 350 >/dev/null 2>&1 || {
  msg "Focus bracket A->B failed" 4
  exit 1
}
exec "$D/scripts/focus_merge.sh" "$N"
