#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
# Mod (ON by default): start-up popup showing that 7Hack is active, plus a card-LED blink.
# 7h-keys runs the auto/ scripts at its start and after every wake: show the popup once per cold boot only
# (/tmp is empty again after every cold boot). The display is never switched for it (EFL_NO_SWITCH).
mod_off_clear splash.sh
[ -f /tmp/7hack-splash.done ] && exit 0
: > /tmp/7hack-splash.done
7h-ctl st "app led blink 2" >/dev/null 2>&1
EFL_NO_SWITCH=1 msg "7Hack $(cat $D/VERSION) active. Menu: swipe down from the top edge, tap the 7Hack button, or press +/- twice" 4
