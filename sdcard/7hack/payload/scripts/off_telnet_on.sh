#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
killall telnetd 2>/dev/null; busybox killall telnetd 2>/dev/null
is_auto || msg "Telnet boot autostart OFF" 2
true
