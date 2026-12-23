#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
. "$D/scripts/stack_common.sh"

# jpeg_comp.sh <set|recompress|status> [none|low|med|high]
# Maps 4 JPEG compression modes across native NX1 capture quality + 7h-stack libjpeg.so.8 encoding.
ST=${SEVENH_ST:-/usr/bin/st}
CFG_DIR="$D/config"
CFG_FILE="$CFG_DIR/jpeg_comp"

resolve_mode() {
  case "$1" in
    none|NONE|nulla|zero)
      MODE="none"; Q=100; SUB="4:4:4"; CAM_Q="raw+sfine"; TAG="NONE"; LABEL="NONE (Q100 4:4:4 + RAW+SF)" ;;
    low|LOW|bassa|"")
      MODE="low";  Q=96;  SUB="4:4:4"; CAM_Q="sfine";     TAG="LOW";  LABEL="LOW (Q96 4:4:4 + SF)" ;;
    med|MED|medium|media)
      MODE="med";  Q=88;  SUB="4:2:2"; CAM_Q="fine";      TAG="MED";  LABEL="MED (Q88 4:2:2 + Fine)" ;;
    high|HIGH|alta)
      MODE="high"; Q=75;  SUB="4:2:0"; CAM_Q="norm";      TAG="HIGH"; LABEL="HIGH (Q75 4:2:0 + Norm)" ;;
    *)
      return 1 ;;
  esac
  return 0
}

CMD=${1:-status}
ARG=${2:-}

case "$CMD" in
  set)
    resolve_mode "$ARG" || { msg "Usage: jpeg_comp.sh set none|low|med|high" 4; exit 2; }
    if ! "$ST" app nx capture quality "$CAM_Q" >/dev/null 2>&1; then
      msg "Samsung capture quality request failed" 4
      exit 1
    fi
    mkdir -p "$CFG_DIR" && printf '%s\n' "$MODE" > "$CFG_FILE" || exit 1
    sync
    echo "jpeg_comp_requested mode=$MODE q=$Q sub=$SUB cam=$CAM_Q"
    msg "Capture preset requested ($CAM_Q). Verify on the Samsung menu." 4
    ;;
  recompress)
    if [ -n "$ARG" ]; then
      resolve_mode "$ARG" || { msg "Invalid mode: $ARG" 4; exit 2; }
    else
      CUR=$(cat "$CFG_FILE" 2>/dev/null)
      resolve_mode "${CUR:-low}" || resolve_mode low
    fi
    busy_guard "JPEG export" || exit 1
    busy_watch_start "JPEG export" "Reading source..." || exit 1
    SRC=$(latest_jpgs 1)
    [ -n "$SRC" ] || { busy_watch_stop; msg "No camera JPEG. Use JPEG or RAW+JPEG." 4; exit 1; }
    stable_source "$SRC" || { busy_watch_stop; msg "JPEG still changing. Wait for the SD light." 4; exit 1; }
    OUT=$(dcf_next "JPGQ")
    busy_stage "Re-encoding $(basename "$SRC") -> $TAG (Q$Q $SUB)..." 2
    if run_stack recompress "$MODE" "$OUT" "$SRC"; then
      KB=$(busybox wc -c < "$OUT" 2>/dev/null | busybox awk '{printf "%d", ($1+512)/1024}')
      echo "jpeg_comp_recompress_ok mode=$MODE in=$SRC out=$OUT kb=$KB"
      busy_watch_stop
      msg "Saved 1017HACK/$(basename "$OUT") (${KB}KB, Q$Q $SUB) - Browse 7Hack Photos" 5
    else
      busy_watch_stop
      msg "JPEG export failed. Check source and SD space." 4
      exit 1
    fi
    ;;
  status|*)
    CUR=$(cat "$CFG_FILE" 2>/dev/null)
    resolve_mode "${CUR:-low}" || resolve_mode low
    echo "jpeg_comp_status mode=$MODE q=$Q sub=$SUB cam=$CAM_Q pending_verify=1"
    msg "JPEG preset: $LABEL. Check Samsung capture quality." 4
    ;;
esac
