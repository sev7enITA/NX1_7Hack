#!/bin/sh
. /opt/usr/7hack/scripts/env.sh; . $D/scripts/pref.sh
# Mod (OFF by default): camcorder keys - full shutter press = start/stop REC, half press = OK (upstream shutter_to_rec)
pidof shutter_to_rec >/dev/null 2>&1 || busybox setsid $D/bin/shutter_to_rec >/dev/null 2>&1 < /dev/null &
is_auto || msg "Camcorder keys ON (shutter = REC)" 2
