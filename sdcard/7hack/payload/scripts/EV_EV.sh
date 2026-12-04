#!/bin/sh
# Press the exposure-compensation button (+/-) twice quickly -> 7Hack menu (7h-keys: EV double press)
. /opt/usr/7hack/scripts/env.sh
pidof 7h-menu mod_gui >/dev/null 2>&1 && exit 0
efl_begin
if [ -x "$D/bin/7h-menu" ] && [ -f "$D/scripts/menu.7hm" ]; then
  "$D/bin/7h-menu" "$D/scripts/menu.7hm" "$D/scripts" 2>>/tmp/7h-menu.log
else
  cd "$D/scripts" && mod_gui "$D/scripts/mod_gui.cfg" 2>>/tmp/7h-menu.log
fi
EFL_LCD=""; EFL_OWN=""
