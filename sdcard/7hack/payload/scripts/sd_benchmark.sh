#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
STACK_NO_OUTPUT_DIR=1
. "$D/scripts/stack_common.sh"

mode=${1:-write}
format=${2:-jpeg}
frames=${3:-8}
case "$mode" in write|burst) ;; *) exit 2 ;; esac
case "$format" in jpeg|raw|pair) ;; *) exit 2 ;; esac
case "$frames" in ''|*[!0-9]*|???*) exit 2 ;; esac
[ "$frames" -ge 2 ] && [ "$frames" -le 30 ] || exit 2
free_kb=$(sd_free_kb)
[ -d "$SD_ROOT/DCIM" ] && [ -n "$free_kb" ] && [ "$free_kb" -gt 0 ] || {
  msg 'SD unavailable or full.' 4
  exit 1
}
trace="$SD_ROOT/7hack/logs/sd-benchmark.tsv"
mkdir -p "${trace%/*}" || exit 1
fs=$(awk -v path="$SD_ROOT" '$2==path {print $3; exit}' /proc/mounts)
phase=busy
finish_benchmark() {
  result=$1
  [ "$result" != 130 ] || phase=cancelled
  busy_watch_stop || result=1
  printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
    "$(date +%s)" "$mode" "$format" "$frames" "$phase" "$free_kb" "${fs:-unknown}" \
    "${elapsed:-}" "${count:-0}" "${details:-}" >> "$trace"
  exit "$result"
}
trap 'finish_benchmark "$?"' 0
busy_guard 'SD diagnostics' || exit 1
busy_watch_start 'SD diagnostics' 'Preparing SD test' || exit 1
trap 'finish_benchmark "$?"' 0
if [ "$mode" = write ]; then
  phase=native_write
  JOB_CAPTURE_LOG=$(busybox mktemp /tmp/7h-wperf.XXXXXX) || exit 1
  start=$(capture_clock_ms)
  SEVENH_BENCH_QUIET=1 job_run /bin/sh "$D/scripts/bitrate.sh" bench > "$JOB_CAPTURE_LOG" 2>&1 || true
  details=$(tr '\t\n' '  ' < "$JOB_CAPTURE_LOG")
  elapsed=$(($(capture_clock_ms) - start))
  case "$details" in
    *'SD benchmark '*Mbps*) phase=complete; msg "$details" 6; exit 0 ;;
    *) msg 'SD benchmark returned no measured speed.' 5; exit 1 ;;
  esac
fi

phase=inventory
PRE_LIST=$(busybox mktemp /tmp/7h-burst-pre.XXXXXX) || exit 1
CUR_LIST=$(busybox mktemp /tmp/7h-burst-cur.XXXXXX) || exit 1
JOB_CAPTURE_LOG=$(busybox mktemp /tmp/7h-burst-sizes.XXXXXX) || exit 1
capture_inventory media > "$PRE_LIST"
phase=trigger
busy_stage "Shoot $frames frames, then release S2" || exit 1
job_run "$D/bin/7h-ctl" wait-shutter 30 cycle >/dev/null || exit 1
released=$(capture_clock_ms)
phase=drain
busy_stage 'Waiting for the burst to finish writing' || exit 1
until [ $(($(capture_clock_ms) - released)) -ge 30000 ]; do
  job_run busybox sleep 0.25 || exit 1
  [ -d "$SD_ROOT/DCIM" ] || { phase=card; exit 1; }
  capture_inventory media > "$CUR_LIST"
  changed=$(awk 'FILENAME==ARGV[1]{before[$0]=1;next} !($0 in before)' "$PRE_LIST" "$CUR_LIST")
  sizes=$(printf '%s\n' "$changed" | while IFS= read -r file; do
    [ -s "$file" ] || continue
    if capture_media_signature "$file"; then
      stamp=$(busybox stat -c '%s %Y' "$file" 2>/dev/null) || continue
      printf '%s\t%s\n' "$file" "$stamp"
    fi
  done)
  count=$(printf '%s\n' "$sizes" | awk -F '\t' -v fmt="$format" '
    NF>1 {
      stem=$1; sub(/\.[^.]*$/, "", stem)
      if (tolower($1) ~ /\.srw$/) raw[stem]=1; else jpeg[stem]=1
    }
    END {
      n=0
      if (fmt=="raw") { for (s in raw) n++ }
      else { for (s in jpeg) if (fmt=="jpeg" || s in raw) n++ }
      print n
    }')
  if [ "$count" -gt "$frames" ]; then
    phase=unexpected_count
    msg 'More frames detected than requested for the test.' 4
    exit 1
  fi
  now=$(capture_clock_ms)
  if [ "$sizes" != "$(cat "$JOB_CAPTURE_LOG")" ]; then
    stable_since=$now
    printf '%s' "$sizes" > "$JOB_CAPTURE_LOG"
  elif [ "$count" = "$frames" ] && [ $((now - ${stable_since:-now})) -ge 1000 ]; then
    elapsed=$((now - released))
    phase=complete
    msg "Burst: $count stable frames, ${elapsed} ms from S2 release." 6
    exit 0
  fi
done
phase=timeout
elapsed=$(($(capture_clock_ms) - released))
msg "Burst timeout: $count of $frames expected frames." 5
exit 1
