#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
# Password of the web remote (user "7hack"), stored MD5-crypt in state/httpd.conf
menu_settle
monitor_sure_lcd || { msg "Switch to rear LCD first before password entry" 5; exit 1; }
efl_begin
PW=$(popup_entry "Web remote password (6+ characters)" OK Cancel "")
RC=$?
efl_end
[ "$RC" = 0 ] || exit 0
[ ${#PW} -ge 6 ] || { msg "Password too short: nothing changed" 4; exit 0; }
H=$(busybox httpd -m "$PW") || { msg "Could not set the password" 4; exit 0; }
mkdir -p $D/state; printf 'A:*\n/:7hack:%s\n' "$H" > $D/state/httpd.conf.new && chmod 600 $D/state/httpd.conf.new \
  && mv $D/state/httpd.conf.new $D/state/httpd.conf && sync && msg "Web remote password set (user: 7hack)" 4
