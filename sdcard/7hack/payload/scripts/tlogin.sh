#!/bin/sh
# telnetd login program (busybox telnetd -l): asks the 7Hack telnet password before giving a root shell.
# The camera's own root account has no password (Samsung rootfs, read-only), so 7Hack checks its own:
# a salted SHA-256 in $D/state/telnet.pw, set from the menu (Connect > Set telnet password).
D=${SEVENH_D:-/opt/usr/7hack}; BB=${BB:-$D/bin/busybox}
P=$D/state/telnet.pw
if [ ! -s "$P" ]; then echo "7Hack: no telnet password set (camera menu: Connect > Set telnet password)"; exit 1; fi
read -r SALT HASH < "$P"
printf '7Hack password: '; stty -echo 2>/dev/null; read -r PW; stty echo 2>/dev/null; echo
H=$(printf '%s%s' "$SALT" "$PW" | $BB sha256sum | $BB cut -d' ' -f1)
if [ -n "$HASH" ] && [ "$H" = "$HASH" ]; then exec ${SHELL_AFTER_LOGIN:-/bin/bash} -l; fi
sleep 3; echo "denied"; exit 1
