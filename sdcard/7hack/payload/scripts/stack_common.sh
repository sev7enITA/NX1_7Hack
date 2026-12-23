# Sourced helper for 7h-stack modes: picks latest N camera JPEGs and writes DCF 2.0 outputs to DCIM/1017HACK/.
SD_ROOT=${SEVENH_SD:-$SD}
OUT_BASE="$SD_ROOT/DCIM/1017HACK"
[ "${STACK_NO_OUTPUT_DIR:-0}" = 1 ] || mkdir -p "$OUT_BASE"
command -v busy_guard >/dev/null 2>&1 || busy_guard() { return 0; }
command -v busy_watch_start >/dev/null 2>&1 || busy_watch_start() { :; }
command -v busy_stage >/dev/null 2>&1 || busy_stage() { :; }
command -v busy_watch_stop >/dev/null 2>&1 || busy_watch_stop() { :; }
command -v job_run >/dev/null 2>&1 || job_run() { "$@"; }

run_stack() {
  operation=$1
  shift
  case "$operation" in
    composite|nd|focus-merge) out=$1 ;;
    astro|superres|lut|lut-preview|recompress|pano) out=$2 ;;
    gnd) out=$3 ;;
    *) return 2 ;;
  esac
  [ -n "$out" ] && [ ! -e "$out" ] || return 1
  case "${out##*/}" in ????????[0-9]*.JPG) echo "output_name_exhausted" >&2; return 1;; esac
  JOB_OUTPUT_TMP="$out.7h-part.$$"
  case "$operation" in
    composite|nd|focus-merge) shift; set -- "$operation" "$JOB_OUTPUT_TMP" "$@" ;;
    astro|superres|lut|lut-preview|recompress|pano)
      first=$1; shift 2; set -- "$operation" "$first" "$JOB_OUTPUT_TMP" "$@" ;;
    gnd)
      first=$1; second=$2; shift 3; set -- "$operation" "$first" "$second" "$JOB_OUTPUT_TMP" "$@" ;;
  esac
  if [ -n "$SEVENH_DYN_RUN" ]; then
    job_run $SEVENH_DYN_RUN "$D/bin/7h-stack" "$@"
  elif [ -x /usr/bin/nice ]; then
    job_run /usr/bin/nice -n 10 "$D/bin/7h-stack" "$@"
  else
    job_run "$D/bin/7h-stack" "$@"
  fi
  result=$?
  if [ "$result" -eq 0 ] && [ -s "$JOB_OUTPUT_TMP" ]; then
    { [ ! -e "$out" ] && mv -f "$JOB_OUTPUT_TMP" "$out"; } || result=1
  else
    result=1
  fi
  rm -f "$JOB_OUTPUT_TMP"
  JOB_OUTPUT_TMP=""
  return "$result"
}

stable_source() {
  stable_before=$(busybox stat -c '%s %Y' "$1" 2>/dev/null) || return 1
  job_run busybox sleep 0.35 || return 1
  [ -s "$1" ] && [ "$stable_before" = "$(busybox stat -c '%s %Y' "$1" 2>/dev/null)" ]
}

capture_clock_ms() {
  awk '{ printf "%.0f\n", $1 * 1000 }' /proc/uptime
}

sd_free_kb() {
  df -Pk "$SD_ROOT" 2>/dev/null | awk 'NR==2 && $4 ~ /^[0-9]+$/ {print $4}'
}

capture_media_signature() {
  media_sig=$(busybox head -c 4 "$1" | busybox od -An -tx1 | tr -d ' \n')
  case "$1" in
    *.[sS][rR][wW]) [ "$media_sig" = 49492a00 ] || [ "$media_sig" = 4d4d002a ] ;;
    *)
      case "$media_sig" in ffd8ff*) ;; *) return 1 ;; esac
      [ "$(busybox tail -c 2 "$1" | busybox od -An -tx1 | tr -d ' \n')" = ffd9 ]
      ;;
  esac
}

