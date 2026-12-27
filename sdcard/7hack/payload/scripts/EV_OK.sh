#!/bin/sh
# All keyboard and touch menu shortcuts share the same rear-LCD entry point.
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

menu_is_open && exit 0
EFL_NO_SWITCH=1
export EFL_NO_SWITCH
# A timed query skips EVF and display transitions without forcing the panel.
monitor_sure_lcd || exit 0
exec "$D/bin/7h-touch-session" "$D/bin/7h-menu" "$D/scripts/menu.7hm" "$D/scripts" 2>>/tmp/7h-menu.log
