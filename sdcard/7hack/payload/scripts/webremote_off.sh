#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
kill $(cat /tmp/7hack-httpd.pid 2>/dev/null) 2>/dev/null; rm -f /tmp/7hack-httpd.pid; msg "Web remote stopped" 3
