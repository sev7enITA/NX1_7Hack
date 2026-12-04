#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
# Advanced time-lapse (upstream mod_lapse): photo or video lapse, start delay, LCD blackout, EV smoothing (deflicker).
pidof mod_lapse >/dev/null 2>&1 && exit 0
busybox killall mod_gui 2>/dev/null
cd /tmp && mod_lapse gui
