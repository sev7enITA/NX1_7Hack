#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
# display.sh <lcd|evf> <on|off|video|osd> [seconds]  - runtime only (st app bb), touch keeps working
case "$1" in lcd|evf) ;; *) exit 1;; esac
case "$2" in on|off|video|osd) ;; *) exit 1;; esac
st app bb "$1" "$2" >/dev/null 2>&1
if [ -n "$3" ]; then sleep "$3"; st app bb "$1" on >/dev/null 2>&1; fi
