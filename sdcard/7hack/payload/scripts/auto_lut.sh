#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
. "$D/scripts/stack_common.sh"

# auto_lut.sh [--oneshot] - Auto-develops every newly captured DCIM photo using active_lut into DCIM/1017HACK/LUT_NNNN.JPG
PIDF=/tmp/7h-autolut.pid
SEEN=/tmp/7h-autolut.seen

resolve_lut() {
  A="$1"
  case "$A" in
    builtin:*|/*) echo "$A" ;;
    *)
      B=${A%.cube}
      if [ -f "$SD_ROOT/7hack/luts/$B.cube" ]; then echo "$SD_ROOT/7hack/luts/$B.cube"
      elif [ -f "$D/luts/$B.cube" ]; then echo "$D/luts/$B.cube"
      else echo "builtin:$B"
      fi ;;
  esac
}

process_latest() {
  LUT_ARG=$(cat "$D/state/active_lut" 2>/dev/null)
  [ -n "$LUT_ARG" ] || return 0
  CUR=$(latest_jpgs 1)
  [ -n "$CUR" ] || return 0
  LAST=$(cat "$SEEN" 2>/dev/null)
  [ "$CUR" = "$LAST" ] && return 0
  if [ -z "$SEVENH_FAST_TEST" ]; then
    SZ1=$(busybox wc -c < "$CUR" 2>/dev/null || echo 0)
    busybox sleep 0.3 2>/dev/null || sleep 1
    SZ2=$(busybox wc -c < "$CUR" 2>/dev/null || echo 0)
    [ "$SZ1" = "$SZ2" ] && [ "$SZ2" -gt 1024 ] || return 0
  fi
  LUT_RES=$(resolve_lut "$LUT_ARG")
  OUT=$(dcf_next "LUT_")
  if run_stack lut "$LUT_RES" "$OUT" "$CUR" >/tmp/7h-autolut.log 2>&1; then
    echo "$CUR" > "$SEEN"
    if [ -n "$SEVENH_ST" ]; then "$SEVENH_ST" app led blink 1 >/dev/null 2>&1 || true
    else "$D/bin/7h-ctl" st "app led blink 1" >/dev/null 2>&1 || true; fi
    echo "autolut_baked lut=$LUT_ARG in=$CUR out=$OUT"
  fi
}

if [ "$1" = "--oneshot" ]; then
  [ -f "$SEEN" ] || : > "$SEEN"
  process_latest
  exit $?
fi

mkdir -p "$D/state"
if [ -f "$PIDF" ] && kill -0 "$(cat "$PIDF" 2>/dev/null)" 2>/dev/null; then
  is_auto || msg "Auto-LUT already ON" 2
  exit 0
fi

# Seed with existing latest file so only *new* captures are baked automatically
latest_jpgs 1 > "$SEEN"

mod_off_clear auto_lut.sh
CUR_LUT=$(cat "$D/state/active_lut" 2>/dev/null)
if [ -n "$CUR_LUT" ] && [ -z "$SEVENH_DRY_HUD" ]; then
  "$D/scripts/lut_live.sh" "$CUR_LUT" >/dev/null 2>&1 || true
fi

(
  while true; do
    [ -s "$D/state/active_lut" ] && process_latest
    busybox sleep 3 2>/dev/null || sleep 3
  done
) >/tmp/7h-autolut.log 2>&1 < /dev/null &
echo $! > "$PIDF"
echo "auto_lut=on pid=$(cat "$PIDF") lut=${CUR_LUT:-none}"
is_auto || msg "Auto-LUT ON (select LUT in Look > Live LUT)" 4