# Keep the newline-delimited inventory intact when forming arguments.
run_stack_frames() {
  frames=$1
  shift
  while IFS= read -r frame; do
    [ -n "$frame" ] || continue
    stable_source "$frame" || { echo "source_unstable=$frame"; return 1; }
    set -- "$@" "$frame"
  done <<EOF
$frames
EOF
  run_stack "$@"
}

jpeg_count() { printf '%s\n' "$1" | awk '$0 != "" { n++ } END { print n+0 }'; }

latest_jpgs() {
  N="$1"
  busybox find "$SD_ROOT/DCIM" -maxdepth 2 -type f \( -iname '*.jpg' -o -iname '*.jpeg' \) \
    ! -path "$SD_ROOT/DCIM/1017HACK/*" ! -path "$SD_ROOT/DCIM/7HACK/*" ! -path "$SD_ROOT/DCIM/7H_PRECAP/*" \
    -exec busybox stat -c '%Y %n' '{}' + 2>/dev/null |
    awk '
      {
        ts = $1
        path = substr($0, index($0, " ") + 1)
        n = split(path, seg, "/")
        base = seg[n]
        dir = (n >= 2) ? seg[n - 1] : ""
        fnum = 100
        if (match(dir, /^[0-9][0-9][0-9]/)) fnum = substr(dir, 1, 3) + 0
        snum = 0
        if (match(base, /[0-9][0-9][0-9][0-9]/)) snum = substr(base, RSTART, 4) + 0
        idx++
        T[idx] = ts; F[idx] = fnum; S[idx] = snum; P[idx] = path
        key = ts ":" dir
        if (!(key in hi) || snum > hi[key]) hi[key] = snum
        if (snum > 0 && (!(key in lo) || snum < lo[key])) lo[key] = snum
      }
      END {
        for (i = 1; i <= idx; i++) {
          n = split(P[i], seg, "/")
          dir = (n >= 2) ? seg[n - 1] : ""
          key = T[i] ":" dir
          s = S[i]
          if (hi[key] >= 9900 && (key in lo) && lo[key] <= 99 && s > 0 && s <= 99) s += 10000
          seq = F[i] * 100000 + s
          printf "%s %d %s\n", T[i], seq, P[i]
        }
      }
    ' |
    sort -n -k1,1 -k2,2 | tail -n "$N" | cut -d ' ' -f 3-
}

dcf_next() {
  PFX=${1:-HACK}
  MAX=0
  for f in "$OUT_BASE/${PFX}"*.JPG "$OUT_BASE/${PFX}"*.jpg; do
    [ -e "$f" ] || continue
    B=${f##*/}
    NUM=${B#"$PFX"}
    NUM=${NUM%%.*}
    NUM=$(echo "$NUM" | sed 's/^0*//')
    case "$NUM" in
      ''|*[!0-9]*) ;;
      *) [ "$NUM" -gt "$MAX" ] && MAX=$NUM ;;
    esac
  done
  NEXT=$((MAX + 1))
  printf '%s/%s%04d.JPG\n' "$OUT_BASE" "$PFX" "$NEXT"
}

stack_stamp() {
  date +%Y%m%d_%H%M%S 2>/dev/null || echo "0001"
}

capture_inventory() {
  if [ "$1" = media ]; then
    set -- '(' -iname '*.jpg' -o -iname '*.jpeg' -o -iname '*.srw' ')'
  else
    set -- '(' -iname '*.jpg' -o -iname '*.jpeg' ')'
  fi
  busybox find "$SD_ROOT/DCIM" -maxdepth 2 -type f "$@" \
    ! -path "$SD_ROOT/DCIM/1017HACK/*" ! -path "$SD_ROOT/DCIM/7HACK/*" ! -path "$SD_ROOT/DCIM/7H_PRECAP/*" \
    2>/dev/null | sort
}

