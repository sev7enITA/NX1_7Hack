#!/bin/sh
# Invoked from the staged, compatibility-checked SD payload before 7Hack starts.
D=${SEVENH_D:-/opt/usr/7hack}
. "${0%/*}/pref.sh" || exit 1
journal="$D/state/prefs.orig"
[ -f "$journal" ] || { echo "restore: no saved preferences"; exit 0; }
rc=0
for offset in 0x210 0x306d 0x3071 0x3a4 0x604 0x608; do
  if grep -Fq "$offset " "$journal"; then
    if pref_off "$offset"; then
      echo "restore: verified $offset"
    else
      echo "restore: failed to verify $offset"
      rc=1
    fi
  fi
done
if [ -s "$journal" ]; then
  echo "restore: unresolved journal entries preserved"
  rc=1
fi
exit "$rc"
