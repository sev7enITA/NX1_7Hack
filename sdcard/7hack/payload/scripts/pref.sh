# Sourced: Samsung preference switches (prefman section 0 only; section 1 resets the camera).
# pref_on <offset> <value>: journal the original value once (state/prefs.orig), then set it.
# pref_off <offset>: put the journaled original back (0 if none was recorded).
pref_on() {
  J=$D/state/prefs.orig; mkdir -p $D/state
  if ! grep -q "^$1 " $J 2>/dev/null; then
    V=$(prefman get 0 $1 l 2>/dev/null | sed -n 's/.*value = \([0-9]*\).*/\1/p' | head -1)
    [ -n "$V" ] && echo "$1 $V" >> $J && sync
  fi
  prefman set 0 $1 l $2 >/dev/null 2>&1
}
pref_off() {
  V=$(sed -n "s/^$1 \([0-9]*\)\$/\1/p" $D/state/prefs.orig 2>/dev/null | head -1)
  prefman set 0 $1 l ${V:-0} >/dev/null 2>&1; true
}
