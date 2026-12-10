#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
ST_CMD=${SEVENH_ST:-/usr/bin/st}
# Always restore screens if stealth recording is active; require opt-in flag (state/stealth_key.on) before blanking.
if [ -f /tmp/7hack-stealth ]; then
  "$ST_CMD" key click rec >/dev/null 2>&1 || true
  sleep 1
  "$ST_CMD" app bb lcd on >/dev/null 2>&1 || true
  "$ST_CMD" app bb evf on >/dev/null 2>&1 || true
  rm -f /tmp/7hack-stealth
  msg "Stealth OFF: LCD restored" 2
  exit 0
fi
case "$(cat "$D/VERSION" 2>/dev/null)" in *-beta.*) exit 0 ;; esac
if menu_is_open || [ ! -f "$D/state/stealth_key.on" ]; then
  menu_is_open || msg "Stealth REC: use Movie > Stealth REC Toggle" 2
  exit 0
fi
busybox killall mod_gui 2>/dev/null || true
: > /tmp/7hack-stealth
"$ST_CMD" app bb lcd off >/dev/null 2>&1 || true
"$ST_CMD" app bb evf off >/dev/null 2>&1 || true
sleep 1
"$ST_CMD" key click rec >/dev/null 2>&1 || true
