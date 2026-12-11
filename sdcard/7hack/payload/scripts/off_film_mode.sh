#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
. "$D/scripts/pref.sh"
if ! pref_off 0x210; then
  msg "Quick View: could not restore the saved preference" 4
  exit 1
fi
mod_off_record film_mode.sh
is_auto || msg "Saved Quick View preference restored" 3
