#!/bin/sh
# Explicit actions only. Never copy a persistent startup script.
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
. "$D/scripts/pref.sh"
fail() { busy_watch_stop; msg "$1" 4; exit 1; }
JOB_NO_PILL=1
busy_watch_start 'Camera mod' 'Checking settings' || exit 1
case "$1" in
  screen)
    card=${SEVENH_SD:-$SD}
    flag="$card/save_screen_enable.txt"
    owned="$card/7hack/screen.created"
    [ -d "$card/7hack" ] || fail "No 7Hack card"
    case "$2" in
      on)
        [ ! -e "$flag" ] || fail "Screenshot marker already exists. Left untouched."
        (set -C; : > "$owned") || fail "Cannot record screenshot ownership"
        if ! (set -C; : > "$flag"); then
          rm -f "$owned"
          fail "Could not save screenshot marker"
        fi
        result='Screenshot marker created' ;;
      restore)
        [ -f "$owned" ] && [ -f "$flag" ] && [ ! -s "$flag" ] || fail "No unmodified 7Hack marker to remove"
        rm -f "$flag" "$owned" || fail "Could not restore screenshot marker"
        result='Screenshot marker removed' ;;
      *) exit 2 ;;
    esac ;;
  nolens|norec|status)
    tool=$(command -v prefman) || fail "Samsung preferences unavailable"
    prefman() { busybox timeout -s KILL 2 "$tool" "$@" 9>&-; }
    case "$1" in
      nolens) offset=0x3071; name='Release without lens' ;;
      norec) offset=0x306d; name='Recording limit bypass' ;;
      status)
        lens=$(pref_read 0x3071) || lens=unknown
        movie=$(pref_read 0x306d) || movie=unknown
        busy_watch_stop
        saved_lens=no; saved_movie=no
        grep -q '^0x3071 ' "$D/state/prefs.orig" 2>/dev/null && saved_lens=yes
        grep -q '^0x306d ' "$D/state/prefs.orig" 2>/dev/null && saved_movie=yes
        msg "No lens: $lens (restore: $saved_lens). Limit bypass: $movie (restore: $saved_movie). 1 = enabled." 6
        [ "$lens" != unknown ] && [ "$movie" != unknown ]; exit $? ;;
    esac
    case "$2" in
      on)
        pref_on "$offset" 1 || fail "$name unconfirmed. Use Restore."
        result="$name flag = 1. Verify on camera." ;;
      restore)
        grep -q "^$offset " "$D/state/prefs.orig" 2>/dev/null || fail "No saved value for $name"
        pref_off "$offset" || fail "Restore unconfirmed. Keep preference log."
        result="$name restored" ;;
      *) exit 2 ;;
    esac ;;
  *) exit 2 ;;
esac
busy_watch_stop || exit 1
msg "$result" 4
