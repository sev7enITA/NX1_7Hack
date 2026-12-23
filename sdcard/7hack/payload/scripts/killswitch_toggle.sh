#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
# Arm the SD card kill switch ($SD/7hack-off). Once created, re-enable 7Hack by deleting 7hack-off from the SD on a PC/phone.
SD_ROOT=${SEVENH_SD:-$SD}
KS="$SD_ROOT/7hack-off"

case "$1" in
  on)     : > "$KS" && sync && echo "killswitch=on"; exit 0 ;;
  off)    rm -f "$KS" && sync && echo "killswitch=off"; exit 0 ;;
  status) [ -f "$KS" ] && echo "killswitch=on" || echo "killswitch=off"; exit 0 ;;
esac

if [ -f "$KS" ]; then
  if popup_ok "Kill switch is ARMED (7hack-off on SD). Remove it so 7Hack starts normally?" "Remove" "Keep"; then
    rm -f "$KS" && sync && [ ! -e "$KS" ] || { msg "Cannot remove SD kill switch" 4; exit 1; }
    msg "Kill switch removed: 7Hack active" 3
  fi
else
  if popup_ok "Arm SD kill switch? Creates 7hack-off: 7Hack skips boot until you delete 7hack-off from SD on a PC/phone." "Arm OFF" "Cancel"; then
    ( : > "$KS" ) && sync && [ -f "$KS" ] || { msg "Cannot arm SD kill switch" 4; exit 1; }
    msg "Kill switch ARMED: delete 7hack-off on PC/phone to re-enable 7Hack" 5
  fi
fi
