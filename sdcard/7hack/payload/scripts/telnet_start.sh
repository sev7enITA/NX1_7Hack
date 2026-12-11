# Sourced by the manual lab launcher. There is deliberately no shared initial password.
telnet_start() {
  SD_ROOT=${SEVENH_SD:-$SD}
  [ -f "$SD_ROOT/7hack-lab-telnet" ] || {
    msg "Lab Telnet needs the 7hack-lab-telnet marker." 5; return 1;
  }
  NPW=$(head -n 1 "$SD_ROOT/7hack/telnet_pass.txt" 2>/dev/null | busybox tr -d '\r\n')
  if [ "${#NPW}" -lt 16 ] || [ "$NPW" = 'sev7en@lab' ]; then
    msg "Set a unique 16+ character password in 7hack/telnet_pass.txt." 6
    return 1
  fi
  IP=$("${SEVENH_IP:-/usr/sbin/ip}" -4 addr show dev mlan0 2>/dev/null | awk '$1=="inet" {
    split($2,a,"/"); split(a[1],b,".");
    if (b[1]==10 || (b[1]==172 && b[2]>=16 && b[2]<=31) || (b[1]==192 && b[2]==168)) {print a[1]; exit}
  }')
  [ -n "$IP" ] || { msg "Join a private Wi-Fi network first." 4; return 1; }
  runtime=/tmp/7h-telnet-lab
  umask 077
  mkdir -p "$D/state" "$runtime" || return 1
  pid=$(cat "$runtime/pid" 2>/dev/null)
  case "$pid" in
    ''|*[!0-9]*) ;;
    *) kill -0 "$pid" 2>/dev/null && { msg "Lab Telnet is already active." 3; return 1; } ;;
  esac
  SALT=$(busybox head -c 16 /dev/urandom | busybox sha256sum | cut -c1-32)
  HASH=$(printf '%s%s' "$SALT" "$NPW" | busybox sha256sum | cut -d ' ' -f1)
  [ -n "$HASH" ] &&
    printf '%s %s\n' "$SALT" "$HASH" > "$D/state/telnet.pw.new" &&
    mv "$D/state/telnet.pw.new" "$D/state/telnet.pw" || return 1
  mkdir "$runtime/starting" 2>/dev/null || return 1
  "$D/bin/busybox" telnetd -F -b "$IP:2323" -l "$D/scripts/tlogin.sh"     > "$runtime/daemon.log" 2>&1 </dev/null &
  pid=$!
  printf '%s\n' "$pid" > "$runtime/pid"
  sleep 1
  rmdir "$runtime/starting"
  kill -0 "$pid" 2>/dev/null || { msg "Lab Telnet could not bind." 4; return 1; }
  msg "Lab Telnet $IP port 2323 (clear text)" 6
}
