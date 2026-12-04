#!/bin/sh
# Copy a 7Hack SD package to the root of an SD card the way the camera expects it.
#
#   tools/copy-to-sd.sh <NX1-7Hack-<ver>-sdcard.zip> <card volume>      e.g. /Volumes/NO NAME or /Volumes/SDCARD
#
# Why not the Finder: on a non-Apple file system the Finder stores metadata in a "._<name>" file next to every
# file (and .DS_Store in every folder). 7Hack ignores them since 0.7.1, but a clean card is simpler to read
# and to debug. This script unpacks with unzip (no metadata files), removes the ones already on the card,
# checks the trigger files and prints what to do next. It never formats or deletes photos.
set -eu
ZIP=${1:?usage: copy-to-sd.sh <NX1-7Hack-...-sdcard.zip> <card volume>}
VOL=${2:?usage: copy-to-sd.sh <NX1-7Hack-...-sdcard.zip> <card volume>}
[ -f "$ZIP" ] || { echo "package not found: $ZIP" >&2; exit 1; }
[ -d "$VOL" ] || { echo "card not found: $VOL (unmount it first if it is not mounted)" >&2; exit 1; }
df -h "$VOL" | tail -1

# the package must be a 7Hack SD package: the trigger files are at its root
for f in info.tg nx_cs.adj 7h.sh 7hack/boot.sh 7hack/start.sh 7hack/payload/init 7hack/bin/busybox; do
  unzip -Z1 "$ZIP" | grep -qx "$f" || { echo "not a 7Hack SD package (missing $f): $ZIP" >&2; exit 1; }
done

echo "unpacking $(basename "$ZIP") onto $VOL ..."
unzip -oq "$ZIP" -d "$VOL"

# what the Finder or an earlier copy left behind
find "$VOL" -maxdepth 6 \( -name '._*' -o -name '.DS_Store' \) -type f -not -path '*/DCIM/*' -not -path '*/.Trashes/*' \
  -not -path '*/.Spotlight-V100/*' -not -path '*/.fseventsd/*' -not -path '*/.DocumentRevisions-V100/*' -delete 2>/dev/null || true
# the Finder also names the entry files of an older package "info.tg.done" or "info_DISABLED.tg" when disarmed
[ -f "$VOL/info.tg.done" ] && [ ! -f "$VOL/info.tg" ] && { echo "note: info.tg.done found, the card was disarmed earlier"; }
sync

echo "check:"
for f in info.tg nx_cs.adj 7h.sh 7hack/boot.sh 7hack/start.sh 7hack/payload/init 7hack/bin/7h-keys 7hack/bin/busybox; do
  [ -f "$VOL/$f" ] && echo "  ok      $f" || { echo "  MISSING $f" >&2; exit 1; }
done
echo "  mode    $(cat "$VOL/7hack/MODE" 2>/dev/null)"
echo "  version $(cat "$VOL/7hack/VERSION" 2>/dev/null)"
if [ -f "$VOL/7hack-off" ]; then echo "  NOTE    7hack-off is on the card: 7Hack will not start (delete the file to enable it)"; fi

cat <<EOF

Next (camera on official firmware 1.41, battery charged, USB cable unplugged from the camera):
  1. put the card in the camera
  2. switch off, take the battery out for 5 s, put it back, switch on      (cold boot: the SD trigger runs only then)
  3. watch the green text of the factory display: "7Hack ... SD trigger OK", "1/3 installing", "2/3 starting keys..."
  4. then the popup "7Hack active" and the 7Hack button at the top right of the rear screen
  Menu: swipe down from the top edge, tap the 7Hack button, press +/- twice, or hold +/- and press OK.
  Logs: SD card, folder 7hack/logs (start-*.txt, 7h-keys-status.txt).
EOF
