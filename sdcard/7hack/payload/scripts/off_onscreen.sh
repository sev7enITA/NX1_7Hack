#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
# Hide the 7Hack button now (menu: Mods > 7Hack button, or Display > Clean view). The choice is remembered:
# start.sh does not switch this default mod on again, and auto/onscreen.sh is removed so wake stays clean.
for p in $(find_own_proc "$D/bin/7h-button") $(find_own_proc "$D/bin/onscreen_key"); do kill "$p" 2>/dev/null; done
rm -f $D/scripts/auto/onscreen.sh
mod_off_record onscreen.sh
true
