#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
STACK_NO_OUTPUT_DIR=1
. "$D/scripts/stack_common.sh"

case "$1" in xpan|219|square|portrait|story|wide) preset=$1 ;; *) exit 2 ;; esac

record_pano() {
  result=$1
  busy_watch_stop || result=1
  [ "$result" != 130 ] || phase=cancelled
  trace_dir="$SD_ROOT/7hack/logs"
  if [ -d "$SD_ROOT/DCIM" ] && mkdir -p "$trace_dir"; then
    printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$(date +%s)" "$preset" "$result" "$phase" \
      "${SRC#"$SD_ROOT"/}" "${published#"$SD_ROOT"/}" >> "$trace_dir/panorama.tsv" || true
  fi
  if [ -n "$notice" ] && [ -z "$NX7_TEST_MSG" ]; then msg "$notice" 4; fi
  exit "$result"
}
phase=busy
busy_guard 'Panorama JPEG' || exit 1
busy_watch_start 'Panorama JPEG' 'Finding latest camera JPEG' || exit 1
trap 'record_pano "$?"' 0
phase=select
SRC=$(latest_jpgs 1)
if [ -z "$SRC" ]; then
  echo 'pano_stage=select'
  notice='No camera JPEG. Use JPEG or RAW+JPEG.'
  exit 1
fi
printf 'pano_input=%s\n' "$SRC"
phase=source_write
if ! stable_source "$SRC"; then
  echo 'pano_stage=source_write'
  notice='JPEG is still being written. Try again when the SD light clears.'
  exit 1
fi
phase=numbering
if ! mkdir -p "$OUT_BASE"; then
  notice='Cannot create the panorama folder on the SD.'
  exit 1
fi
OUT=$(dcf_next 'PAN_')
case "${OUT##*/}" in
  PAN_[0-9][0-9][0-9][0-9].JPG) ;;
  *) echo 'pano_stage=numbering'; notice='Panorama output names exhausted.'; exit 1 ;;
esac
busy_stage 'Encoding panorama JPEG' || exit 1
phase=encode
if run_stack pano "$preset" "$OUT" "$SRC"; then
  published=$OUT
  phase=complete
  printf 'pano_output=%s\n' "$OUT"
  notice="Saved 1017HACK/${OUT##*/}. Open Browse 7Hack Photos."
  exit 0
fi
echo 'pano_stage=encode'
notice='Panorama not saved. Check the source JPEG and free space on the SD.'
exit 1
