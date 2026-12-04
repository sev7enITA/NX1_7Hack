#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
# Mod (ON by default): a "7Hack" touch button on the live view, like NX-KS2's [NX-KS] button.
# Tap it = 7Hack menu. Hold it 5 s = hide it until the next power-on.
# Shown only while the rear screen is the monitor: an EFL window with the EVF active can crash (upstream).
mod_off_clear onscreen.sh
monitor_sure_lcd || exit 0
[ -n "$(find_own_proc "$D/bin/7h-button")" ] && exit 0
[ -n "$(find_own_proc "$D/bin/onscreen_key")" ] && exit 0
if [ -x "$D/bin/7h-button" ]; then
  busybox setsid "$D/bin/7h-button" "7Hack" "$D/scripts/TOUCH_SWIPE.sh" ${ONSCREEN_XY:-552 44} 152 48 >/dev/null 2>&1 < /dev/null &
else
  busybox setsid "$D/bin/onscreen_key" "7Hack" "; /bin/sh $D/scripts/TOUCH_SWIPE.sh &" ${ONSCREEN_XY:-540 44} 164 62 >/dev/null 2>&1 < /dev/null &
fi
exit 0
