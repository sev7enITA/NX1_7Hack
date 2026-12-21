#!/bin/sh
# Mod (OFF by default): higher video bitrates, in RAM only.
#
# The stock movie library of fw 1.41 (libmmutil_movie.so.0.0.0, loaded by di-camera-app) caps the bitrate in
# mm_util_movie_video_bit_rate(): five constants, one per quality (Pro, HQ) and movie size. This rewrites those
# five instructions in the running copy of the library, at the same places and with the same encoding as NX-KS2
# does on NX1 1.41. Nothing is written to the camera: the stock values are back after a cold boot, or now with
# "stock". Every write is verified: the four bytes found must be the stock instruction or a bitrate constant
# written by this script, otherwise nothing is touched (another firmware, another library).
#   bitrate.sh                       the saved profile (the first time: the NX-KS2 values 160 / 180 / 90 / 90 / 90)
#   bitrate.sh nxks2 | stock         those values, applied and saved as the profile
#   bitrate.sh set <cap> <Mbps>      one cap of the profile, applied (35..400, like NX-KS2)
#   bitrate.sh status                what is in memory now
# Caps: pro1 = Pro quality, 4K and Full HD · pro2 = Pro, smaller sizes · hq1 = HQ, 4K and Full HD ·
#       hq2 = HQ, HD · hq3 = HQ, smaller sizes   (the names and the mapping are NX-KS2's)
# A cap is a ceiling the encoder may use: heat, card speed and "card too slow" errors are yours.
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

LIB=libmmutil_movie.so.0.0.0
# cap:offset of the instruction in the library file (its runtime address = load address + offset)
TABLE="pro1:0x9dc pro2:0xa24 hq1:0x83a hq2:0x936 hq3:0xa38"
STOCK="pro1=80 pro2=60 hq1=50 hq2=37 hq3=25"
NXKS2="pro1=160 pro2=180 hq1=90 hq2=90 hq3=90"
CINEMA4K="pro1=200 pro2=180 hq1=120 hq2=100 hq3=90"
FHD120="pro1=160 pro2=180 hq1=110 hq2=110 hq3=90"
CONF=$D/state/bitrate.conf
TMP=/tmp/7hack-bitrate.$$

label() {
  case "$1" in
    pro1) echo "Pro 4K/FHD";;  pro2) echo "Pro small";;  hq1) echo "HQ 4K/FHD";;  hq2) echo "HQ HD";;  hq3) echo "HQ small";;
  esac
}

# the four bytes of "movt r3, #hi": the high half of the bitrate in bit/s (the low half stays stock).
# The five stock instructions are reproduced exactly by this (80 -> c0f2c443 and so on).
movt() {
  hi=$(( $1 * 1000000 / 65536 ))
  printf '%02x%02x%02x%02x' $(( 0xc0 | (hi >> 12) )) $(( 0xf2 | (((hi >> 11) & 1) << 2) )) $(( hi & 255 )) $(( (((hi >> 8) & 7) << 4) | 3 ))
}

mbps_of() {   # the four bytes -> Mbps (rounded)
  imm4=$(( 0x$(printf '%s' "$1" | cut -c1-2) & 15 )); i=$(( (0x$(printf '%s' "$1" | cut -c3-4) >> 2) & 1 ))
  imm8=$(printf '%s' "$1" | cut -c5-6); imm3=$(( 0x$(printf '%s' "$1" | cut -c7-8) >> 4 ))
  hi=$(( (imm4 << 12) | (i << 11) | (imm3 << 8) | 0x$imm8 ))
  echo $(( (hi * 65536 + 500000) / 1000000 ))
}

# a "movt r3" of this library: c0f2 or c0f6, three bytes, then the low nibble of the register byte (3)
is_const() { case "$1" in c0f2???3|c0f6???3) return 0;; esac; return 1; }

want_of() {   # want_of <cap> "<cap=Mbps ...>" -> the four bytes to have
  for p in $2; do [ "${p%%=*}" = "$1" ] && { movt "${p#*=}"; return 0; }; done
  return 1
}

