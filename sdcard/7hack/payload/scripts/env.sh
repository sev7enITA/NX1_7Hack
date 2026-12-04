# Common environment for 7Hack menu scripts (installed under /opt/usr/7hack). SEVENH_D overrides the folder (tests).
D=${SEVENH_D:-/opt/usr/7hack}
export PATH=$D/bin:$D/scripts:$PATH
SD=/opt/storage/sdcard
# Display environment (DISPLAY, ELM_PROFILE...) as the camera app has it, if we were started without it
if [ -z "$DISPLAY" ] && [ -f /run/tizen-mobile-env ]; then set -a; . /run/tizen-mobile-env; set +a; fi
[ -n "$DISPLAY" ] || export DISPLAY=:0 ELM_PROFILE=mobile EVAS_FONT_DPI=72 XDG_CACHE_HOME=/tmp/.cache
# The stock rootfs lacks some tools (pidof, awk, ...): use the bundled busybox for them.
awk()     { busybox awk "$@"; }
pidof()   { busybox pidof "$@"; }
killall() { busybox killall "$@"; }
df()      { busybox df "$@"; }
sed()     { busybox sed "$@"; }
tr()      { busybox tr "$@"; }
cut()     { busybox cut "$@"; }
wc()      { busybox wc "$@"; }
# EFL windows (popups, mod_gui) must be drawn on the rear screen: with the EVF active they can crash
# (upstream, NX-KS2). The display is switched only when the EVF is really the monitor (NX-KS2 does the
# same): a display switch right after a cold boot is the suspect of the "black screen" seen with 0.6.0.
# EFL_NO_SWITCH=1 (the start-up splash) never switches: with the EVF active that popup simply does not show.
# Inside the menu EFL_LCD is set, so nested popups do not switch the display back and forth.
# Note: Samsung /usr/bin/st emits a leading NUL byte that truncates $() in bash/ash unless stripped with tr -d '\0'.
monitor_is_lcd()   { case "$(${SEVENH_ST:-/usr/bin/st} cap capdtm getusr MONITOROUT 2>/dev/null | tr -d '\0')" in *EVF*) return 1;; esac; return 0; }
monitor_sure_lcd() { case "$(${SEVENH_ST:-/usr/bin/st} cap capdtm getusr MONITOROUT 2>/dev/null | tr -d '\0')" in *LCD*) return 0;; esac; return 1; }
menu_settle() { [ -n "$SEVENH_FAST_TEST" ] || busybox sleep 0.7 2>/dev/null || sleep 1; }
is_auto() {
  [ -n "$NX7_BOOT" ] && return 0
  case "$(tr '\0' ' ' < "/proc/$PPID/cmdline" 2>/dev/null)" in *start.sh*) return 0;; esac
  return 1
}
efl_begin() {
  [ -n "$EFL_LCD" ] && return 0
  if [ -z "$EFL_NO_SWITCH" ] && ! monitor_is_lcd; then /usr/bin/st app disp lcd >/dev/null 2>&1; EFL_OWN=1; sleep 1; fi
  EFL_LCD=1; export EFL_LCD
}
efl_end()   { [ -n "$EFL_OWN" ] && /usr/bin/st app disp auto >/dev/null 2>&1; EFL_OWN=""; EFL_LCD=""; }
net_ip() {
  IP_CMD=${SEVENH_IP:-/usr/sbin/ip}
  for ifc in mlan0 wlan0 uap0 usb0; do
    IP_FOUND=$("$IP_CMD" -4 addr show "$ifc" 2>/dev/null | sed -n 's/.*inet \([0-9.]*\).*/\1/p' | head -n 1)
    [ -n "$IP_FOUND" ] && { echo "$IP_FOUND"; return 0; }
  done
  IP_FOUND=$("$IP_CMD" -4 addr 2>/dev/null | sed -n 's/.*inet \([0-9.]*\).*/\1/p' | grep -v '^127\.' | head -n 1)
  [ -n "$IP_FOUND" ] || IP_FOUND=$(busybox ip -4 addr 2>/dev/null | sed -n 's/.*inet \([0-9.]*\).*/\1/p' | grep -v '^127\.' | head -n 1)
  echo "$IP_FOUND"
}
msg() {
  efl_begin
  if [ -x "$D/bin/7h-popup" ]; then
    7h-popup "$1" "${2:-4}" >/dev/null 2>>/tmp/7h-popup.log || popup_timeout "$1" "${2:-4}" >/dev/null 2>&1 || true
  else
    popup_timeout "$1" "${2:-4}" >/dev/null 2>&1
  fi
  efl_end
}
# mod_off_record <script>: the user switched a mod off in the menu. The mods that are on by default
# (scripts/defaults) are switched on again by start.sh at every start unless their name is in state/mods.off.
mod_off_record() {
  mkdir -p $D/state; touch $D/state/mods.off
  grep -qx "$1" $D/state/mods.off || { echo "$1" >> $D/state/mods.off; sync; }
  true
}
mod_off_clear() {
  [ -f $D/state/mods.off ] || return 0
  grep -v -x "$1" $D/state/mods.off > $D/state/mods.off.tmp 2>/dev/null || : > $D/state/mods.off.tmp
  mv -f $D/state/mods.off.tmp $D/state/mods.off; sync; true
}
# find_own_proc <pattern>: return PIDs matching a cmdline pattern (avoids colliding with NX-KS2's onscreen_key).
find_own_proc() {
  for p in /proc/[0-9]*; do
    [ -r "$p/cmdline" ] || continue
    case "$(tr '\0' ' ' < "$p/cmdline" 2>/dev/null)" in *"$1"*) echo "${p##*/}" ;; esac
  done
}
# keys_restart: start the key and gesture watcher again (it reads its option files only when it starts).
keys_restart() {
  pidof 7h-keys >/dev/null 2>&1 && {
    killall 7h-keys; i=0
    while pidof 7h-keys >/dev/null 2>&1 && [ $i -lt 30 ]; do busybox sleep 0.1; i=$((i+1)); done
  }
  rm -f /tmp/7hack-keyscan.pid /tmp/7h-keys.pid
  /bin/sh $D/init "${1:-menu}"
}
