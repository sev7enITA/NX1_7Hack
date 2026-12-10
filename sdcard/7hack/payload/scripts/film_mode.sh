#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
. "$D/scripts/pref.sh"
if ! pref_on 0x210 0; then
  msg "Quick View: could not verify the preference" 4
  exit 1
fi
mod_off_clear film_mode.sh
is_auto || msg "Quick View disabled" 3
