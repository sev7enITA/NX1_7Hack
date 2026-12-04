#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
# Mod (OFF by default): the key and gesture watcher writes every raw key and touch event to /tmp/7h-keys.log,
# to map keys and the touchscreen on a real camera. Menu > System > "Save logs to SD" copies that log to the
# card; switching this mod off copies it too. The watcher reads the flag only when it starts: start it again,
# unless it already runs with it (7h-keys itself runs this script from auto/ after every start and wake).
mkdir -p $D/state; touch $D/state/keys.debug; sync
grep -q 'debug=1' /tmp/7h-keys.status 2>/dev/null && exit 0
keys_restart
msg "Input debug log ON: every key and touch event is logged. To read it: System > Save logs to SD" 6
