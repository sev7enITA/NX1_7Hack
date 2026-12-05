#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
ST_CMD=${SEVENH_ST:-/usr/bin/st}
# Stealth recording: screens off + REC; run it again to stop and switch the screens back on.
if [ -f /tmp/7hack-stealth ]; then
  "$ST_CMD" key click rec >/dev/null 2>&1 || true
  sleep 1
  "$ST_CMD" app bb lcd on >/dev/null 2>&1 || true
  "$ST_CMD" app bb evf on >/dev/null 2>&1 || true
  rm -f /tmp/7hack-stealth
  msg "Stealth OFF: LCD/EVF restored" 2
else
  busybox killall mod_gui 2>/dev/null || true
  : > /tmp/7hack-stealth
  "$ST_CMD" app bb lcd off >/dev/null 2>&1 || true
  "$ST_CMD" app bb evf off >/dev/null 2>&1 || true
  sleep 1
  "$ST_CMD" key click rec >/dev/null 2>&1 || true
fi
