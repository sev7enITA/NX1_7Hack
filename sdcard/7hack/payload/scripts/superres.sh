#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
. "$D/scripts/stack_common.sh"

# superres.sh <1.0|1.4|2.0> [frames=4] | merge <1.0|1.4|2.0> [frames=4]
MODE="shoot"
if [ "$1" = "merge" ]; then
  MODE="merge"
  SCALE=${2:-1.4}
  N=${3:-4}
else
  SCALE=${1:-1.4}
  N=${2:-4}
fi

TAG="JPEG 1x"; PFX="SR28"
case "$SCALE" in
  1.4*) TAG="JPEG 1.4x"; PFX="SR56" ;;
  2*)   TAG="JPEG 2x"; PFX="SR11" ;;
esac

busy_guard "${TAG} Super-Res" || exit 1
busy_watch_start "${TAG} stack" "Preparing..." || exit 1

if [ "$MODE" = "shoot" ]; then
  menu_settle
  SR_PRE_JPG=/tmp/7h-sr-prejpg.$$
  SR_PRE_SRW=/tmp/7h-sr-presrw.$$
  JOB_CAPTURE_JPG=$SR_PRE_JPG
  JOB_CAPTURE_SRW=$SR_PRE_SRW
  busybox find "$SD_ROOT/DCIM" -maxdepth 2 -type f \( -iname '*.jpg' -o -iname '*.jpeg' \) \
    ! -path "$SD_ROOT/DCIM/1017HACK/*" ! -path "$SD_ROOT/DCIM/7HACK/*" ! -path "$SD_ROOT/DCIM/7H_PRECAP/*" \
    2>/dev/null | sort > "$SR_PRE_JPG"
  busybox find "$SD_ROOT/DCIM" -maxdepth 2 -type f -iname '*.srw' \
    ! -path "$SD_ROOT/DCIM/1017HACK/*" ! -path "$SD_ROOT/DCIM/7HACK/*" ! -path "$SD_ROOT/DCIM/7H_PRECAP/*" \
    2>/dev/null | sort > "$SR_PRE_SRW"
  arm_shutter_or_countdown "${TAG} Super-Res" 30 || {
    rm -f "$SR_PRE_JPG" "$SR_PRE_SRW"
    busy_watch_stop
    echo "superres_sh_stage=trigger"
    exit 0
  }
  busy_stage "Shooting $N frames..."
  msg "Shooting $N frames for ${TAG}..." 2
  USER_FIRST=0
  [ "$ARMED_TRIGGER" = "shutter" ] && USER_FIRST=1
  capture_wait_jpgs "$N" "$USER_FIRST" "$SR_PRE_JPG" "$SR_PRE_SRW" || {
    rm -f "$SR_PRE_JPG" "$SR_PRE_SRW"
    busy_watch_stop
    mkdir -p "$SD_ROOT/7hack/logs"
    echo "superres.sh $TAG: ${CW_ERR:-Capture failed/incomplete (${CW_GOT:-0}/$N JPGs)}" >> "$SD_ROOT/7hack/logs/actions.log"
    echo "superres_sh_stage=capture"
    msg "${CW_ERR:-Capture failed/incomplete (${CW_GOT:-0}/$N JPGs). Check lens/SD!}" 5
    exit 1
  }
  rm -f "$SR_PRE_JPG" "$SR_PRE_SRW"
  FILES="$CAPTURED_FILES"
else
  busy_stage "Selecting last $N JPGs..."
  msg "Merging last $N JPGs -> ${TAG}..." 2
  FILES=$(latest_jpgs "$N")
fi

FRAMES=$(jpeg_count "$FILES")
[ "$FRAMES" -ge 2 ] || {
  busy_watch_stop
  echo "superres_sh_stage=select"
  msg "Need >=2 JPEGs in DCIM" 4
  exit 1
}

OUT=$(dcf_next "$PFX")
busy_stage "Fusing $FRAMES frames -> ${TAG}..."
msg "Fusing $FRAMES frames -> ${TAG} (wait)..." 2
JOB_CAPTURE_LOG=/tmp/7h-stack-log.$$
while IFS= read -r source; do
  [ -z "$source" ] || printf 'superres_sh_input=%s\n' "$source"
done <<EOF
$FILES
EOF
run_stack_frames "$FILES" superres "$SCALE" "$OUT" >"$JOB_CAPTURE_LOG" 2>&1
STACK_RC=$?
OUT_LOG=$(cat "$JOB_CAPTURE_LOG")
rm -f "$JOB_CAPTURE_LOG"
JOB_CAPTURE_LOG=""
if [ "$STACK_RC" -eq 0 ]; then
  busy_watch_stop
  DIM=$(echo "$OUT_LOG" | sed -n 's/.*out=\([0-9]*x[0-9]*\).*/\1/p' | tail -n 1)
  MB=$(busybox wc -c < "$OUT" 2>/dev/null | awk '{printf "%.1f", $1/1048576}')
  echo "superres_sh_ok scale=$SCALE frames=$FRAMES out=$OUT dim=${DIM:-?} mb=${MB:-?}"
  msg "${TAG} OK: 1017HACK/$(basename "$OUT") (${DIM:-?}, ${MB:-?}MB) - Open 7Hack Browser!" 6
else
  busy_watch_stop
  echo "superres_sh_stage=merge"
  echo "$OUT_LOG"
  msg "Super-Res failed" 4; exit 1
fi