read5() {   # one line per cap: "<cap> <address> <bytes>"; fails if the library or one place cannot be read
  B=$(awk -v l="$LIB" '$3 == "00000000" && substr($6, length($6) - length(l) + 1) == l {print $1; exit}' "$MAPS" | cut -d- -f1)
  [ -n "$B" ] || return 1
  for e in $TABLE; do
    n=${e%%:*}; o=${e#*:}
    a=$(printf '%08x' $(( 0x$B + o )))
    r=$($D/bin/poker $PID 0x$a 2>/dev/null) || return 1
    r=${r##*:}
    [ ${#r} = 8 ] || return 1
    echo "$n $a $r"
  done
}

# apply "<cap=Mbps ...>" [tell]: make the five caps in memory match the profile. tell = popups too.
apply() {
  bad=""; out=""
  PID=${SEVENH_PID:-$(pidof di-camera-app 2>/dev/null)}; MAPS=${SEVENH_MAPS:-/proc/$PID/maps}
  if [ -z "$PID" ] || [ ! -r "$MAPS" ] || ! read5 > "$TMP"; then
    rm -f "$TMP"; echo "bitrate: the camera app or its movie library was not found: nothing changed"
    [ -z "$2" ] || msg "Camera app or movie library not found: bitrate not changed" 5; return 1
  fi
  while read -r n a cur; do          # 1. look before writing: every place must hold stock or one of our constants
    want=$(want_of "$n" "$1") || { bad="$bad $n"; continue; }
    [ "$cur" = "$want" ] || is_const "$cur" || bad="$bad $n"
  done < "$TMP"
  if [ -n "$bad" ]; then
    rm -f "$TMP"; echo "bitrate: unexpected code at$bad (not fw 1.41?): nothing changed"
    [ -z "$2" ] || msg "Unexpected code in the movie library (not fw 1.41?): bitrate not changed" 6; return 2
  fi
  while read -r n a cur; do          # 2. write, each one only if the bytes read a moment ago are still there
    want=$(want_of "$n" "$1"); [ "$cur" = "$want" ] && continue
    $D/bin/poker $PID 0x$a:$want:$cur >/dev/null 2>&1 || bad="$bad $n"
  done < "$TMP"
  rm -f "$TMP"
  read5 > "$TMP" 2>/dev/null || bad="$bad (re-read)"
  while read -r n a cur; do out="$out $(label "$n") $(mbps_of "$cur")"; done < "$TMP"
  rm -f "$TMP"
  echo "bitrate: caps now (Mbps):$out"
  [ -z "$bad" ] || { [ -z "$2" ] || msg "Bitrate: could not change$bad" 5; return 1; }
  [ -z "$2" ] || msg "Bitrate caps now (Mbps):$out" 6
  return 0
}

mkdir -p $D/state
case "$1" in
  status)
    PID=${SEVENH_PID:-$(pidof di-camera-app 2>/dev/null)}; MAPS=${SEVENH_MAPS:-/proc/$PID/maps}
    if [ -z "$PID" ] || [ ! -r "$MAPS" ] || ! read5 > "$TMP"; then
      rm -f "$TMP"; echo "bitrate: the camera app or its movie library was not found"
      msg "Camera app or movie library not found" 5; exit 1
    fi
    while read -r n a cur; do out="$out $(label "$n") $(mbps_of "$cur")"; done < "$TMP"; rm -f "$TMP"
    echo "bitrate: caps now (Mbps):$out"
    is_auto || msg "Bitrate caps now (Mbps):$out" 6 ;;
  bench)
    ST=${SEVENH_ST:-/usr/bin/st}
    B_OUT=$(busybox timeout -s KILL 30 "$ST" util wperf 2>/dev/null | tr -d '\000')
    MBPS=$(printf '%s\n' "$B_OUT" | awk '
      {
        s = tolower($0)
        if (match(s, /[0-9]+(\.[0-9]+)?[[:space:]]*mb\/s/)) {
          v = substr(s, RSTART, RLENGTH)
          sub(/[[:space:]]*mb\/s.*/, "", v)
          printf "%d\n", int(v * 8.0 + 0.5)
          exit
        }
        if (match(s, /[0-9]+(\.[0-9]+)?[[:space:]]*mbps/)) {
          v = substr(s, RSTART, RLENGTH)
          sub(/[[:space:]]*mbps.*/, "", v)
          printf "%d\n", int(v + 0.5)
          exit
        }
      }' | head -1)
    if [ -n "$MBPS" ] && [ "$MBPS" -gt 0 ] 2>/dev/null; then
      SAFE=$(( MBPS * 7 / 10 ))
      [ "$SAFE" -gt 240 ] && SAFE=240
      [ "$SAFE" -lt 35 ] && SAFE=35
      echo "bitrate: SD benchmark ${MBPS} Mbps -> safe ceiling <= ${SAFE} Mbps"
      [ -n "$SEVENH_BENCH_QUIET" ] || msg "SD speed: ${MBPS} Mbps -> safe Pro1/Pro2 cap <= ${SAFE} Mbps" 7
    elif [ -n "$B_OUT" ]; then
      LINE=$(printf '%s\n' "$B_OUT" | tr '\n' ' ' | cut -c1-110)
      echo "bitrate: wperf: $LINE"
      [ -n "$SEVENH_BENCH_QUIET" ] || msg "SD wperf: $LINE" 7
    else
      echo "bitrate: st util wperf returned no output"
      [ -n "$SEVENH_BENCH_QUIET" ] || msg "SD benchmark unavailable (st util wperf failed)" 5
      exit 1
    fi ;;
  nxks2|stock|cinema4k|fhd120)
    P=$STOCK
    [ "$1" = nxks2 ] && P=$NXKS2
    [ "$1" = cinema4k ] && P=$CINEMA4K
    [ "$1" = fhd120 ] && P=$FHD120
    apply "$P" tell && printf '%s\n' "$P" > $CONF && sync ;;
  set)
    P=$(cat $CONF 2>/dev/null); [ -n "$P" ] || P=$NXKS2
    case "$3" in ''|*[!0-9]*) echo "bitrate: usage: bitrate.sh set <pro1|pro2|hq1|hq2|hq3> <Mbps 35..400>"; exit 1;; esac
    [ "$3" -ge 35 ] && [ "$3" -le 400 ] || { echo "bitrate: 35..400 Mbps, like NX-KS2"; exit 1; }
    NEW=""; FOUND=0
    for p in $P; do
      if [ "${p%%=*}" = "$2" ]; then p="$2=$3"; FOUND=1; fi
      NEW="$NEW $p"
    done
    [ "$FOUND" = 1 ] || { echo "bitrate: unknown cap '$2' (pro1 pro2 hq1 hq2 hq3)"; exit 1; }
    apply "${NEW# }" tell && printf '%s\n' "${NEW# }" > $CONF && sync ;;
  '')
    P=$(cat $CONF 2>/dev/null); [ -n "$P" ] || P=$NXKS2
    apply "$P" ;;
  *) echo "usage: bitrate.sh [nxks2|cinema4k|fhd120|stock|status|set <cap> <Mbps>]"; exit 1 ;;
esac
