#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
# Show the 7Hack button now and keep it on at every start (the same as ticking it in Mods)
mkdir -p $D/state $D/scripts/auto; touch $D/state/mods.off
grep -v -x 'onscreen.sh' $D/state/mods.off > $D/state/mods.off.tmp 2>/dev/null; mv -f $D/state/mods.off.tmp $D/state/mods.off
cp $D/scripts/onscreen.sh $D/scripts/auto/onscreen.sh && chmod 0755 $D/scripts/auto/onscreen.sh; sync
sh $D/scripts/onscreen.sh
is_auto || msg "7Hack on-screen button ON" 2
