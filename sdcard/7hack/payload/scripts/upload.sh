#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
# Upload new photos/videos (since the last upload) to an FTP server over Wi-Fi.
# Settings in a text file on the card root, 7hack-upload.txt:  host=...  user=...  pass=...  dir=...
C=$SD/7hack-upload.txt
[ -f $C ] || { msg "Create 7hack-upload.txt on the card (host=, user=, pass=, dir=) first" 6; exit 0; }
get() { sed -n "s/^$1=//p" $C | head -1; }
HOST=$(get host); USR=$(get user); PASS=$(get pass); DIR=$(get dir)
[ -n "$HOST" ] || { msg "7hack-upload.txt: host= missing" 4; exit 0; }
mkdir -p $D/state; S=$D/state/upload.stamp; [ -f $S ] || touch -d 1970-01-01 $S 2>/dev/null || : > $S
N=0; F=0; : > /tmp/7hack-upload.new
busybox find $SD/DCIM -type f -newer $S > /tmp/7hack-upload.list 2>/dev/null
msg "Uploading $(wc -l < /tmp/7hack-upload.list) file(s) to $HOST..." 3
while read -r f; do
  if busybox ftpput -u "$USR" -p "$PASS" "$HOST" "${DIR:-.}/$(basename "$f")" "$f" 2>/dev/null; then N=$((N+1)); else F=$((F+1)); fi
done < /tmp/7hack-upload.list
[ $F = 0 ] && touch $S && sync
msg "Upload: $N sent, $F failed" 5
