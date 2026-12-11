#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

MODE=develop
case "$1" in
  select|preview|develop) MODE=$1; shift ;;
esac
ARG=$1
LABEL=$2
LOOK="$D/state/jpeg_look"

if [ "$MODE" = select ]; then
  [ -n "$ARG" ] && [ -n "$LABEL" ] || exit 2
  mkdir -p "$D/state" &&
    printf '%s\n%s\n' "$ARG" "$LABEL" > "$LOOK.$$" &&
    mv -f "$LOOK.$$" "$LOOK" || { rm -f "$LOOK.$$"; exit 1; }
  printf 'jpeg_look=%s\n' "$ARG"
  msg "Selected: $LABEL" 2
  exit 0
fi

if [ -z "$ARG" ]; then
  if [ -r "$LOOK" ]; then
    { IFS= read -r ARG; IFS= read -r LABEL; } < "$LOOK"
  fi
  [ -n "$ARG" ] || {
    [ "$MODE" != develop ] || echo "lut_develop_stage=preset"
    msg "Select a look first" 3
    exit 1
  }
fi

. "$D/scripts/stack_common.sh"
case "$ARG" in
  builtin:*|/*) LUT=$ARG ;;
  *)
    BASE=${ARG%.cube}
    if [ -f "$SD_ROOT/7hack/luts/$BASE.cube" ]; then
      LUT="$SD_ROOT/7hack/luts/$BASE.cube"
    elif [ -f "$D/luts/$BASE.cube" ]; then
      LUT="$D/luts/$BASE.cube"
    else
      LUT="builtin:$BASE"
    fi
    ;;
esac

JOB_NO_PILL=1
busy_guard "JPEG Look" || exit 1
if [ "$MODE" = preview ]; then
  EFL_NO_SWITCH=1
  monitor_sure_lcd || { echo "lut_preview_result=NO_LCD"; exit 1; }
  busy_watch_start "JPEG Preview" "Finding latest JPEG..." || exit 1
else
  busy_watch_start "JPEG Copy" "Finding latest JPEG..." || exit 1
fi

SRC=$(latest_jpgs 1)
if [ -z "$SRC" ]; then
  busy_watch_stop
  [ "$MODE" != develop ] || echo "lut_develop_stage=select"
  msg "No camera JPEG. Use JPEG or RAW+JPEG." 4
  exit 1
fi
before=$(busybox stat -c '%s %Y' "$SRC" 2>/dev/null)
busybox sleep 0.35
after=$(busybox stat -c '%s %Y' "$SRC" 2>/dev/null)
if [ ! -s "$SRC" ] || [ "$before" != "$after" ]; then
  busy_watch_stop
  if [ "$MODE" = develop ]; then
    echo "lut_develop_stage=source_write"
    printf 'lut_develop_input=%s\n' "$SRC"
  fi
  msg "JPEG is still being written. Try again when the SD light clears." 4
  exit 1
fi
STEM=${SRC##*/}

if [ "$MODE" = preview ]; then
  JOB_PREVIEW_DIR=$(busybox mktemp -d /tmp/7h-look.XXXXXX) || exit 1
  OUT="$JOB_PREVIEW_DIR/After.JPG"
  busy_stage "Rendering $STEM..."
  if run_stack lut-preview "$LUT" "$OUT" "$SRC"; then
    busy_stage "LCD preview"
    printf 'lut_preview_ok lut=%s in=%s\n' "$LUT" "$SRC"
    job_run busybox timeout 25 "$D/bin/7h-viewer" --look-preview "$SRC" "$OUT" "${LABEL:-$ARG}"
    rc=$?
    busy_watch_stop
    exit "$rc"
  fi
else
  OUT=$(dcf_next "LUT_")
  busy_stage "Developing $STEM..."
  if run_stack lut "$LUT" "$OUT" "$SRC"; then
    busy_watch_stop
    printf 'lut_develop_ok lut=%s in=%s out=%s\n' "$LUT" "$SRC" "$OUT"
    msg "Saved 1017HACK/${OUT##*/}. Open Browse LUT Copies." 4
    exit 0
  fi
  echo "lut_develop_stage=develop"
  printf 'lut_develop_input=%s\n' "$SRC"
fi

busy_watch_stop
msg "Could not process $STEM with the selected look" 4
exit 1
