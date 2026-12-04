#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
# Web remote on port 8080 (phone/Mac browser): default engineering auth 7hack / sev7en@lab (override via menu or SD 7hack/webremote_pass.txt).
SD_ROOT=${SEVENH_SD:-$SD}
mkdir -p "$D/state"
if [ -s "$SD_ROOT/7hack/webremote_pass.txt" ]; then
  NPW=$(head -n 1 "$SD_ROOT/7hack/webremote_pass.txt" 2>/dev/null | busybox tr -d '\r\n')
  if [ "${#NPW}" -ge 6 ]; then
    H=$(busybox httpd -m "$NPW" 2>/dev/null)
    if [ -n "$H" ]; then
      printf 'A:*\n/:7hack:%s\n' "$H" > "$D/state/httpd.conf.new" && chmod 600 "$D/state/httpd.conf.new" && mv "$D/state/httpd.conf.new" "$D/state/httpd.conf" && sync
    fi
  fi
fi
if [ ! -s "$D/state/httpd.conf" ]; then
  H=$(busybox httpd -m "sev7en@lab" 2>/dev/null)
  if [ -n "$H" ]; then
    printf 'A:*\n/:7hack:%s\n' "$H" > "$D/state/httpd.conf.new" && chmod 600 "$D/state/httpd.conf.new" && mv "$D/state/httpd.conf.new" "$D/state/httpd.conf" && sync
  fi
fi
[ -s "$D/state/httpd.conf" ] || { msg "Set a web remote password first: Connect > Set web remote password" 6; exit 0; }
chmod 755 "$D/www/cgi-bin/7h" 2>/dev/null
kill $(cat /tmp/7hack-httpd.pid 2>/dev/null) 2>/dev/null
busybox setsid busybox httpd -f -p 8080 -h "$D/www" -c "$D/state/httpd.conf" >/dev/null 2>&1 < /dev/null &
echo $! > /tmp/7hack-httpd.pid
IP=$(net_ip)
mkdir -p "$SD_ROOT/7hack/logs"
{ date 2>/dev/null || true; echo "ip=${IP:-none}"; } > "$SD_ROOT/7hack/logs/webremote_ip.txt" 2>/dev/null || true
mod_off_clear webremote.sh
sync 2>/dev/null || true
is_auto || msg "Web Studio: http://${IP:-no Wi-Fi}:8080 (7hack / sev7en@lab)" 10
