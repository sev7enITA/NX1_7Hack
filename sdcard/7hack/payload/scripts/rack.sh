#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
# Rack focus A -> B at the chosen speed (1 slow - 255 fast), for video. Set A and B first.
[ -f $D/state/focus.A ] && [ -f $D/state/focus.B ] || { msg "Set focus A and focus B first" 4; exit 0; }
S=$(popup_entry "Rack speed 1-255" OK Cancel 20 number) || exit 0
busybox killall mod_gui 2>/dev/null
sh $D/scripts/focus_mem.sh go A 255; sleep 2
P=$(7h-ctl focus pos); 7h-ctl focus move $(( $(cat $D/state/focus.B) - P )) "${S:-20}"
