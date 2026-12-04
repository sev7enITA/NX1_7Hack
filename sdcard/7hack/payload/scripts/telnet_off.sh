#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
busybox killall telnetd 2>/dev/null; msg "Telnet stopped" 3
