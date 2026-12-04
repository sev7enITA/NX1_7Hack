#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
. "$D/scripts/pref.sh"
ST=${SEVENH_ST:-/usr/bin/st}
"$ST" app nx menu powersave on >/dev/null 2>&1 || true
"$ST" app set power_timer 5 >/dev/null 2>&1 || true
"$ST" app set disp_timer 1 >/dev/null 2>&1 || true
mod_off_record nopoweroff.sh
is_auto || msg "Auto power-off (5m) & display sleep (1m) restored" 3
true
