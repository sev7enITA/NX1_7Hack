#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

menu_settle
if ! OUT=$("$D/bin/7h-vision" ettr 2>&1); then
  echo "$OUT"
  msg "ETTR: live-view frame unavailable" 4
  exit 1
fi
echo "$OUT"
CLICKS=$(printf '%s\n' "$OUT" | sed -n 's/.*ev_thirds=\([+-][0-9][0-9]*\) .*/\1/p')
if [ -z "$CLICKS" ]; then
  msg "ETTR: could not read the exposure estimate" 4
  exit 1
fi
msg "ETTR estimate: adjust $CLICKS clicks (1/3 EV each)" 5
