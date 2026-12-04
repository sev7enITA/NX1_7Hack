#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

menu_settle
OUT=$("$D/bin/7h-vision" ettr 2>&1)
RC=$?
echo "$OUT"
if [ "$RC" = 0 ]; then
  EV=$(echo "$OUT" | sed -n 's/.*ettr_ev=\([^ ]*\).*/\1/p')
  P99=$(echo "$OUT" | sed -n 's/.*p99_5=\([^ ]*\).*/\1/p')
  HI=$(echo "$OUT" | sed -n 's/.*clip_pct=\([^ ]*\).*/\1/p')
  msg "ETTR meter: dial ${EV:-0} EV (p99.5=${P99:-?}, clip=${HI:-?}%)" 5
else
  msg "ETTR: live-view frame unavailable" 4
fi