capture_poll_jpg() {
  POLL_PRE=$1
  POLL_CUR=$2
  POLL_MAX=$3
  POLL_SLEEP=$4
  POLL_KIND=${5:-jpeg}
  CW_WAIT=0
  NEWF=""
  while [ "$CW_WAIT" -lt "$POLL_MAX" ]; do
    [ "$POLL_SLEEP" = "0" ] || busybox sleep "$POLL_SLEEP" 2>/dev/null || sleep 1
    capture_inventory "$POLL_KIND" > "$POLL_CUR"
    NEWF=$(awk 'FILENAME==ARGV[1]{a[$0]=1;next} !a[$0]' "$POLL_PRE" "$POLL_CUR" 2>/dev/null | tail -n 1)
    if [ -n "$NEWF" ] && [ -s "$NEWF" ]; then
      if [ "$POLL_SLEEP" = "0" ]; then
        return 0
      fi
      SZ1=$(busybox wc -c < "$NEWF" 2>/dev/null || echo 0)
      busybox sleep 0.25 2>/dev/null || true
      SZ2=$(busybox wc -c < "$NEWF" 2>/dev/null || echo 0)
      if [ "$SZ1" = "$SZ2" ] && [ "$SZ2" -gt 1024 ]; then
        return 0
      fi
    fi
    NEWF=""
    CW_WAIT=$((CW_WAIT + 1))
  done
  return 1
}

capture_has_new_srw() {
  SRW_PRE=$1
  SRW_CUR=$2
  busybox find "$SD_ROOT/DCIM" -maxdepth 2 -type f -iname '*.srw' \
    ! -path "$SD_ROOT/DCIM/1017HACK/*" ! -path "$SD_ROOT/DCIM/7HACK/*" ! -path "$SD_ROOT/DCIM/7H_PRECAP/*" \
    2>/dev/null | sort > "$SRW_CUR"
  NEW_SRW=$(awk 'FILENAME==ARGV[1]{a[$0]=1;next} !a[$0]' "$SRW_PRE" "$SRW_CUR" 2>/dev/null | tail -n 1)
  [ -n "$NEW_SRW" ]
}

