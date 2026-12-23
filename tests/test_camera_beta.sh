#!/bin/sh
# Linux (including an ARM guest) with BusyBox. All camera operations use fixtures.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
STAGED="$ROOT/sdcard/7hack"
SCRIPTS="$STAGED/payload/scripts"
TEST_BUSYBOX=${TEST_BUSYBOX:-$(command -v busybox)}
TEST_JOB_CTL=${TEST_JOB_CTL:-$ROOT/build/bin/7h-ctl}
TMP=$(mktemp -d)
WATCHER=""
EXPOSURE=""
PUBLISHER=""
cleanup() {
  result=$?
  if [ "$result" -ne 0 ]; then
    for log in "$TMP/run/start.log" "$TMP/start.stdout" "$TMP/bulb.log" "$TMP/encode.log"; do
      if [ -f "$log" ]; then printf '\n%s\n' "$log"; tail -40 "$log"; fi
    done
  fi
  for pid in "$WATCHER" "$EXPOSURE" "$PUBLISHER"; do
    [ -z "$pid" ] || kill -TERM "$pid" 2>/dev/null || true
  done
  rm -rf "$TMP"
}
trap cleanup 0
test -x "$TEST_BUSYBOX"
test -x "$TEST_JOB_CTL"
mkdir -p "$TMP/run/bin" "$TMP/run/payload/bin" "$TMP/run/payload/scripts/auto" \
         "$TMP/run/payload/www/cgi-bin" "$TMP/sd/7hack" "$TMP/opt/7hack/state" "$TMP/bin"
ln -sf "$TEST_BUSYBOX" "$TMP/bin/busybox"
cat > "$TMP/run/bin/busybox" <<'STUB'
#!/bin/sh
# Never send a system-wide kill in the boot fixture.
[ "$1" != killall ] || exit 1
exec busybox "$@"
STUB
cp "$SCRIPTS/defaults" "$SCRIPTS/splash.sh" "$SCRIPTS/pref.sh" "$SCRIPTS/restore_prefs.sh" "$TMP/run/payload/scripts/"
cp "$ROOT/VERSION" "$TMP/run/VERSION"
cp "$ROOT/VERSION" "$TMP/run/payload/VERSION"
printf '1.41\n' > "$TMP/run/supported_fw.txt"
printf old > "$TMP/opt/7hack/VERSION"
printf '0\n' > "$TMP/usb"
printf 'saved\n' > "$TMP/opt/7hack/state/carry"
cat > "$TMP/run/payload/bin/7h-keys" <<'KEYS'
#!/bin/sh
echo 7h-keys > "/proc/$$/comm"
echo "$$" > "$KEYS_PID_FILE"
while :; do sleep 0.1; done
KEYS
cat > "$TMP/run/payload/init" <<'INIT'
#!/bin/sh
if [ "${NO_WATCHER:-0}" != 1 ]; then "${0%/*}/bin/7h-keys" & fi
exit 0
INIT
: > "$TMP/run/payload/www/cgi-bin/7h"
chmod +x "$TMP/run/bin/busybox" "$TMP/run/payload/bin/7h-keys" "$TMP/run/payload/init"
export PATH="$TMP/bin:$PATH"
export RUN="$TMP/run" H="$TMP/sd/7hack" SD="$TMP/sd" OPTU="$TMP/opt" VERSION_INFO="$TMP/version.info"
export USB_ONLINE="$TMP/usb" KEYS_PID_FILE="$TMP/keys.pid" NO_OSD=1 START_SETTLE=1 BUTTON_WAIT=0 FACTORY_EXIT_WAIT=0
start() { sh "$STAGED/start.sh" >"$TMP/start.stdout" 2>&1; }

printf '99.99\nNX1\n' > "$VERSION_INFO"
if start; then echo 'FAIL unsupported firmware started'; exit 1; fi
test "$(cat "$OPTU/7hack/VERSION")" = old
test ! -e "$KEYS_PID_FILE"
grep -q 'UNSUPPORTED_BODY model=NX1 firmware=99.99' "$RUN/start.log"
printf '1.41\nNX500\n' > "$VERSION_INFO"
if start; then echo 'FAIL unsupported model started'; exit 1; fi
test "$(cat "$OPTU/7hack/VERSION")" = old
grep -q 'UNSUPPORTED_BODY model=NX500 firmware=1.41' "$RUN/start.log"
echo 'PASS unsupported firmware/model refused before payload replacement'

