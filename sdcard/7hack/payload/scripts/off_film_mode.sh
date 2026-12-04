#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
. "$D/scripts/pref.sh"

pref_off 0x210
"${SEVENH_ST:-/usr/bin/st}" cap capdtm setusr 49 0x0310001 >/dev/null 2>&1 || true
rm -f "$D/state/film.roll"
mod_off_record film_mode.sh
echo "film_mode=off"
is_auto || msg "Film Mode OFF: Q-View restored" 3
