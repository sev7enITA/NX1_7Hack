#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

# Cinema S-curve smooth rack focus A -> B
FA="$D/state/focus.A"
FB="$D/state/focus.B"
[ -f "$FA" ] && [ -f "$FB" ] || { msg "Set Focus A and Focus B first" 4; exit 1; }
PA=$(cat "$FA" 2>/dev/null)
PB=$(cat "$FB" 2>/dev/null)
[ -n "$PA" ] && [ -n "$PB" ] || { msg "Invalid Focus A/B presets" 4; exit 1; }

DUR=${1:-2500}
CUR=$("$D/bin/7h-ctl" focus pos 2>/dev/null)
if [ -n "$CUR" ] && [ "$CUR" != "-1" ] && [ "$CUR" != "$PA" ]; then
  "$D/bin/7h-ctl" focus move $((PA - CUR)) 160 >/dev/null 2>&1
  [ -n "$SEVENH_FAST_TEST" ] || sleep 1
fi
OUT=$("$D/bin/7h-ctl" rack-ease "$PB" "$DUR" 18 2>&1) || {
  echo "$OUT"
  msg "Cinema Rack failed" 4
  exit 1
}
echo "$OUT"
msg "Cinema Rack A->B complete (${DUR}ms)" 3