printf '1.41\r\nNX1\r\n' > "$VERSION_INFO"
touch "$SD/7hack-off"
start
test "$(cat "$OPTU/7hack/VERSION")" = old
rm "$SD/7hack-off"
echo 'PASS kill switch prevents activation'

mkdir -p "$TMP/leds/status"
printf '1\n' > "$TMP/leds/status/brightness"
printf 'none [timer]\n' > "$TMP/leds/status/trigger"
touch "$SD/7hack-splash-only"
SEVENH_LEDS_DIR="$TMP/leds" start
test "$(cat "$OPTU/7hack/VERSION")" = old
test ! -e "$KEYS_PID_FILE"
grep -q 'start_result=SPLASH_ONLY' "$RUN/start.log"
grep -Fq 'led=status brightness=1 trigger=none [timer]' "$RUN/start.log"
test "$(cat "$TMP/leds/status/brightness")" = 1
rm "$SD/7hack-splash-only"
echo 'PASS splash-only isolates the watcher and records LED state without writing it'

NO_WATCHER=1 start && { echo 'FAIL missing watcher returned success'; exit 1; }
test "$(cat "$OPTU/7hack/VERSION")" = old
test -f "$SD/7hack-off"
grep -q start_result=NO_KEYS "$RUN/start.log"
rm "$SD/7hack-off"
echo 'PASS failed watcher rolls back and arms kill switch'

start
WATCHER=$(cat "$KEYS_PID_FILE")
test "$(cat "$OPTU/7hack/VERSION")" = "$(cat "$ROOT/VERSION")"
test "$(cat "$OPTU/7hack/state/carry")" = saved
test "$(cat "$OPTU/7hack.prev/VERSION")" = old
echo 'PASS supported activation preserves state and previous payload'

test ! -f "$OPTU/7hack/scripts/auto/splash.sh"
test ! -f "$OPTU/7hack/scripts/auto/boot_blink.sh"
echo 'PASS startup excludes persistent splash and LED scripts'

cat > "$TMP/bin/prefman" <<'PREF'
#!/bin/sh
case "$1" in
  get) printf 'value = %s\n' "$(cat "$TEST_PREF_VALUE")" ;;
  set) printf '%s\n' "$5" > "$TEST_PREF_VALUE" ;;
esac
PREF
chmod +x "$TMP/bin/prefman"
export TEST_PREF_VALUE="$TMP/pref-value"
printf '0\n' > "$TEST_PREF_VALUE"
printf '0x210 2\n' > "$OPTU/7hack/state/prefs.orig"
touch "$SD/7hack-restore"
start
test "$(cat "$TEST_PREF_VALUE")" = 2
test ! -s "$OPTU/7hack/state/prefs.orig"
test -f "$SD/7hack-off"
test ! -e "$SD/7hack-restore"
grep -q start_result=RESTORED "$RUN/start.log"
echo 'PASS recovery verifies preference and disables next boot'

mkdir -p "$TMP/runtime/scripts" "$TMP/runtime/bin" "$SD/DCIM/100PHOTO"
for name in env pref native_look stack_common stop_job bulb ettr jpeg_comp splash lut_develop EV_OK live_nd astro_stack live_composite live_gnd focus_merge superres remote_shoot; do cp "$SCRIPTS/$name.sh" "$TMP/runtime/scripts/"; done
ln -sf "$TEST_BUSYBOX" "$TMP/runtime/bin/busybox"
ln -sf "$TEST_JOB_CTL" "$TMP/runtime/bin/7h-ctl"
cat > "$TMP/runtime/bin/popup_timeout" <<'MSG'
#!/bin/sh
exit 0
MSG
cat > "$TMP/bin/camera-stub" <<'CAMERA'
#!/bin/sh
printf '%s\n' "$*" >> "$CAMERA_LOG"
case "$*" in
  'app nx capture quality '*) exit 7 ;;
  *) exit 0 ;;
