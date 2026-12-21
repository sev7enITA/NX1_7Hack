#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
STACK_NO_OUTPUT_DIR=1
. "$D/scripts/stack_common.sh"

if [ "$1" = --web ]; then
  # Detached by Web Studio. Publish the completion code only after closing the message file.
  web_dir=$4
  /bin/sh "$0" "$2" "$3" > "$web_dir/message" 2>&1
  printf '%s\n' "$?" > "$web_dir/exit.tmp" && mv -f "$web_dir/exit.tmp" "$web_dir/exit"
  exit $?
fi

delay=${1:-0}
format=${2:-auto}
origin=${3:-remote}
case "$delay" in ''|*[!0-9]*|???*) exit 2 ;; esac
[ "$delay" -le 15 ] || exit 2
case "$format" in auto|jpeg|raw|pair) ;; *) exit 2 ;; esac
case "$origin" in remote|physical) ;; *) exit 2 ;; esac

record_capture() {
  rc=$1
  trace_dir="$SD_ROOT/7hack/logs"
  if [ -d "$SD_ROOT/DCIM" ] && mkdir -p "$trace_dir"; then
    printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$(date +%s)" "$origin" "$format" "$rc" "$phase" \
      "${file_ms:-}" "${jpeg#"$SD_ROOT"/}" "${raw#"$SD_ROOT"/}" >> "$trace_dir/capture.tsv"
  fi
}

finish_capture() {
  result=$1
  [ "$result" != 130 ] || phase=cancelled
  busy_watch_stop || result=1
  record_capture "$result" 2>/dev/null || true
  exit "$result"
}

fail() {
  printf '%s\n' "$1"
  [ "$origin" != physical ] || msg "$1" 5
  exit 1
}

phase=busy
trap 'record_capture "$?" 2>/dev/null || true' 0
busy_guard 'Verified shot' || exit 1
busy_watch_start 'Verified shot' 'Waiting for camera' || exit 1
trap 'finish_capture "$?"' 0
phase=card
free_kb=$(sd_free_kb)
[ -d "$SD_ROOT/DCIM" ] && [ -n "$free_kb" ] || fail 'Scheda SD non disponibile.'
[ "$free_kb" != 0 ] || fail 'Scheda SD piena.'
if [ "$delay" -gt 0 ]; then
  phase=countdown
  job_run busybox sleep "$delay" || exit 1
fi

phase=inventory
PRE_LIST=$(busybox mktemp /tmp/7h-remote-before.XXXXXX) || exit 1
CUR_LIST=$(busybox mktemp /tmp/7h-remote-after.XXXXXX) || exit 1
capture_inventory media > "$PRE_LIST" || exit 1
phase=trigger
JOB_ST_TIMEOUT=2
if [ "$origin" = physical ]; then
  busy_stage 'Press the physical shutter once' || exit 1
  job_run "$D/bin/7h-ctl" wait-shutter 30 >/dev/null || fail 'Pressione del pulsante di scatto non rilevata.'
  shot_at=$(capture_clock_ms)
else
  job_shutter_push s1 >/dev/null && job_run busybox sleep 0.7 || fail 'Comando AF o mezzo scatto non riuscito.'
  shot_at=$(capture_clock_ms)
  job_shutter_push s2 >/dev/null && job_run busybox sleep 0.25 &&
    job_shutter_release >/dev/null || fail 'Comando di scatto o rilascio non riuscito.'
fi

phase=write
busy_stage 'Waiting for SD write' || exit 1
deadline=$((shot_at + ${SEVENH_CAPTURE_TIMEOUT_MS:-15000}))
previous_jpeg= previous_raw= jpeg_since=0 raw_since=0
while [ "$(capture_clock_ms)" -lt "$deadline" ]; do
  job_run busybox sleep 0.25 || exit 1
  [ -d "$SD_ROOT/DCIM" ] || { phase=card; fail 'Scheda SD scollegata.'; }
  capture_inventory media > "$CUR_LIST" || exit 1
  candidates=$(awk 'FILENAME==ARGV[1]{before[$0]=1;next} !($0 in before)' "$PRE_LIST" "$CUR_LIST")
  stems=$(printf '%s\n' "$candidates" | sed 's/\.[^.]*$//' | busybox sort -u)
  case "$stems" in *'
'*) phase=ambiguous; fail 'Rilevati più scatti. Per la verifica usa lo scatto singolo.' ;; esac
  jpeg_candidate=$(printf '%s\n' "$candidates" | awk 'tolower($0) ~ /\.jpe?g$/ {print; exit}')
  raw_candidate=$(printf '%s\n' "$candidates" | awk 'tolower($0) ~ /\.srw$/ {print; exit}')
  now=$(capture_clock_ms)
  jpeg= raw=
  if [ -n "$jpeg_candidate" ]; then
    sig=$(busybox stat -c '%s %Y' "$jpeg_candidate" 2>/dev/null)
    if [ "$jpeg_candidate:$sig" != "$previous_jpeg" ]; then
      previous_jpeg=$jpeg_candidate:$sig
      jpeg_since=$now
    elif [ $((now - jpeg_since)) -ge 500 ] && capture_media_signature "$jpeg_candidate"; then
      jpeg=$jpeg_candidate
    fi
  fi
  if [ -n "$raw_candidate" ]; then
    sig=$(busybox stat -c '%s %Y' "$raw_candidate" 2>/dev/null)
    if [ "$raw_candidate:$sig" != "$previous_raw" ]; then
      previous_raw=$raw_candidate:$sig
      raw_since=$now
    elif [ $((now - raw_since)) -ge 1000 ] && [ "${sig%% *}" -ge 1024 ] 2>/dev/null &&
         capture_media_signature "$raw_candidate"; then
      raw=$raw_candidate
    fi
  fi
  case "$format:${jpeg:+J}${raw:+R}" in
    auto:J|auto:R|auto:JR|jpeg:J|jpeg:JR|raw:R|raw:JR|pair:JR)
      file_ms=$((now - shot_at))
      phase=complete
      if [ -n "$jpeg" ] && [ -n "$raw" ]; then
        printf 'Scatto salvato sulla SD: %s + %s\n' "${jpeg##*/}" "${raw##*/}"
      else
        saved=${jpeg:-$raw}
        printf 'Scatto salvato sulla SD: %s\n' "${saved##*/}"
      fi
      [ "$origin" != physical ] || msg "Scatto salvato sulla SD ($file_ms ms)." 4
      exit 0
      ;;
  esac
done

[ "$(sd_free_kb)" != 0 ] || { phase=card; fail 'Scheda SD piena durante lo scatto.'; }
if [ -n "$jpeg$raw" ]; then
  phase=incomplete
  fail 'Scatto incompleto: non è disponibile il formato richiesto.'
fi
phase=timeout
fail 'Scatto remoto senza esito: nessun nuovo JPEG o RAW completo rilevato sulla SD.'
