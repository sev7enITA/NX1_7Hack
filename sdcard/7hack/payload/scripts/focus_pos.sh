#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
pos=$(7h-ctl focus pos 2>/dev/null) || pos=
case "$pos" in ''|*[!0-9]*) msg "Focus position unavailable" 3; exit 1;; esac
msg "Focus position: $pos" 4
