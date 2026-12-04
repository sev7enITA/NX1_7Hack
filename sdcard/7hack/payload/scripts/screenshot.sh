#!/bin/sh
. /opt/usr/7hack/scripts/env.sh; . $D/scripts/pref.sh
# Mod (OFF by default): Samsung's own screenshot function (OSD####.jpg on the card), enabled by a file on the SD
[ -f $SD/save_screen_enable.txt ] || { : > $SD/save_screen_enable.txt; sync; }
is_auto || msg "Samsung OSD screenshot capture ON" 2
