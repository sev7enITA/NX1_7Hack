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

TAG="28MP_CLEAN"; PFX="SR28"
case "$SCALE" in
  1.4*) TAG="56MP"; PFX="SR56" ;;
  2*)   TAG="112MP"; PFX="SR11" ;;
esac

if [ "$MODE" = "shoot" ]; then
  menu_settle
  msg "Shooting $N frames for ${TAG}..." 2
  capture_wait_jpgs "$N" || {
    mkdir -p "$SD_ROOT/7hack/logs"
    echo "superres.sh $TAG: ${CW_ERR:-Capture failed/incomplete (${CW_GOT:-0}/$N JPGs)}" >> "$SD_ROOT/7hack/logs/actions.log"
    msg "${CW_ERR:-Capture failed/incomplete (${CW_GOT:-0}/$N JPGs). Check lens/SD!}" 5
    exit 1
  }
  FILES="$CAPTURED_FILES"
else
  msg "Merging last $N JPGs -> ${TAG}..." 2
  FILES=$(latest_jpgs "$N")
fi

set -- $FILES
[ $# -ge 2 ] || { msg "Need >=2 JPEGs in DCIM" 4; exit 1; }

OUT=$(dcf_next "$PFX")
msg "Fusing $# frames -> ${TAG} (wait)..." 2
if OUT_LOG=$(run_stack superres "$SCALE" "$OUT" $@ 2>&1); then
  DIM=$(echo "$OUT_LOG" | sed -n 's/.*out=\([0-9]*x[0-9]*\).*/\1/p' | tail -n 1)
  MB=$(busybox wc -c < "$OUT" 2>/dev/null | awk '{printf "%.1f", $1/1048576}')
  echo "superres_sh_ok scale=$SCALE frames=$# out=$OUT dim=${DIM:-?} mb=${MB:-?}"
  msg "${TAG} OK: 1017HACK/$(basename "$OUT") (${DIM:-?}, ${MB:-?}MB) - see Playback!" 6
else
  echo "$OUT_LOG"
  msg "Super-Res failed" 4; exit 1
fi
