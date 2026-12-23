#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
# hud.sh [start|guide <preset>|scope <mode>] - Method A non-blocking EFL translucent HUD + live scopes.

mkdir -p "$D/state"
CONF="$D/state/hud.conf"
PIDF=/tmp/7h-hud.pid
SCOPE="none"
GUIDE="none"
GUIDE_EXPLICIT=0
ORIENTATION=landscape
if [ -f "$CONF" ]; then
  while IFS='=' read -r k v; do
    case "$k" in
      GUIDE) GUIDE=$v ;;
      SCOPE) SCOPE=$v ;;
      ORIENTATION) ORIENTATION=$v ;;
      GUIDE_EXPLICIT) GUIDE_EXPLICIT=$v ;;
    esac
  done < "$CONF"
fi

case "$1" in
  off) SCOPE=none; GUIDE=none; GUIDE_EXPLICIT=0 ;;
  guide)
    GUIDE=${2:-thirds}
    [ "$GUIDE" = "none" ] && GUIDE_EXPLICIT=0 || GUIDE_EXPLICIT=1
    ;;
  scope)
    SCOPE=${2:-waveform}
    ;;
  orientation)
    case "$2" in landscape|portrait) ORIENTATION=$2 ;; *) exit 2 ;; esac
    ;;
  ""|start)
    ;;
  *)
    GUIDE="$1"
    [ "$GUIDE" = "none" ] && GUIDE_EXPLICIT=0 || GUIDE_EXPLICIT=1
    ;;
esac

case "$SCOPE" in none|waveform|parade|histogram|falsecolor|zebra*|peaking*|ghost*|lut*) ;; *) SCOPE=none ;; esac
case "$GUIDE" in
  none|thirds|239|185|916|11|xpan|219) ;;
  *) echo "hud: invalid guide"; exit 2 ;;
esac

if [ -z "$SEVENH_DRY_HUD" ] && { [ "$SCOPE" != none ] || [ "$GUIDE_EXPLICIT" = 1 ]; }; then
  monitor_sure_lcd || { echo "hud_result=NO_LCD"; exit 1; }
fi

# Never signal a different process after a stale PID is reused.
if [ -f "$PIDF" ] && [ -z "$SEVENH_DRY_HUD" ]; then
  OLDPID=$(cat "$PIDF" 2>/dev/null)
  case "$OLDPID" in ''|*[!0-9]*) OLDPID= ;; esac
  hud_alive() { [ -n "$OLDPID" ] && [ "$(busybox readlink "/proc/$OLDPID/exe" 2>/dev/null)" = "$D/bin/7h-hud" ]; }
  if hud_alive; then
    kill -TERM "$OLDPID" || exit 1
    i=0
    while hud_alive && [ "$i" -lt 12 ]; do
      busybox sleep 0.1
      i=$((i + 1))
    done
    if hud_alive; then msg "HUD still active" 3; exit 1; fi
  fi
fi

# When turning off scopes/ghost/live-LUT without an explicit framing guide requested, stop 7h-hud cleanly
if [ "$SCOPE" = "none" ] && [ "${GUIDE_EXPLICIT:-0}" != "1" ]; then
  GUIDE="none"
  printf 'SCOPE=none\nGUIDE=none\nGUIDE_EXPLICIT=0\nORIENTATION=%s\n' "$ORIENTATION" > "$CONF.$$" &&
    mv -f "$CONF.$$" "$CONF" || exit 1
  echo "hud=off scope=none guide=none"
  is_auto || msg "HUD Overlay OFF" 2
  exit 0
fi

if [ -z "$SEVENH_DRY_HUD" ]; then
  efl_begin
  rm -f /tmp/7h-hud.stop
  : > /tmp/7h-hud.log
  set -- --no-pill --scope "$SCOPE" --guide "$GUIDE"
  [ "$ORIENTATION" != portrait ] || set -- "$@" --portrait
  busybox setsid "$D/bin/7h-hud" "$@" >/tmp/7h-hud.log 2>&1 < /dev/null &
  HUD_PID=$!
  # The native HUD owns and locks PIDF.
  if [ -n "$SEVENH_FAST_TEST" ]; then busybox sleep 0.15 2>/dev/null || sleep 1; else busybox sleep 0.45 2>/dev/null || sleep 1; fi
  tries=0
  while [ "$(cat "$PIDF" 2>/dev/null)" != "$HUD_PID" ] && kill -0 "$HUD_PID" 2>/dev/null && [ "$tries" -lt 24 ]; do
    busybox sleep 0.1
    tries=$((tries+1))
  done
  if ! kill -0 "$HUD_PID" 2>/dev/null || [ "$(cat "$PIDF" 2>/dev/null)" != "$HUD_PID" ]; then
    : > /tmp/7h-hud.stop
    ERR=$(tail -n 1 /tmp/7h-hud.log 2>/dev/null)
    mkdir -p "${SEVENH_SD:-$SD}/7hack/logs"
    echo "hud.sh scope=$SCOPE guide=$GUIDE failed: ${ERR:-exited early}" >> "${SEVENH_SD:-$SD}/7hack/logs/actions.log"
    efl_end
    is_auto || msg "HUD failed: ${ERR:-exited early (check actions.log)}" 5
    exit 1
  fi
  efl_end
fi
printf 'SCOPE=%s\nGUIDE=%s\nGUIDE_EXPLICIT=%s\nORIENTATION=%s\n' "$SCOPE" "$GUIDE" "$GUIDE_EXPLICIT" "$ORIENTATION" > "$CONF.$$" &&
  mv -f "$CONF.$$" "$CONF" || { msg "HUD settings could not be saved" 4; exit 1; }
mod_off_clear hud.sh
echo "hud=on scope=$SCOPE guide=$GUIDE"
is_auto || msg "HUD: $SCOPE / Guide: $GUIDE" 2
