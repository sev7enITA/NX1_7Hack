#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

menu_settle
is_auto || msg "Starry AF sweeping..." 2
OUT=$("$D/bin/7h-vision" starry-af "${1:-9}" "${2:-40}" "${3:-10}" 2>&1)
echo "$OUT"
POS=$(echo "$OUT" | sed -n 's/.*final_pos=\([0-9-]*\).*/\1/p')
[ -n "$POS" ] || POS=$(echo "$OUT" | sed -n 's/.*best_pos=\([0-9-]*\).*/\1/p')
is_auto || msg "Starry AF locked: pos=${POS:-done}" 4
