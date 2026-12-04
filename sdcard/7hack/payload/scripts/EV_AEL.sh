#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
# +/- held + AEL = stealth recording toggle. Stealth recording: screens off + REC; run it again to stop and switch the screens back on.
if [ -f /tmp/7hack-stealth ]; then
  /usr/bin/st key click rec; sleep 1; /usr/bin/st app bb lcd on; /usr/bin/st app bb evf on; rm -f /tmp/7hack-stealth
else
  busybox killall mod_gui 2>/dev/null; : > /tmp/7hack-stealth
  /usr/bin/st app bb lcd off; /usr/bin/st app bb evf off; sleep 1; /usr/bin/st key click rec
fi
