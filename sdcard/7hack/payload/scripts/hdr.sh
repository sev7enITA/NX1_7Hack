#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
# HDR bracket with the camera's own AE bracketing (range set in Samsung menu > AE bracket settings):
# switch drive to bracket, hold the shutter for the burst, put the drive back to single.
B=$(popup_entry "How many bursts (3 frames each)" OK Cancel 1 number) || exit 0
busybox killall mod_gui 2>/dev/null; sleep 1
/usr/bin/st app drive bracket >/dev/null 2>&1; sleep 1
i=0; while [ $i -lt "${B:-1}" ]; do /usr/bin/st key push s1; sleep 1; /usr/bin/st key push s2; sleep 3; /usr/bin/st key release s2; /usr/bin/st key release s1; sleep 2; i=$((i+1)); done
/usr/bin/st app drive single >/dev/null 2>&1
msg "HDR: $B burst(s) taken" 3
