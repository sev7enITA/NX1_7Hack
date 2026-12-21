#!/bin/sh
# Linux/BusyBox, using a local camera stub and a fixture SD.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SCRIPTS="$ROOT/sdcard/7hack/payload/scripts"
CGI="$ROOT/sdcard/7hack/payload/www/cgi-bin/7h"
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' 0
export SEVENH_D="$TMP/device" SEVENH_SD="$TMP/sd" SEVENH_ST="$TMP/st"
export SEVENH_STUDIO_RUN="$TMP/studio" SEVENH_BUSY_FILE="$TMP/lock" SEVENH_CAPTURE_TIMEOUT_MS=4000
mkdir -p "$SEVENH_D/bin" "$SEVENH_D/scripts" "$SEVENH_SD/DCIM/100 PHOTO" "$SEVENH_STUDIO_RUN"
for script in env stack_common remote_shoot sd_benchmark bitrate; do
  cp "$SCRIPTS/$script.sh" "$SEVENH_D/scripts/"
done
ln -s "${TEST_JOB_CTL:-$ROOT/build/bin/7h-ctl}" "$SEVENH_D/bin/7h-ctl"
printf 'localNonce\n' > "$SEVENH_STUDIO_RUN/nonce"
cat > "$SEVENH_ST" <<'ST'
#!/bin/sh
printf '%s\n' "$*" >> "$SEVENH_STUDIO_RUN/st-calls"
if [ "$*" = 'util wperf' ]; then
  printf 'Write: 31 MB/s\n'
fi
if [ "$*" = 'key release s2' ]; then
  photo="$SEVENH_SD/DCIM/100 PHOTO/$FRAME"
  case "$DO" in
    pair|jpeg)
      if [ -n "$CAPTURE_JPEG" ]; then
        cp "$CAPTURE_JPEG" "$photo.JPG"
      else
        printf '\377\330\377\340image\377\331' > "$photo.JPG"
      fi ;;
    truncated) printf '\377\330\377\340image' > "$photo.JPG" ;;
  esac
  if [ "$DO" = pair ]; then
    (
      sleep 1
      { printf 'II\052\000'; busybox dd if=/dev/zero bs=2048 count=1 2>/dev/null; } > "$photo.SRW"
    ) </dev/null >/dev/null 2>&1 &
  fi
fi
exit 0
ST
chmod +x "$SEVENH_ST"

cgi() {
  REQUEST_METHOD="$1" REMOTE_ADDR=127.0.0.1 HTTP_HOST=127.0.0.1:8080 QUERY_STRING="$2" sh "$CGI"
}
export DO=pair FRAME='SAM 0001'
id=0123456789abcdef01234567
start="a=shoot&nonce=localNonce&id=$id&format=pair"
cgi POST "$start" | grep -q '^Status: 202'
cgi POST "$start" | grep -q '^Status: 202'
cgi GET "a=shot_status&id=$id" | grep -q '"state":"pending"'
n=0
until cgi GET "a=shot_status&id=$id" | grep -q '"rc":0.*SAM 0001.JPG + SAM 0001.SRW'; do
  n=$((n + 1))
  [ "$n" -lt 50 ] || { cgi GET "a=shot_status&id=$id"; exit 1; }
  sleep .15
done
[ "$(grep -c 'key push s2' "$SEVENH_STUDIO_RUN/st-calls")" = 1 ]
echo 'PASS one async request after retry, fresh status after disconnect, late SRW awaited'

export DO=jpeg FRAME='SAM 0002'
cgi POST 'a=shoot&nonce=localNonce&format=pair' > "$TMP/missing"
grep -q '^Status: 503' "$TMP/missing"
grep -q 'Scatto incompleto' "$TMP/missing"

export DO=truncated FRAME='SAM 0003'
cgi POST 'a=shoot&nonce=localNonce&format=jpeg' > "$TMP/truncated"
grep -q '^Status: 503' "$TMP/truncated"
grep -q 'nessun nuovo JPEG o RAW completo' "$TMP/truncated"
[ ! -e "$SEVENH_BUSY_FILE" ]
echo 'PASS missing RAW and truncated JPEG produce separate errors and release the job'

mkdir "$TMP/bin"
cat > "$TMP/bin/busybox" <<'BB'
#!/bin/sh
if [ "$1" = df ]; then
  printf 'Filesystem 1024-blocks Used Available Capacity Mounted on\nfixture 100 100 0 100%% /sd\n'
else
  exec /usr/bin/busybox "$@"
fi
BB
chmod +x "$TMP/bin/busybox"
PATH="$TMP/bin:$PATH" cgi POST 'a=shoot&nonce=localNonce&format=jpeg' > "$TMP/full"
grep -q '^Status: 503' "$TMP/full"
grep -q 'SD piena' "$TMP/full"
[ "$(grep -c 'key push s2' "$SEVENH_STUDIO_RUN/st-calls")" = 3 ]
echo 'PASS zero space is reported before actuating the shutter'

NX7_TEST_MSG=1 sh "$SEVENH_D/scripts/sd_benchmark.sh" write
grep -q '248 Mbps' "$SEVENH_SD/7hack/logs/sd-benchmark.tsv"

export SEVENH_KEYS_DEVS="$TMP/keys" SEVENH_FAST_TEST=1
python3 - "$SEVENH_KEYS_DEVS" <<'PY'
import struct
import sys
with open(sys.argv[1], "wb") as stream:
    for value in (1, 0):
        stream.write(struct.pack("<iiHHi", 0, 0, 1, 126, value))
PY
(
  until grep -q '^STAGE=Waiting for the burst' "$SEVENH_BUSY_FILE" 2>/dev/null; do sleep .05; done
  if [ -n "${CAPTURE_JPEG:-}" ]; then
    cp "$CAPTURE_JPEG" "$SEVENH_SD/DCIM/100 PHOTO/SAM 0004.JPG"
  else
    printf '\377\330\377\340image\377\331' > "$SEVENH_SD/DCIM/100 PHOTO/SAM 0004.JPG"
  fi
  sleep .5
  cp "$SEVENH_SD/DCIM/100 PHOTO/SAM 0004.JPG" "$SEVENH_SD/DCIM/100 PHOTO/SAM 0005.JPG"
) &
publisher=$!
if ! NX7_TEST_MSG=1 sh "$SEVENH_D/scripts/sd_benchmark.sh" burst jpeg 2; then
  kill "$publisher" 2>/dev/null || true
  exit 1
fi
wait "$publisher"
awk -F '\t' '$2=="burst" && $5=="complete" && $8>=1000 && $9==2 {ok=1} END{exit !ok}' \
  "$SEVENH_SD/7hack/logs/sd-benchmark.tsv"
echo 'PASS SD write throughput and release-to-stable burst drain are logged separately'

if [ -n "${CAPTURE_SESSION:-}" ]; then
  mkdir -p "$CAPTURE_SESSION"
  cp -R "$SEVENH_SD/DCIM" "$SEVENH_SD/7hack" "$CAPTURE_SESSION/"
fi
