#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
rm -f "$D/scripts/auto/boot_blink.sh"
mod_off_record boot_blink.sh
is_auto || msg "Boot LED blink OFF" 2
true
