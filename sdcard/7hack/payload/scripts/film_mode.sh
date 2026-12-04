#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
. "$D/scripts/pref.sh"
# Film Mode: disables Quick View playback (APPPREF_Q_VIEW 0x210 = 0) and tracks a 36-frame roll counter.

mkdir -p "$D/state"
ROLL="$D/state/film.roll"

case "${1:-on}" in
  tick)
    C=$(cat "$ROLL" 2>/dev/null || echo 0)
    C=$((C + 1))
    echo "$C" > "$ROLL"
    echo "film_frame=$C/36"
    [ "$C" -ge 36 ] && msg "Film roll finished (36/36)! Rewind in Photo > Film Mode" 4
    ;;
  reset)
    echo 0 > "$ROLL"
    msg "New 36-exp film roll loaded (0/36)" 3
    ;;
  on|*)
    pref_on 0x210 0
    "${SEVENH_ST:-/usr/bin/st}" cap capdtm setusr 49 0x0310000 >/dev/null 2>&1 || true
    [ -f "$ROLL" ] || echo 0 > "$ROLL"
    C=$(cat "$ROLL" 2>/dev/null || echo 0)
    mod_off_clear film_mode.sh
    echo "film_mode=on qview=0 roll=$C/36"
    is_auto || msg "Film Mode ON: Q-View off ($C/36)" 3
    ;;
esac
