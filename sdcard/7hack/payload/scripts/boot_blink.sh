#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
# Mod (checkbox): blink the card LED at every power-on
7h-ctl st "app led blink 3" >/dev/null 2>&1
is_auto || msg "Boot LED blink ON" 2
