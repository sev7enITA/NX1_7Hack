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
  if [ -n "$EFL_ALLOW_SWITCH" ] && [ -z "$EFL_NO_SWITCH" ] && ! monitor_is_lcd; then
    /usr/bin/st app disp lcd >/dev/null 2>&1; EFL_OWN=1; sleep 1
  fi
  EFL_LCD=1; export EFL_LCD
}
efl_end()   { [ -n "$EFL_OWN" ] && /usr/bin/st app disp auto >/dev/null 2>&1; EFL_OWN=""; EFL_LCD=""; }
menu_is_open() {
  if pidof mod_gui >/dev/null 2>&1; then return 0; fi
  if [ -r /tmp/7h-menu.pid ]; then
    MPID=$(tr -cd '0-9' < /tmp/7h-menu.pid 2>/dev/null)
    if [ -n "$MPID" ] && kill -0 "$MPID" 2>/dev/null; then
      case "$(cat "/proc/$MPID/comm" 2>/dev/null)" in
        7h-menu*) return 0 ;;
      esac
    fi
    rm -f /tmp/7h-menu.pid 2>/dev/null || true
  fi
  return 1
}
busy_file_path() { echo "${SEVENH_BUSY_FILE:-/tmp/7h-busy}"; }
busy_write() {
  BF=$(busy_file_path)
  BFT="${BF}.tmp.$$"
  cat > "$BFT" <<EOF
PID=${1:-$$}
PGID=${2:-$$}
START=${3:-$(date +%s 2>/dev/null || echo 0)}
LABEL=${4:-7Hack Job}
STAGE=${5:-Running...}
EOF
  mv -f "$BFT" "$BF"
}
busy_stage() {
  BF=$(busy_file_path)
  [ -r "$BF" ] || return 0
  BPID=$(sed -n 's/^PID=//p' "$BF" 2>/dev/null | head -n 1)
  BPGID=$(sed -n 's/^PGID=//p' "$BF" 2>/dev/null | head -n 1)
  BSTART=$(sed -n 's/^START=//p' "$BF" 2>/dev/null | head -n 1)
  BLBL=$(sed -n 's/^LABEL=//p' "$BF" 2>/dev/null | head -n 1)
  if [ -z "$BPID" ] || ! kill -0 "$BPID" 2>/dev/null; then
    rm -f "$BF"
    return 0
  fi
  busy_write "$BPID" "${BPGID:-$BPID}" "${BSTART:-0}" "${BLBL:-7Hack Job}" "${1:-Running...}"
}
busy_guard() {
  BF=$(busy_file_path)
  [ -r "$BF" ] || return 0
  BPID=$(sed -n 's/^PID=//p' "$BF" 2>/dev/null | head -n 1)
  BSTART=$(sed -n 's/^START=//p' "$BF" 2>/dev/null | head -n 1)
  BLBL=$(sed -n 's/^LABEL=//p' "$BF" 2>/dev/null | head -n 1)
  if [ -z "$BPID" ] || ! kill -0 "$BPID" 2>/dev/null; then
    rm -f "$BF"
    return 0
  fi
  [ "$BPID" = "$$" ] && return 0
  NOW=$(date +%s 2>/dev/null || echo 0)
  EL=0
  [ "${NOW:-0}" -ge "${BSTART:-0}" ] 2>/dev/null && EL=$((NOW - BSTART))
  msg "Busy: ${BLBL:-$1} (${EL}s). Menu > Stop Active Job" 4
  return 1
}
busy_watch_start() {
  BW_LBL=${1:-7Hack Job}
  BW_STG=${2:-Running...}
  BF=$(busy_file_path)
  NOW=$(date +%s 2>/dev/null || echo 0)
  if [ -r "$BF" ]; then
    CUR_PID=$(sed -n 's/^PID=//p' "$BF" 2>/dev/null | head -n 1)
    CUR_PGID=$(sed -n 's/^PGID=//p' "$BF" 2>/dev/null | head -n 1)
    CUR_START=$(sed -n 's/^START=//p' "$BF" 2>/dev/null | head -n 1)
    if [ "$CUR_PID" = "$$" ] && kill -0 "$CUR_PID" 2>/dev/null; then
      busy_write "$$" "${CUR_PGID:-$$}" "${CUR_START:-$NOW}" "$BW_LBL" "$BW_STG"
    elif [ -z "$CUR_PID" ] || ! kill -0 "$CUR_PID" 2>/dev/null; then
      busy_write "$$" "$$" "$NOW" "$BW_LBL" "$BW_STG"
    fi
  else
    busy_write "$$" "$$" "$NOW" "$BW_LBL" "$BW_STG"
  fi
  if [ -z "$SEVENH_FAST_TEST" ] && [ -z "$NX7_TEST_MSG" ] && [ -x "$D/bin/7h-popup" ] && monitor_sure_lcd; then
    PPID_F=/tmp/7h-busy-pill.pid
    OLDP=$(cat "$PPID_F" 2>/dev/null || true)
    if [ -z "$OLDP" ] || ! kill -0 "$OLDP" 2>/dev/null; then
      busybox setsid "$D/bin/7h-popup" --busy "$BF" >/dev/null 2>>/tmp/7h-popup.log </dev/null &
      echo "$!" > "$PPID_F"
    fi
  fi
}
busy_watch_stop() {
  PPID_F=/tmp/7h-busy-pill.pid
  if [ -r "$PPID_F" ]; then
    OLDP=$(cat "$PPID_F" 2>/dev/null || true)
    [ -n "$OLDP" ] && kill "$OLDP" 2>/dev/null || true
    rm -f "$PPID_F"
  fi
  BF=$(busy_file_path)
  if [ -r "$BF" ]; then
    BPID=$(sed -n 's/^PID=//p' "$BF" 2>/dev/null | head -n 1)
    if [ "$BPID" = "$$" ] || [ -z "$BPID" ] || ! kill -0 "$BPID" 2>/dev/null; then
      rm -f "$BF"
    fi
  fi
}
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
  if [ -z "$SEVENH_FAST_TEST" ] && [ -z "$NX7_TEST_MSG" ] && ! monitor_is_lcd && [ -z "$EFL_ALLOW_SWITCH" ]; then
    return 0
  fi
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
trigger_mode_get() {
  if [ -r "$D/config/trigger_mode" ]; then
    case "$(tr -d ' \t\r\n' < "$D/config/trigger_mode" 2>/dev/null)" in
      countdown5) echo "countdown5"; return 0 ;;
    esac
  fi
  echo "shutter"
}
run_countdown5() {
  CD_LBL=${1:-Shoot}
  for CD_T in 5 4 3 2 1; do
    echo "countdown_tick=$CD_T"
    if [ "$SEVENH_FAST_TEST" = "countdown" ] || [ "$SEVENH_FAST_TEST" = "poll" ]; then
      msg "${CD_LBL}: ${CD_T}s (Focus & hold steady!)" 1
    else
      if [ -x "$D/bin/7h-popup" ] && [ -z "$NX7_TEST_MSG" ]; then
        efl_begin
        7h-popup "${CD_LBL}: ${CD_T}s (Focus & hold steady!)" 1 >/dev/null 2>>/tmp/7h-popup.log || true
        efl_end
      else
        msg "${CD_LBL}: ${CD_T}s (Focus & hold steady!)" 1
        sleep 1
      fi
    fi
  done
  ARMED_TRIGGER="countdown"
  return 0
}
arm_shutter_or_countdown() {
  ARM_LBL=${1:-Shoot}
  ARM_TOUT=${2:-30}
  ARMED_TRIGGER=""
  if [ "$SEVENH_FAST_TEST" = "1" ]; then
    ARMED_TRIGGER="fast"
    return 0
  fi
  if [ "$SEVENH_TRIGGER_DIRECT" = "1" ]; then
    ARMED_TRIGGER="direct"
    return 0
  fi
  if [ "$(trigger_mode_get)" = "countdown5" ]; then
    busy_stage "Countdown 5s..."
    run_countdown5 "$ARM_LBL"
    return $?
  fi
  busy_stage "Armed: press S2 (MENU=cancel)"
  ARM_POP_PID=""
  if [ -x "$D/bin/7h-popup" ] && [ -z "$SEVENH_FAST_TEST" ] && [ -z "$NX7_TEST_MSG" ] && monitor_sure_lcd; then
    efl_begin
    7h-popup "${ARM_LBL} ARMED: Focus & press SHUTTER (MENU=cancel)" 8 >/dev/null 2>>/tmp/7h-popup.log &
    ARM_POP_PID=$!
  else
    msg "${ARM_LBL} ARMED: Press SHUTTER (MENU=cancel)" 2
  fi
  WS_OUT=$("$D/bin/7h-ctl" wait-shutter "$ARM_TOUT" 2>/dev/null)
  WS_RC=$?
  if [ -n "$ARM_POP_PID" ]; then
    kill "$ARM_POP_PID" 2>/dev/null || true
    wait "$ARM_POP_PID" 2>/dev/null || true
    efl_end
  fi
  case "$WS_RC" in
    0)
      ARMED_TRIGGER="shutter"
      return 0
      ;;
    2)
      msg "${ARM_LBL} cancelled" 2
      return 2
      ;;
    4)
      msg "${ARM_LBL} armed timeout (cancelled)" 3
      return 2
      ;;
    *)
      msg "Shutter wait unavailable -> 5s countdown" 1
      run_countdown5 "$ARM_LBL"
      return $?
      ;;
  esac
}
