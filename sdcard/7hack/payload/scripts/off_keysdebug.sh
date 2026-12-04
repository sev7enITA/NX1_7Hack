#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
rm -f $D/state/keys.debug; sync
# keep what was logged: the log lives in RAM and is lost at the next cold boot
T=""
if [ -s /tmp/7h-keys.log ]; then
  T=$SD/7hack-logs/$(date +%Y%m%d-%H%M%S)-input
  mkdir -p $T 2>/dev/null && cp /tmp/7h-keys.log /tmp/7h-keys.status $T/ 2>/dev/null; sync
fi
grep -q 'debug=1' /tmp/7h-keys.status 2>/dev/null && keys_restart
is_auto || msg "Input debug log OFF.$( [ -n "$T" ] && [ -f $T/7h-keys.log ] && echo " Log saved to SD: ${T#$SD/}" )" 5
