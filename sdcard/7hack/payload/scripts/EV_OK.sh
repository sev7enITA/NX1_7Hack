#!/bin/sh
# Hold the exposure-compensation button (+/-) and press OK -> 7Hack menu (7h-keys; the other ways in: the
# 7Hack button on the screen, a swipe down from the top edge, a two-finger tap, +/- twice)
. /opt/usr/7hack/scripts/env.sh
menu_is_open && exit 0
EFL_ALLOW_SWITCH=1
efl_begin
if [ -x "$D/bin/7h-menu" ] && [ -f "$D/scripts/menu.7hm" ]; then
  "$D/bin/7h-menu" "$D/scripts/menu.7hm" "$D/scripts" 2>>/tmp/7h-menu.log
else
  cd "$D/scripts" && mod_gui "$D/scripts/mod_gui.cfg" 2>>/tmp/7h-menu.log
fi
efl_end
EFL_ALLOW_SWITCH=""
