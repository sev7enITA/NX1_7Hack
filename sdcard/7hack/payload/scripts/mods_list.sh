#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
L=$(for f in $D/scripts/auto/*.sh; do [ -f "$f" ] && basename "$f" .sh; done | tr '\n' ' ')
msg "Enabled at start: ${L:-none}" 6
