#!/bin/sh
. /opt/usr/7hack/scripts/env.sh; . $D/scripts/pref.sh
rm -f $SD/save_screen_enable.txt; sync
is_auto || msg "Samsung OSD screenshot capture OFF" 2
