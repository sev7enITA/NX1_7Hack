#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
# Set the 7Hack telnet password (salted SHA-256 in $D/state/telnet.pw). At least 6 characters.
menu_settle
monitor_sure_lcd || { msg "Switch to rear LCD first (or edit 7hack/telnet_pass.txt on SD)" 5; exit 1; }
efl_begin
PW=$(popup_entry "New telnet password (6+ characters)" OK Cancel "")
RC=$?
efl_end
[ "$RC" = 0 ] || exit 0
[ ${#PW} -ge 6 ] || { msg "Password too short: nothing changed" 4; exit 0; }
mkdir -p $D/state; SALT=$(busybox head -c 12 /dev/urandom | busybox sha256sum | cut -c1-16)
echo "$SALT $(printf '%s%s' "$SALT" "$PW" | busybox sha256sum | cut -d' ' -f1)" > $D/state/telnet.pw.new \
  && chmod 600 $D/state/telnet.pw.new && mv $D/state/telnet.pw.new $D/state/telnet.pw && sync
msg "Telnet password set" 3