esac
CAMERA
chmod +x "$TMP/runtime/bin/popup_timeout" "$TMP/bin/camera-stub"
export SEVENH_D="$TMP/runtime" SEVENH_SD="$SD" SEVENH_ST="$TMP/bin/camera-stub"
export SEVENH_BUSY_FILE="$TMP/busy" CAMERA_LOG="$TMP/camera.log" SEVENH_FAST_TEST=1 NX7_TEST_MSG=1
await_line() {
  n=0
  until grep -Fqx "$1" "$2" 2>/dev/null; do
    n=$((n + 1))
    [ "$n" -lt 100 ] || return 1
    busybox sleep .05
  done
}
busybox setsid sh "$SEVENH_D/scripts/bulb.sh" 20 >"$TMP/bulb.log" 2>&1 &
EXPOSURE=$!
await_line 'key push s2' "$CAMERA_LOG"
stop=$(sh "$SEVENH_D/scripts/stop_job.sh")
case "$stop" in 'stop_job_ok stopped=1'*) ;; *) echo "$stop"; exit 1 ;; esac
wait "$EXPOSURE" || test "$?" -eq 130
EXPOSURE=""
test "$(tail -n 2 "$CAMERA_LOG")" = "$(printf 'key release s2\nkey release s1')"
test ! -e "$SEVENH_BUSY_FILE"
echo 'PASS Stop during Bulb releases both keys before confirmation'

# Even an existing process must never receive signals from a stale record.
sleep 15 &
EXPOSURE=$!
set -- $(sh -c '. "$SEVENH_D/scripts/env.sh"; job_identity "$1"' sh "$EXPOSURE")
printf 'PID=%s\nPGID=%s\nSESSION=%s\nTOKEN=not-current\n' "$EXPOSURE" "$1" "$2" > "$SEVENH_BUSY_FILE"
sh "$SEVENH_D/scripts/stop_job.sh" | grep -q '^stop_job_ok stopped=0'
kill -0 "$EXPOSURE"
kill -TERM "$EXPOSURE"
wait "$EXPOSURE" 2>/dev/null || true
EXPOSURE=""
rm "$SEVENH_BUSY_FILE"
echo 'PASS Stop ignores a stale job record with a live PID'

cat > "$SEVENH_D/bin/7h-stack" <<'STACK'
#!/bin/sh
printf 'partial JPEG\n' > "$2"
printf 'encoding\n' >> "$CAMERA_LOG"
sleep 20
STACK
chmod +x "$SEVENH_D/bin/7h-stack"
cat > "$TMP/encode" <<'JOB'
#!/bin/sh
. "$SEVENH_D/scripts/env.sh"
. "$SEVENH_D/scripts/stack_common.sh"
busy_watch_start 'test encoder' 'encoding' || exit 1
run_stack composite "$1" x y
JOB
final="$TMP/final.jpg"
busybox setsid sh "$TMP/encode" "$final" >"$TMP/encode.log" 2>&1 &
PUBLISHER=$!
await_line encoding "$CAMERA_LOG"
sh "$TMP/encode" "$TMP/second.jpg" && { echo 'FAIL competing worker acquired active lock'; exit 1; }
sh "$SEVENH_D/scripts/stop_job.sh" | grep -q '^stop_job_ok stopped=1'
wait "$PUBLISHER" || test "$?" -eq 130
PUBLISHER=""
test ! -e "$final"
test -z "$(find "$TMP" -name '*.7h-part.*' -print)"
echo 'PASS concurrent job refused and cancelling an encode removes partial file'

touch -t 202612100100 "$SD/DCIM/100PHOTO/SAM_9998.JPG"
if sh "$SEVENH_D/scripts/live_nd.sh" 4 >/dev/null 2>&1; then echo 'FAIL live_nd accepted 1 JPEG'; exit 1; fi
if sh "$SEVENH_D/scripts/astro_stack.sh" 6 >/dev/null 2>&1; then echo 'FAIL astro_stack accepted 1 JPEG'; exit 1; fi
touch -t 202612100200 "$SD/DCIM/100PHOTO/SAM_0001.JPG"
selected=$(sh -c '. "$SEVENH_D/scripts/env.sh"; . "$SEVENH_D/scripts/stack_common.sh"; latest_jpgs 1')
test "${selected##*/}" = SAM_0001.JPG
touch -t 202612100300 "$SD/DCIM/100PHOTO/SAM_9999.JPG" "$SD/DCIM/100PHOTO/SAM_0002.JPG"
selected_same_sec=$(sh -c '. "$SEVENH_D/scripts/env.sh"; . "$SEVENH_D/scripts/stack_common.sh"; latest_jpgs 1')
test "${selected_same_sec##*/}" = SAM_0002.JPG
rm -f "$SD/DCIM/100PHOTO/SAM_9999.JPG" "$SD/DCIM/100PHOTO/SAM_0002.JPG"
sh "$SEVENH_D/scripts/jpeg_comp.sh" set none && { echo 'FAIL camera rejection announced success'; exit 1; }
test ! -e "$SEVENH_D/config/jpeg_comp"
echo 'PASS chronological selection and JPEG preset rejection'

