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
# This beta never switches the monitor. Samsung st may prefix output with NUL.
monitor_sure_lcd() {
  # Require a positive LCD reading. Unknown output and timeouts are transitions.
  out_monitor=$({ busybox timeout -s KILL 2 "${SEVENH_ST:-/usr/bin/st}" cap capdtm getusr MONITOROUT 9>&- 2>/dev/null || echo QUERY_FAILED; } | tr -d '\0')
  case "$out_monitor" in *QUERY_FAILED*|*EVF*) return 1;; *LCD*) return 0;; *) return 1;; esac
}
monitor_is_lcd() { monitor_sure_lcd; }
menu_settle() { [ -n "$SEVENH_FAST_TEST" ] || busybox sleep 0.7 2>/dev/null || sleep 1; }
# Defer the first dialog until the menu window is gone.
if [ "$SEVENH_MENU_ACTION" = 1 ]; then
  unset SEVENH_MENU_ACTION
  menu_settle
  menu_settle() { :; }
fi
is_auto() {
  [ -n "$NX7_BOOT" ] && return 0
  case "$(tr '\0' ' ' < "/proc/$PPID/cmdline" 2>/dev/null)" in *start.sh*) return 0;; esac
  return 1
}
efl_begin() { EFL_LCD=1; export EFL_LCD; }
efl_end() { EFL_LCD=""; }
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
busy_file_path() { printf '%s\n' "${SEVENH_BUSY_FILE:-/tmp/7h-busy}"; }
# Linux /proc stat puts process group, session and start time after the last ') '.
# Checking start time prevents sending a signal to a reused PID.
job_identity() (
  case "$1" in ''|*[!0-9]*) exit 1 ;; esac
  IFS= read -r line < "/proc/$1/stat" || exit 1
  set -- ${line##*) }
  [ "$#" -ge 20 ] && [ "$1" != Z ] || exit 1
  printf '%s %s %s\n' "$3" "$4" "${20}"
)
busy_read() {
  BUSY_PID=""; BUSY_GROUP=""; BUSY_SESSION=""; BUSY_TOKEN=""; BUSY_LABEL=""
  [ -r "$1" ] || return 1
  while IFS= read -r row; do
    case "$row" in
      PID=*) BUSY_PID=${row#PID=} ;;
      PGID=*) BUSY_GROUP=${row#PGID=} ;;
      SESSION=*) BUSY_SESSION=${row#SESSION=} ;;
      TOKEN=*) BUSY_TOKEN=${row#TOKEN=} ;;
      LABEL=*) BUSY_LABEL=${row#LABEL=} ;;
    esac
  done < "$1"
  [ -n "$BUSY_TOKEN" ] &&
    [ "$(job_identity "$BUSY_PID" 2>/dev/null)" = "$BUSY_GROUP $BUSY_SESSION $BUSY_TOKEN" ]
}
busy_guard() {
  if busy_read "$(busy_file_path)" && [ "$BUSY_PID" != "$$" ]; then
    msg "Busy: ${BUSY_LABEL:-$1}. Use Stop Active Job." 3
    return 1
  fi
}
busy_stage() {
  [ "${JOB_ACTIVE:-0}" = 1 ] || return 0
  {
    printf 'PID=%s\nPGID=%s\nSESSION=%s\nTOKEN=%s\n' "$$" "$JOB_GROUP" "$JOB_SESSION" "$JOB_TOKEN"
    printf 'START=%s\nLABEL=%s\nSTAGE=%s\n' "$JOB_START" "$JOB_LABEL" "$1"
  } > "$JOB_FILE.tmp.$$" && mv -f "$JOB_FILE.tmp.$$" "$JOB_FILE"
}
busy_watch_start() {
  if [ "${JOB_ACTIVE:-0}" = 1 ]; then
    JOB_LABEL=$1
    busy_stage "${2:-Running...}"
    return $?
  fi
  JOB_FILE=$(busy_file_path)
  exec 9>"$JOB_FILE.lock" || return 1
  if ! "$D/bin/7h-ctl" job-lock; then
    exec 9>&-
    msg "Another 7Hack job is still running" 3
    return 1
  fi
  identity=$(job_identity "$$")
  set -- "$1" "${2:-Running...}" $identity
  if [ "$#" -ne 5 ]; then
    exec 9>&-
    return 1
  fi
  JOB_LABEL=$1
  JOB_GROUP=$3
  JOB_SESSION=$4
  JOB_TOKEN=$5
  JOB_START=$(date +%s)
  JOB_CHILD_TOKEN=""
  JOB_CHILD=""
  JOB_ACTIVE=1
  JOB_CANCEL=0
  trap 'busy_cancel' HUP INT TERM
  trap 'busy_exit "$?"' 0
  busy_stage "$2" || { busy_watch_stop; return 1; }
  if [ -z "$JOB_NO_PILL$SEVENH_FAST_TEST$NX7_TEST_MSG" ] && [ -x "$D/bin/7h-popup" ] && monitor_sure_lcd; then
    "$D/bin/7h-popup" --busy "$JOB_FILE" 9>&- >/dev/null 2>>/tmp/7h-popup.log </dev/null &
    JOB_PILL=$!
  fi
}
# Wait on a background child so the job shell can run its traps during a long wait.
job_run() {
  "$@" 9>&- &
  JOB_CHILD=$!
  JOB_CHILD_TOKEN=$(job_identity "$JOB_CHILD" 2>/dev/null) || JOB_CHILD_TOKEN=""
  wait "$JOB_CHILD"
  job_rc=$?
  JOB_CHILD=""
  JOB_CHILD_TOKEN=""
  return "$job_rc"
}
job_st() {
  busybox timeout -s KILL "${JOB_ST_TIMEOUT:-2}" "${SEVENH_ST:-/usr/bin/st}" "$@" 9>&-
}
job_shutter_push() {
  case "$1" in
    s1) JOB_S1=1 ;;
    s2) JOB_S2=1 ;;
    *) return 1 ;;
  esac
  job_st key push "$1"
}
job_shutter_release() {
  shutter_rc=0
  if [ "$JOB_S2" = 1 ]; then
    if job_st key release s2; then JOB_S2=0; else shutter_rc=1; fi
  fi
  if [ "$JOB_S1" = 1 ]; then
    if job_st key release s1; then JOB_S1=0; else shutter_rc=1; fi
  fi
  return "$shutter_rc"
}
busy_cancel() {
  trap '' HUP INT TERM
  JOB_CANCEL=1
  busy_stage "Cancelling..."
  if [ -n "$JOB_CHILD" ]; then
    kill -TERM "$JOB_CHILD" 2>/dev/null || true
    # Do not let an unresponsive worker keep S1/S2 pressed during cancellation.
    job_shutter_release || true
    n_wait=0
    while kill -0 "$JOB_CHILD" 2>/dev/null && [ "$n_wait" -lt 12 ]; do
      busybox sleep 0.1
      n_wait=$((n_wait+1))
    done
    if [ -n "$JOB_CHILD_TOKEN" ] && [ "$(job_identity "$JOB_CHILD" 2>/dev/null)" = "$JOB_CHILD_TOKEN" ]; then
      kill -KILL "$JOB_CHILD" 2>/dev/null || true
    fi
    wait "$JOB_CHILD" 2>/dev/null || true
  fi
  exit 130
}
busy_exit() {
  previous_rc=$1
  busy_watch_stop || exit 1
  exit "$previous_rc"
}
busy_watch_stop() {
  [ "${JOB_ACTIVE:-0}" = 1 ] || return 0
  cleanup_rc=0
  if [ -n "$ARM_POP_PID" ]; then kill "$ARM_POP_PID" 2>/dev/null || true; ARM_POP_PID=""; fi
  job_shutter_release || cleanup_rc=1
  if [ -n "$JOB_OUTPUT_TMP" ]; then
    rm -f "$JOB_OUTPUT_TMP" || cleanup_rc=1
  fi
  if [ -n "$JOB_PREVIEW_DIR" ]; then
    rm -f "$JOB_PREVIEW_DIR/After.JPG" && rmdir "$JOB_PREVIEW_DIR" || cleanup_rc=1
  fi
  for path in "$JOB_CAPTURE_LOG" "$JOB_CAPTURE_JPG" "$JOB_CAPTURE_SRW" "$PRE_LIST" "$CUR_LIST" "$PRE_SRW" "$CUR_SRW"; do
    [ -z "$path" ] || rm -f "$path" || cleanup_rc=1
  done
  if [ -n "$JOB_PILL" ]; then
    kill "$JOB_PILL" 2>/dev/null || true
    # The pill has no job lock. It also checks the busy file on its next timer tick.
    JOB_PILL=""
  fi
  if [ "$JOB_CANCEL" = 1 ]; then
    printf '%s %s %s\n' "$$" "$JOB_TOKEN" "$cleanup_rc" > "$JOB_FILE.result.tmp.$$" &&
      mv -f "$JOB_FILE.result.tmp.$$" "$JOB_FILE.result"
  fi
  rm -f "$JOB_FILE" "$JOB_FILE.tmp.$$"
  JOB_ACTIVE=0
  trap - 0 HUP INT TERM
  exec 9>&-
  return "$cleanup_rc"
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
  printf 'notice=%s\n' "$1" >&2
  case "${0##*/}" in
    lut_develop.sh|jpeg_comp.sh|superres.sh|focus_merge.sh|astro_stack.sh|live_nd.sh|live_gnd.sh|panorama.sh)
      (umask 077; printf '%s\n' "$1" > /tmp/7h-jpeg-last.$$ && mv -f /tmp/7h-jpeg-last.$$ /tmp/7h-jpeg-last) ;;
  esac
  [ -z "$SEVENH_QUIET" ] || return 0
  if [ -z "$SEVENH_FAST_TEST$NX7_TEST_MSG" ]; then
    monitor_sure_lcd || return 0
  fi
  msg_outer=$EFL_LCD
  efl_begin
  if [ -x "$D/bin/7h-popup" ]; then
    busybox timeout -s KILL 12 7h-popup "$1" "${2:-4}" 9>&- >/dev/null 2>>/tmp/7h-popup.log || true
  else
    busybox timeout -s KILL 12 popup_timeout "$1" "${2:-4}" 9>&- >/dev/null 2>&1
  fi
  [ -n "$msg_outer" ] || efl_end
}
# Record an explicitly disabled mod for recovery and older payloads.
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
        monitor_sure_lcd || return 1
        job_run busybox timeout -s KILL 4 7h-popup "${CD_LBL}: ${CD_T}s (Focus & hold steady!)" 1 >/dev/null 2>>/tmp/7h-popup.log || return 1
        efl_end
      else
        msg "${CD_LBL}: ${CD_T}s (Focus & hold steady!)" 1
        job_run sleep 1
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
    busybox timeout -s KILL 10 7h-popup "${ARM_LBL} ARMED: Focus & press SHUTTER (MENU=cancel)" 8 9>&- >/dev/null 2>>/tmp/7h-popup.log &
    ARM_POP_PID=$!
  else
    msg "${ARM_LBL} ARMED: Press SHUTTER (MENU=cancel)" 2
  fi
  job_run "$D/bin/7h-ctl" wait-shutter "$ARM_TOUT" >/dev/null 2>&1
  WS_RC=$?
  if [ -n "$ARM_POP_PID" ]; then
    kill "$ARM_POP_PID" 2>/dev/null || true
    wait "$ARM_POP_PID" 2>/dev/null || true
    ARM_POP_PID=""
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
