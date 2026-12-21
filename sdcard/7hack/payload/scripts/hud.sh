#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
# hud.sh [start|guide <preset>|scope <mode>] - Method A non-blocking EFL translucent HUD + live scopes.

mkdir -p "$D/state"
CONF="$D/state/hud.conf"
PIDF=/tmp/7h-hud.pid
SCOPE="none"
GUIDE="thirds"
GUIDE_EXPLICIT=0
ORIENTATION=landscape
[ -f "$CONF" ] && . "$CONF"

case "$1" in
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

case "$GUIDE" in
  none|thirds|239|185|916|11|xpan|219) ;;
  *) echo "hud: invalid guide"; exit 2 ;;
esac

if [ -f "$PIDF" ]; then
  OLDPID=$(cat "$PIDF" 2>/dev/null)
  if [ -n "$OLDPID" ]; then
    kill "$OLDPID" 2>/dev/null || true
    i=0
    while kill -0 "$OLDPID" 2>/dev/null && [ "$i" -lt 12 ]; do
      busybox sleep 0.1 2>/dev/null || sleep 1
      i=$((i + 1))
    done
  fi
  rm -f "$PIDF"
fi

# When turning off scopes/ghost/live-LUT without an explicit framing guide requested, stop 7h-hud cleanly
if [ "$SCOPE" = "none" ] && [ "${GUIDE_EXPLICIT:-0}" != "1" ]; then
  GUIDE="none"
  cat > "$CONF" <<EOF
SCOPE=none
GUIDE=none
GUIDE_EXPLICIT=0
ORIENTATION=$ORIENTATION
EOF
  killall 7h-hud >/dev/null 2>&1 || true
  echo "hud=off scope=none guide=none"
  is_auto || msg "HUD Overlay OFF" 2
  exit 0
fi

cat > "$CONF" <<EOF
SCOPE=$SCOPE
GUIDE=$GUIDE
GUIDE_EXPLICIT=$GUIDE_EXPLICIT
ORIENTATION=$ORIENTATION
EOF

if [ -z "$SEVENH_DRY_HUD" ]; then
  monitor_sure_lcd || { is_auto || msg "HUD requires rear LCD active" 3; exit 1; }
  efl_begin
  : > /tmp/7h-hud.log
  set -- --no-pill --scope "$SCOPE" --guide "$GUIDE"
  [ "$ORIENTATION" != portrait ] || set -- "$@" --portrait
  busybox setsid "$D/bin/7h-hud" "$@" >/tmp/7h-hud.log 2>&1 < /dev/null &
  HUD_PID=$!
  echo "$HUD_PID" > "$PIDF"
  if [ -n "$SEVENH_FAST_TEST" ]; then busybox sleep 0.15 2>/dev/null || sleep 1; else busybox sleep 0.45 2>/dev/null || sleep 1; fi
  if ! kill -0 "$HUD_PID" 2>/dev/null; then
    ERR=$(tail -n 1 /tmp/7h-hud.log 2>/dev/null)
    mkdir -p "${SEVENH_SD:-$SD}/7hack/logs"
    echo "hud.sh scope=$SCOPE guide=$GUIDE failed: ${ERR:-exited early}" >> "${SEVENH_SD:-$SD}/7hack/logs/actions.log"
    efl_end
    is_auto || msg "HUD failed: ${ERR:-exited early (check actions.log)}" 5
    exit 1
  fi
  efl_end
fi
mod_off_clear hud.sh
echo "hud=on scope=$SCOPE guide=$GUIDE"
is_auto || msg "HUD ON ($SCOPE)" 2