cat > "$SEVENH_D/bin/7h-popup" <<'POPUP'
#!/bin/sh
printf '%s | %s\n' "$1" "$2" >> "$TEST_POPUP_LOG"
POPUP
cat > "$TMP/bin/monitor" <<'MONITOR'
#!/bin/sh
printf '%s\n' "$*" >> "$CAMERA_LOG"
printf '\000%s\n' "$TEST_MONITOR"
MONITOR
chmod +x "$SEVENH_D/bin/7h-popup" "$TMP/bin/monitor"
cp "$ROOT/VERSION" "$SEVENH_D/VERSION"
export TEST_POPUP_LOG="$TMP/popup.log" SEVENH_SPLASH_MARKER="$TMP/splash"
boot_splash() {
  NX7_BOOT=1 SEVENH_ST="$TMP/bin/monitor" TEST_MONITOR="$1" sh "$SEVENH_D/scripts/splash.sh"
}
boot_splash EVF
test ! -e "$TEST_POPUP_LOG"
boot_splash LCD
boot_splash LCD
test "$(cat "$TEST_POPUP_LOG")" = "--splash | $SEVENH_D/art/startup.rgb"
! grep -q 'app led' "$CAMERA_LOG"
echo 'PASS splash appears once on the ready LCD and never requests LED or display changes'

cat > "$SEVENH_D/bin/7h-stack" <<'COPY'
#!/bin/sh
printf '%s | %s\n' "$1" "$4" >> "$TEST_JOB_LOG"
printf 'graded JPEG\n' > "$3"
COPY
cat > "$SEVENH_D/bin/7h-viewer" <<'VIEWER'
#!/bin/sh
test "$1" = --look-preview && test -s "$2" && test -s "$3" &&
  printf 'compare %s | %s\n' "$2" "$4" >> "$TEST_JOB_LOG"
VIEWER
chmod +x "$SEVENH_D/bin/7h-stack" "$SEVENH_D/bin/7h-viewer"
export TEST_JOB_LOG="$TMP/look.log"
SRC="$SD/DCIM/100PHOTO/SAM_0001.JPG"
printf 'original JPEG\n' > "$SRC"
touch -t 202612100200 "$SRC"
SEVENH_ST="$TMP/bin/monitor" TEST_MONITOR=LCD
export SEVENH_ST TEST_MONITOR
LUT_SCRIPT="$SEVENH_D/scripts/lut_develop.sh"
sh "$LUT_SCRIPT" select builtin:tri-x 'Punchy B&W'
test ! -e "$TEST_JOB_LOG"
should_have=$(find "$SD/DCIM" -type f | wc -l)
busybox setsid sh "$LUT_SCRIPT" preview
test "$(find "$SD/DCIM" -type f | wc -l)" = "$should_have"
grep -Fxq "lut-preview | $SRC" "$TEST_JOB_LOG"
grep -Fxq "compare $SRC | Punchy B&W" "$TEST_JOB_LOG"
busybox setsid sh "$LUT_SCRIPT" develop
grep -Fxq "lut | $SRC" "$TEST_JOB_LOG"
test "$(cat "$SRC")" = 'original JPEG'
test "$(cat "$SD/DCIM/1017HACK/LUT_0001.JPG")" = 'graded JPEG'
test ! -e "$SEVENH_BUSY_FILE"
test -z "$(find /tmp -maxdepth 1 -name '7h-look.*')"
echo 'PASS selecting a look is idle, preview is temporary, and full-size export preserves the original'

printf '2\n' > "$TEST_PREF_VALUE"
sh "$SEVENH_D/scripts/native_look.sh" sample
grep -q 'pw_type=2 smart_filter=2 af_lamp=2' "$SD/7hack/logs/samsung-look.log"
test "$(cat "$TEST_PREF_VALUE")" = 2
echo 'PASS native look logger records the Samsung preference state without changing it'

