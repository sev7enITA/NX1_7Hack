#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

ROI=${1:-center}
COARSE=${2:-24}
FINE=${3:-5}
menu_settle
msg "Precision CDAF (${ROI})..." 2
OUT=$("$D/bin/7h-vision" precision-af "$ROI" "$COARSE" "$FINE" 2>&1) || {
  echo "$OUT"
  msg "Precision AF failed (need Live View / AF lens)" 4
  exit 1
}
echo "$OUT"
POS=$(echo "$OUT" | sed -n 's/.*best_pos=\([0-9-]*\).*/\1/p')
GAIN=$(echo "$OUT" | sed -n 's/.*gain_pct=\([0-9.+_-]*\).*/\1/p')
msg "AF Locked pos=${POS:-ok} (${GAIN:-+0}%)" 4
