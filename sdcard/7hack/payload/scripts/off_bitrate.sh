#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
# The mod was switched off in the menu: stock caps in memory. The saved profile is forgotten, so switching the
# mod on again starts from the NX-KS2 values.
/bin/sh $D/scripts/bitrate.sh stock >/dev/null 2>&1
rm -f $D/state/bitrate.conf; sync
is_auto || msg "Video bitrates restored to stock" 2