export SEVENH_SD="$TMP/SD card" STACK_ARGS="$TMP/stack-args"
mkdir -p "$SEVENH_SD/DCIM/101 PHOTO"
first="$SEVENH_SD/DCIM/101 PHOTO/SAM 0001.JPG"
second="$SEVENH_SD/DCIM/101 PHOTO/SAM 0002.JPG"
printf "first frame\n" > "$first"
touch -t 202612100200 "$first"
cat > "$SEVENH_D/bin/7h-stack" <<'STACK'
#!/bin/sh
printf '%s\n' "$@" > "$STACK_ARGS"
case "$1" in
  nd|composite|focus-merge) out=$2 ;;
  astro|superres) out=$3 ;;
  gnd) out=$4 ;;
  *) exit 2 ;;
esac
printf 'fixture output\n' > "$out"
STACK
check_jpeg_stacks() {
  for mode in live_nd live_composite astro_stack focus_merge live_gnd superres; do
    rm -f "$STACK_ARGS"
    : > "$TEST_POPUP_LOG"
    if [ "$mode" = superres ]; then set -- merge; else set --; fi
    if result=$(sh "$SEVENH_D/scripts/$mode.sh" "$@" 2>&1); then
      test -f "$second"
      printf '%s\n' "$result" | grep -q 'frames=2'
      test "$(tail -n 2 "$STACK_ARGS")" = "$(printf '%s\n%s\n' "$first" "$second")"
    else
      test ! -f "$second"
      test ! -e "$STACK_ARGS"
      grep -q 'Need' "$TEST_POPUP_LOG"
    fi
  done
}
check_jpeg_stacks
printf "second frame\n" > "$second"
touch -t 202612100201 "$second"
check_jpeg_stacks
echo 'PASS all six stack modes count and preserve paths containing spaces'

CGI="$STAGED/payload/www/cgi-bin/7h"
resp=$(REQUEST_METHOD=POST REMOTE_ADDR=127.0.0.1 HTTP_HOST=other.example QUERY_STRING=a=shoot sh "$CGI")
echo "$resp" | grep -q '^Status: 403'
resp=$(REQUEST_METHOD=GET REMOTE_ADDR=127.0.0.1 HTTP_HOST=127.0.0.1:8080 QUERY_STRING=a=shoot sh "$CGI")
echo "$resp" | grep -q '^Status: 403'
resp=$(REQUEST_METHOD=GET REMOTE_ADDR=127.0.0.1 HTTP_HOST=127.0.0.1:8080 QUERY_STRING=a=mod sh "$CGI")
echo "$resp" | grep -q '^Status: 404'
mkdir -p "$TMP/studio"
printf 'testNonce\n' > "$TMP/studio/nonce"
cat > "$TMP/bin/capture-stub" <<'CAMERA'
#!/bin/sh
printf '%s\n' "$*" >> "$CAMERA_LOG"
if [ "$*" = 'key release s2' ] && [ -n "$SHOT_EXT" ]; then
  {
    case "$SHOT_EXT" in JPG) printf '\377\330\377\340' ;; SRW) printf 'II\052\000' ;; esac
    busybox dd if=/dev/zero bs=2048 count=1 2>/dev/null
    [ "$SHOT_EXT" != JPG ] || printf '\377\331'
  } > "$SEVENH_SD/DCIM/101 PHOTO/SAM 0003.$SHOT_EXT"
fi
CAMERA
chmod +x "$TMP/bin/capture-stub"
remote_shot() {
  REQUEST_METHOD=POST REMOTE_ADDR=127.0.0.1 HTTP_HOST=127.0.0.1:8080 SHOT_EXT="$1" \
    SEVENH_CAPTURE_TIMEOUT_MS=3500 SEVENH_STUDIO_RUN="$TMP/studio" SEVENH_ST="$TMP/bin/capture-stub" QUERY_STRING='a=shoot&nonce=testNonce' sh "$CGI"
}
resp=$(remote_shot '')
printf '%s\n' "$resp" | grep -q '^Status: 503'
printf '%s\n' "$resp" | grep -q 'nessun nuovo JPEG o RAW'
test ! -e "$SEVENH_BUSY_FILE"
for ext in JPG SRW; do
  resp=$(remote_shot "$ext")
  printf '%s\n' "$resp" | grep -q "^Scatto salvato sulla SD: SAM 0003\.$ext\$"
  test -s "$SEVENH_SD/DCIM/101 PHOTO/SAM 0003.$ext"
  test "$(tail -n 4 "$CAMERA_LOG")" = "$(printf 'key push s1\nkey push s2\nkey release s2\nkey release s1')"
  test ! -e "$SEVENH_BUSY_FILE"
done
echo 'PASS Studio validates access, requires a new file, confirms JPEG/RAW and releases the shutter'