capture_wait_jpgs() {
  CW_N=${1:-4}
  CW_USER_FIRST=${2:-0}
  CW_INIT_PRE=${3:-}
  CW_INIT_SRW=${4:-}
  CAPTURED_FILES=""
  CW_GOT=0
  CW_ERR=""
  PRE_LIST=/tmp/7h-cap-pre.$$
  CUR_LIST=/tmp/7h-cap-cur.$$
  PRE_SRW=/tmp/7h-cap-presrw.$$
  CUR_SRW=/tmp/7h-cap-cursrw.$$
  if [ "$SEVENH_FAST_TEST" = "1" ]; then
    if [ -n "$SEVENH_ST" ]; then
      CW_I=0
      while [ "$CW_I" -lt "$CW_N" ]; do
        "$SEVENH_ST" app nx capture single >/dev/null 2>&1 || true
        CW_I=$((CW_I + 1))
      done
    else
      "$D/bin/7h-ctl" shoot "$CW_N" 10 >/dev/null 2>&1 || { CW_ERR="7h-ctl shoot failed"; return 1; }
    fi
    CAPTURED_FILES=$(latest_jpgs "$CW_N")
    return 0
  fi
  ST_CMD=${SEVENH_ST:-/usr/bin/st}
  if [ "$SEVENH_FAST_TEST" = "poll" ]; then
    POLL_MAX=2; POLL_SLEEP=0
  else
    POLL_MAX=24; POLL_SLEEP=0.25
  fi
  CW_I=0
  while [ "$CW_I" -lt "$CW_N" ]; do
    busy_stage "Shot $((CW_I + 1))/$CW_N..."
    NEWF=""
    if [ "$CW_I" = "0" ] && [ "$CW_USER_FIRST" = "1" ] && [ -r "$CW_INIT_PRE" ] && [ -r "$CW_INIT_SRW" ]; then
      cp "$CW_INIT_PRE" "$PRE_LIST" 2>/dev/null || : > "$PRE_LIST"
      cp "$CW_INIT_SRW" "$PRE_SRW" 2>/dev/null || : > "$PRE_SRW"
      capture_poll_jpg "$PRE_LIST" "$CUR_LIST" "$POLL_MAX" "$POLL_SLEEP" || NEWF=""
      if [ -z "$NEWF" ] && capture_has_new_srw "$PRE_SRW" "$CUR_SRW"; then
        CW_ERR="Camera is in RAW-only (.SRW). Enable JPG or RAW+JPG for stacking!"
        break
      fi
    fi
    if [ -z "$NEWF" ]; then
      busybox find "$SD_ROOT/DCIM" -maxdepth 2 -type f \( -iname '*.jpg' -o -iname '*.jpeg' \) \
        ! -path "$SD_ROOT/DCIM/1017HACK/*" ! -path "$SD_ROOT/DCIM/7HACK/*" ! -path "$SD_ROOT/DCIM/7H_PRECAP/*" \
        2>/dev/null | sort > "$PRE_LIST"
      busybox find "$SD_ROOT/DCIM" -maxdepth 2 -type f -iname '*.srw' \
        ! -path "$SD_ROOT/DCIM/1017HACK/*" ! -path "$SD_ROOT/DCIM/7HACK/*" ! -path "$SD_ROOT/DCIM/7H_PRECAP/*" \
        2>/dev/null | sort > "$PRE_SRW"
      TRIG_OK=0
      if [ -n "$SEVENH_ST" ]; then
        busybox timeout -s KILL 2 "$ST_CMD" app nx capture single 9>&- >/dev/null 2>&1 && TRIG_OK=1
      else
        "$D/bin/7h-ctl" st "app nx capture single" >/dev/null 2>&1 && TRIG_OK=1
      fi
      if [ "$TRIG_OK" = "1" ]; then
        capture_poll_jpg "$PRE_LIST" "$CUR_LIST" "$POLL_MAX" "$POLL_SLEEP" || NEWF=""
      fi
      if [ -z "$NEWF" ] && capture_has_new_srw "$PRE_SRW" "$CUR_SRW"; then
        CW_ERR="Camera is in RAW-only (.SRW). Enable JPG or RAW+JPG for stacking!"
        break
      fi
      if [ -z "$NEWF" ]; then
        if command -v job_shutter_push >/dev/null 2>&1; then
          job_shutter_push s1 >/dev/null 2>&1 || { CW_ERR="Half press failed"; break; }
          [ "$POLL_SLEEP" = "0" ] || job_run busybox sleep 0.5 2>/dev/null
          JOB_S2=1
          job_st key click s2 >/dev/null 2>&1 || { CW_ERR="Shutter failed"; break; }
          [ "$POLL_SLEEP" = "0" ] || job_run busybox sleep 0.25 2>/dev/null
          job_shutter_release >/dev/null 2>&1 || { CW_ERR="Shutter release could not be verified"; break; }
        else
          "$ST_CMD" key push s1 >/dev/null 2>&1
          "$ST_CMD" key click s2 >/dev/null 2>&1
          "$ST_CMD" key release s1 >/dev/null 2>&1
        fi
        capture_poll_jpg "$PRE_LIST" "$CUR_LIST" "$POLL_MAX" "$POLL_SLEEP" || NEWF=""
      fi
      if [ -z "$NEWF" ] && capture_has_new_srw "$PRE_SRW" "$CUR_SRW"; then
        CW_ERR="Camera is in RAW-only (.SRW). Enable JPG or RAW+JPG for stacking!"
        break
      fi
    fi
    if [ -n "$NEWF" ]; then
      CAPTURED_FILES="${CAPTURED_FILES:+$CAPTURED_FILES
}$NEWF"
      CW_GOT=$((CW_GOT + 1))
    else
      CW_ERR="Shutter produced 0 new JPGs ($CW_GOT/$CW_N). Check Shooting mode & AF!"
      break
    fi
    CW_I=$((CW_I + 1))
  done
  rm -f "$PRE_LIST" "$CUR_LIST" "$PRE_SRW" "$CUR_SRW"
  [ "$CW_GOT" -eq "$CW_N" ]
}
