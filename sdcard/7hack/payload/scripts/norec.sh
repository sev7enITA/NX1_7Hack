#!/bin/sh
. /opt/usr/7hack/scripts/env.sh; . $D/scripts/pref.sh
# Mod (ON by default): no 29:59 video limit - service pref APPPREF_B_DISABLE_MOVIE_REC_LIMIT 0x306d (NX-KS2 used the same)
pref_on 0x306d 1
is_auto || msg "No 29:59 recording limit ON" 2
