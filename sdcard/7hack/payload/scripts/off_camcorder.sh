#!/bin/sh
. /opt/usr/7hack/scripts/env.sh; . $D/scripts/pref.sh
busybox killall -INT shutter_to_rec 2>/dev/null; sleep 1
# make sure the shutter is never left masked
echo 0x00000000 > /sys/devices/platform/d5keys-polled/keymask 2>/dev/null
is_auto || msg "Camcorder keys OFF" 2
true
