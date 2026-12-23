#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
. "$D/scripts/stack_common.sh"

DARK_PATH="$SD_ROOT/7hack/recipes/dark_master.jpg"

if [ "${1:-}" = "set-dark" ]; then
  LAST=$(latest_jpgs 1)
  [ -n "$LAST" ] && [ -f "$LAST" ] || { msg "No JPG found in DCIM for dark frame" 4; exit 1; }
  busy_watch_start "Dark frame" "Checking JPEG" || exit 1
  stable_source "$LAST" && capture_media_signature "$LAST" || { busy_watch_stop; msg "Incomplete dark frame" 4; exit 1; }
  JOB_OUTPUT_TMP="$DARK_PATH.part.$$"
  if mkdir -p "$(dirname "$DARK_PATH")" && cp "$LAST" "$JOB_OUTPUT_TMP" && mv -f "$JOB_OUTPUT_TMP" "$DARK_PATH"; then
    JOB_OUTPUT_TMP=""
    busy_watch_stop || exit 1
    echo "astro_dark_set src=$LAST dst=$DARK_PATH"
    is_auto || msg "Astro dark_master.jpg updated ($(basename "$LAST"))" 4
    exit 0
  fi
  busy_watch_stop
  msg "Failed to save dark_master.jpg" 4; exit 1
fi

N=${1:-6}
busy_guard "Astro Stack" || exit 1
OUT=$(dcf_next "ASTR")
FILES=$(latest_jpgs "$N")
FRAMES=$(jpeg_count "$FILES")
[ "$FRAMES" -ge 2 ] || { msg "Need >=2 astro light JPEGs in DCIM" 4; exit 1; }
DARK="none"
[ -f "$DARK_PATH" ] && DARK="$DARK_PATH"
busy_watch_start "Astro Stack" "Stacking $FRAMES frames..." || exit 1
is_auto || msg "Stacking $FRAMES astro frames..." 2
if run_stack_frames "$FILES" astro "$DARK" "$OUT"; then
  busy_watch_stop
  echo "astro_stack_ok frames=$FRAMES out=$OUT"
  msg "Saved 1017HACK/$(basename "$OUT") - Open 7Hack Browser!" 4
else
  busy_watch_stop
  msg "Astro Stack failed" 4; exit 1
fi
