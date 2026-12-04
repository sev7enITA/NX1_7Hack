#!/bin/sh
. /opt/usr/7hack/scripts/env.sh; . $D/scripts/pref.sh
rm -f $D/state/keyscan.bbaf; sync
keys_restart
is_auto || msg "Back-button AF OFF" 2
