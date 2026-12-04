#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
# Bulb timer: holds the shutter for N seconds. Set mode M and shutter speed BULB on the camera first.
N=$(popup_entry "Bulb seconds (mode M, shutter BULB)" OK Cancel 30 number) || exit 0
[ "$N" -gt 0 ] 2>/dev/null || exit 0
busybox killall mod_gui 2>/dev/null; sleep 1
/usr/bin/st key push s1; sleep 1; /usr/bin/st key push s2; sleep "$N"; /usr/bin/st key release s2; /usr/bin/st key release s1
