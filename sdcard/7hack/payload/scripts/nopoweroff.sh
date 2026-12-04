#!/bin/sh
. /opt/usr/7hack/scripts/env.sh; . $D/scripts/pref.sh
# Mod (OFF by default): no automatic power-off and display dimming (for long recordings or time-lapses)
/usr/bin/st app nx menu powersave off >/dev/null 2>&1
/usr/bin/st app set power_timer off >/dev/null 2>&1; /usr/bin/st app set disp_timer off >/dev/null 2>&1
is_auto || msg "Auto power-off & sleep disabled" 2
true
