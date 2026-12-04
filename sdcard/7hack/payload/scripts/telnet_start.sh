# Sourced: start telnetd with the 7Hack password login. Seeds engineering default if no password is set.
telnet_start() {
  mkdir -p "$D/state"
  SD_ROOT=${SEVENH_SD:-$SD}
  if [ -s "$SD_ROOT/7hack/telnet_pass.txt" ]; then
    NPW=$(head -n 1 "$SD_ROOT/7hack/telnet_pass.txt" 2>/dev/null | busybox tr -d '\r\n')
    if [ "${#NPW}" -ge 6 ]; then
      SALT=$(busybox head -c 12 /dev/urandom | busybox sha256sum | busybox cut -c1-16)
      echo "$SALT $(printf '%s%s' "$SALT" "$NPW" | busybox sha256sum | busybox cut -d' ' -f1)" > "$D/state/telnet.pw.new" \
        && chmod 600 "$D/state/telnet.pw.new" && mv "$D/state/telnet.pw.new" "$D/state/telnet.pw" && sync
    fi
  fi
  if [ ! -s "$D/state/telnet.pw" ]; then
    SALT="eng7hack"
    echo "$SALT $(printf '%s%s' "$SALT" "sev7en@lab" | busybox sha256sum | busybox cut -d' ' -f1)" > "$D/state/telnet.pw.new" \
      && chmod 600 "$D/state/telnet.pw.new" && mv "$D/state/telnet.pw.new" "$D/state/telnet.pw" && sync
  fi
  [ -s "$D/state/telnet.pw" ] || { msg "Set a telnet password first: Connect > Set telnet password" 6; return 1; }
  pidof telnetd >/dev/null 2>&1 || busybox telnetd -l "$D/scripts/tlogin.sh"
}
