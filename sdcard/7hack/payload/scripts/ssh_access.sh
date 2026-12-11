#!/bin/sh
# Private SD opt-in for a key-only SSH session on the existing camera WLAN.
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

sdroot=${SEVENH_SD:-$SD}
marker="$sdroot/7hack-ssh"
pubkeys="$sdroot/7hack/ssh/authorized_keys"
db="$D/bin/dropbear"
dbkey="$D/bin/dropbearkey"
state="$D/state/ssh"
hostkey="$state/host_ed25519"
runtime=${SEVENH_SSH_RUN:-/tmp/7h-ssh}
port=2222
ipcmd=${SEVENH_IP:-/usr/sbin/ip}
[ -x "$ipcmd" ] || ipcmd=$(command -v ip)
iface=${SEVENH_SSH_IFACE:-mlan0}
action=${1:-status}
umask 077

record() {
  printf '%s\n' "$1" > "$runtime/status.$$" && mv -f "$runtime/status.$$" "$runtime/status"
  logdir="$sdroot/7hack/logs"
  mkdir -p "$logdir" &&
    printf '%s\n' "$1" > "$logdir/ssh-access.txt" 2>/dev/null || true
}

listener() {
  pid=$(cat "$runtime/listener.pid" 2>/dev/null)
  case "$pid" in ''|*[!0-9]*) return 1 ;; esac
  case "$(busybox readlink "/proc/$pid/exe" 2>/dev/null)" in
    "$D/bin/dropbear"|"$D/bin/dropbearmulti") kill -0 "$pid" 2>/dev/null ;;
    *) return 1 ;;
  esac
}

wlan_address() {
  "$ipcmd" -4 addr show dev "$iface" 2>/dev/null |
    awk '$1 == "inet" {
      split($2, cidr, "/"); split(cidr[1], byte, ".")
      if (byte[1] == 10 || (byte[1] == 172 && byte[2] >= 16 && byte[2] <= 31) ||
          (byte[1] == 192 && byte[2] == 168)) {print cidr[1]; exit}
    }'
}

listening_on() {
  local_addr=$(printf '%s %s\n' "$1" "$port" | awk '{
    split($1,b,"."); printf "%02X%02X%02X%02X:%04X",b[4],b[3],b[2],b[1],$2
  }')
  inode=$(awk -v addr="$local_addr" '$2 == addr && $4 == "0A" {print $10; exit}' /proc/net/tcp)
  [ -n "$inode" ] || return 1
  for fd in "/proc/$pid/fd/"*; do
    [ "$(busybox readlink "$fd" 2>/dev/null)" = "socket:[$inode]" ] && return 0
  done
  return 1
}

mkdir -p "$runtime" || exit 1
case "$action" in
  status)
    addr=$(wlan_address)
    if [ -z "$addr" ]; then
      status="SSH: no camera Wi-Fi address."
    elif listener && listening_on "$addr"; then
      status="SSH listening locally on $addr port $port."
    else
      status="No SSH listener on $addr:$port. Choose Start SSH."
    fi
    printf '%s\n' "$status"
    msg "$status" 6
    exit 0
    ;;
  stop)
    : > "$runtime/paused" || exit 1
    if listener; then kill "$pid" || exit 1; fi
    record "SSH stopped. Existing sessions close when the camera powers down."
    msg "SSH stopped. No new connections." 3
    exit 0
    ;;
  boot|start) ;;
  *) exit 2 ;;
esac

if [ ! -f "$marker" ]; then
  [ "$action" = boot ] || msg "SSH is disabled. Put 7hack-ssh in the SD root." 4
  exit 1
fi
mkdir "$runtime/starting" 2>/dev/null || exit 0
trap 'rmdir "$runtime/starting" 2>/dev/null' 0
trap 'exit 1' HUP INT TERM
[ "$action" != start ] || rm -f "$runtime/paused"

if [ ! -x "$db" ] || [ ! -x "$dbkey" ]; then
  record 'SSH unavailable: server missing from this SD build.'
  exit 1
fi
mkdir -p "$state" && chmod 700 "$state" || exit 1
# Import only bare Ed25519 public keys. Options, account files and host keys never come from the SD.
if [ ! -s "$pubkeys" ] ||
   ! awk '$1 == "ssh-ed25519" && $2 ~ /^[A-Za-z0-9+\/]+$/ && length($2) == 68 {
     print "permitopen=\"127.0.0.1:8080\"", $1, $2; found=1
   } END {if (!found) exit 1}' "$pubkeys" > "$runtime/keys.$$"; then
  rm -f "$runtime/keys.$$"
  record 'SSH unavailable: add an Ed25519 public key to 7hack/ssh/authorized_keys.'
  exit 1
fi
cat "$runtime/keys.$$" > "$state/authorized_keys" && chmod 600 "$state/authorized_keys" || exit 1
rm -f "$runtime/keys.$$"

addr=$(wlan_address)
if [ -z "$addr" ] && [ "$action" = boot ]; then
  record 'SSH waiting for camera Wi-Fi.'
  elapsed=0
  while [ "$elapsed" -lt 120 ] && [ -f "$marker" ] && [ ! -f "$runtime/paused" ]; do
    sleep 2
    addr=$(wlan_address)
    [ -z "$addr" ] || break
    elapsed=$((elapsed + 2))
  done
fi
[ -f "$marker" ] && [ ! -f "$runtime/paused" ] || exit 1
if [ -z "$addr" ]; then
  record 'SSH inactive: connect the camera to its private Wi-Fi and choose Start SSH.'
  [ "$action" = boot ] || msg "Connect camera Wi-Fi, then choose Start SSH." 5
  exit 1
fi
if listener; then
  if listening_on "$addr"; then
    [ "$action" = boot ] || msg "SSH listening locally on $addr port $port." 5
    exit 0
  fi
  # The camera may have rejoined Wi-Fi on a different IP.
  kill "$pid" || exit 1
  sleep 1
fi
if [ ! -s "$hostkey" ]; then
  "$dbkey" -t ed25519 -f "$hostkey" > "$runtime/keygen.log" 2>&1 ||
    { record 'SSH unavailable: host key generation failed.'; exit 1; }
fi
fingerprint=$("$dbkey" -y -f "$hostkey" 2>/dev/null | sed -n 's/^Fingerprint: //p')
[ -n "$fingerprint" ] || { record 'SSH unavailable: could not read host key.'; exit 1; }

"$db" -F -s -I 900 -p "$addr:$port" -r "$hostkey" -D "$state"   -P "$runtime/listener.pid" > "$runtime/daemon.log" 2>&1 </dev/null &
sleep 1
if ! listener || ! listening_on "$addr"; then
  record "SSH could not bind $addr:$port. $(head -n 1 "$runtime/daemon.log")"
  exit 1
fi
if [ -f "$runtime/paused" ] || [ ! -f "$marker" ]; then
  kill "$pid"
  exit 1
fi
record "$(printf 'SSH root@%s port %s\nHost key %s' "$addr" "$port" "$fingerprint")"
[ "$action" = boot ] || msg "SSH root@$addr port $port" 7
