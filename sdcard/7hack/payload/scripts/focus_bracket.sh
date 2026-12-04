#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
N=$(popup_entry "Shots" OK Cancel 10 number) || exit 0
STEP=$(popup_entry "Focus step" OK Cancel 20 number) || exit 0
7h-ctl bracket-focus "$N" "$STEP"; rc=$?
if [ $rc = 0 ]; then msg "Focus bracket done: $N shots, AF mode restored" 3
elif [ $rc = 2 ]; then msg "Focus bracket done: $N shots. Set the AF mode back on the camera (it is in MF)" 6
else msg "Focus bracket failed (code $rc)" 4; fi
