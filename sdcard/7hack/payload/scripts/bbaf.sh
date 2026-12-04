#!/bin/sh
. /opt/usr/7hack/scripts/env.sh; . $D/scripts/pref.sh
# Mod (OFF by default): back-button AF - AF-ON focuses, half press does not (keyscan bbaf). Active immediately.
[ -f $D/state/keyscan.bbaf ] && exit 0
mkdir -p $D/state; : > $D/state/keyscan.bbaf; sync
keys_restart
is_auto || msg "Back-button AF ON (AF-ON focuses)" 3
