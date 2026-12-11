#!/bin/sh
# Signed 7Hack payload updates and recovery on the camera's user partition.
set -eu
D=${SEVENH_D:-/opt/usr/7hack}
B=${SEVENH_OTA_BOOTSTRAP:-$D}
BB=${SEVENH_OTA_BUSYBOX:-$B/bin/busybox}
VERIFY="$B/bin/7h-ota-verify"
TRUST="$B/ota/trusted.pem"
STORE="$D-ota"
PREV="$D.ota-prev"
NEW="$D.ota-new"
INFO=${SEVENH_VERSION_INFO:-/etc/version.info}
LOCK=${SEVENH_OTA_LOCK:-/tmp/7h-ota.lock}
action=${1:-status}
umask 077

say() { printf '%s\n' "$*"; }
die() { say "$*" >&2; exit 1; }
valid_number() {
  case "$1" in ''|*[!0-9]*|0*) return 1 ;; esac
  [ "${#1}" -le 8 ]
}
supported() {
  [ "$("$BB" sed -n '1p' "$INFO" | "$BB" tr -d '\r')" = 1.41 ] &&
    [ "$("$BB" sed -n '2p' "$INFO" | "$BB" tr -d '\r')" = NX1 ]
}
reserve() {
  mkdir "$LOCK" 2>/dev/null || die 'Another OTA operation is running.'
  trap '[ -z "${incoming:-}" ] || rm -rf "$incoming"; rmdir "$LOCK"' 0
  trap 'exit 1' HUP TERM INT
}
metadata() {
  meta="$1/manifest"
  [ -s "$TRUST" ] && [ -x "$VERIFY" ] || die 'OTA trust key or verifier missing from bootstrap.'
  "$VERIFY" signature "$TRUST" "$meta" "$1/signature" || die 'Manifest signature rejected.'
  {
    IFS= read -r magic && IFS= read -r model && IFS= read -r fw &&
      IFS= read -r version && IFS= read -r sequence && IFS= read -r length &&
      IFS= read -r sha && IFS= read -r expires
  } < "$meta" || die 'Incomplete OTA manifest.'
  [ "$("$BB" wc -l < "$meta")" -eq 8 ] || die 'Unexpected manifest fields.'
  [ "$magic" = 'NX1-7HACK-OTA 1' ] && [ "$model" = model=NX1 ] &&
    [ "$fw" = firmware=1.41 ] && supported || die 'Update targets a different camera or base firmware.'
  ver=${version#version=}
  seq=${sequence#sequence=}
  bytes=${length#bytes=}
  digest=${sha#sha256=}
  [ "$ver" != "$version" ] && [ "$seq" != "$sequence" ] &&
    [ "$bytes" != "$length" ] && [ "$digest" != "$sha" ] || die 'Invalid manifest fields.'
  case "$ver" in ''|*[!0-9A-Za-z.-]*|.*|*..) die 'Invalid release version.' ;; esac
  [ "${#ver}" -le 32 ] || die 'Invalid release version.'
  valid_number "$seq" && valid_number "$bytes" && [ "$bytes" -le 25165824 ] ||
    die 'Invalid release sequence or size.'
  case "$expires" in expires=[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]) ;; *) die 'Invalid expiry.' ;; esac
  case "$digest" in *[!0-9a-f]*) die 'Invalid artifact checksum.' ;; esac
  [ "${#digest}" -eq 64 ] || die 'Invalid artifact checksum.'
  floor=$(cat "$STORE/highwater" 2>/dev/null || echo 0)
  [ "$floor" = 0 ] || valid_number "$floor" || die 'Invalid update history.'
  base=$(cat "$B/ota/SEQUENCE" 2>/dev/null) || die 'Missing bootstrap sequence.'
  valid_number "$base" || die 'Invalid bootstrap sequence.'
  [ "$seq" -gt "$floor" ] && [ "$seq" -gt "$base" ] ||
    die 'Release sequence was already used or is older.' 
}
verify_archive() {
  [ "$("$BB" wc -c < "$1/payload.tar")" -eq "$bytes" ] || die 'Incomplete or oversized payload.'
  actual=$("$BB" sha256sum "$1/payload.tar" | "$BB" cut -d ' ' -f1)
  [ "$actual" = "$digest" ] || die 'Update payload checksum failed.'
  "$VERIFY" archive "$1/payload.tar" || die 'Update archive layout rejected.'
}
atomic_value() {
  printf '%s\n' "$2" > "$1.tmp" && mv -f "$1.tmp" "$1"
}
rollback() {
  [ -d "$PREV" ] || return 1
  if [ -e "$D" ]; then
    failed="$D.ota-failed.$$"
    mv "$D" "$failed" || return 1
  fi
  if ! mv "$PREV" "$D"; then
    [ -z "${failed:-}" ] || mv "$failed" "$D"
    return 1
  fi
  rm -f "$STORE/rollback"
  sync
  say "OTA_ROLLED_BACK version=$(cat "$D/VERSION")"
}
is_busy() {
  test -s /tmp/7h-busy || test -s /tmp/7h-webjob.pid
}

case "$action" in
  receive)
    reserve
    [ -f "$D/.complete" ] && supported || die 'Install the OTA bootstrap before staging an update.'
    [ ! -e "$STORE/pending" ] && [ ! -e "$D/.ota-trial" ] ||
      die 'A pending or trial update must be resolved first.'
    mkdir -p "$STORE"
    incoming=$("$BB" mktemp -d "$STORE/upload.XXXXXX")
    count=$("$BB" dd bs=1 count=4 2>/dev/null)
    case "$count" in [0-9][0-9][0-9][0-9]) ;; *) die 'Invalid OTA transfer header.' ;; esac
    count=$(printf '%s' "$count" | "$BB" sed 's/^0*//')
    [ -n "$count" ] && [ "$count" -gt 0 ] && [ "$count" -le 1024 ] || die 'Invalid manifest length.'
    "$BB" dd bs=1 count=384 of="$incoming/signature" 2>/dev/null
    "$BB" dd bs=1 count="$count" of="$incoming/manifest" 2>/dev/null
    metadata "$incoming"
    "$BB" head -c "$((bytes + 1))" > "$incoming/payload.tar"
    verify_archive "$incoming"
    sync
    mv "$incoming" "$STORE/pending"
    incoming=''
    sync
    say "OTA_STAGED version=$ver sequence=$seq"
    ;;
  boot)
    [ -e "$STORE" ] || exit 0
    reserve
    if [ ! -e "$D" ] && [ -d "$PREV" ]; then
      rollback || die 'Could not restore the interrupted OTA.'
    fi
    if [ -f "$D/.ota-trial" ] || [ -f "$STORE/rollback" ]; then
      rollback || die 'Previous OTA slot unavailable.'
      exit 0
    fi
    [ -d "$STORE/pending" ] || exit 0
    incoming="$STORE/pending"
    [ -f "$D/.complete" ] || die 'Existing installation required.'
    metadata "$incoming"
    verify_archive "$incoming"
    rm -rf "$NEW"
    mkdir "$NEW"
    "$BB" tar -xf "$incoming/payload.tar" -C "$NEW"
    [ "$(cat "$NEW/VERSION")" = "$ver" ] && [ -x "$NEW/init" ] &&
      [ -x "$NEW/bin/7h-keys" ] && [ -x "$NEW/bin/7h-ota-verify" ] &&
      [ -x "$NEW/scripts/ota.sh" ] || die 'Required OTA files are missing.'
    mkdir -p "$NEW/ota" "$NEW/scripts/auto"
    cp "$TRUST" "$NEW/ota/trusted.pem"
    printf '%s\n' "$seq" > "$NEW/ota/SEQUENCE"
    ln -s dropbearmulti "$NEW/bin/dropbear"
    ln -s dropbearmulti "$NEW/bin/dropbearkey"
    for dir in config state log; do
      [ ! -d "$D/$dir" ] || cp -R "$D/$dir" "$NEW/$dir"
    done
    : > "$NEW/.complete"
    atomic_value "$NEW/.ota-trial" "$seq"
    atomic_value "$STORE/highwater" "$seq"
    sync
    rm -rf "$PREV"
    mv "$D" "$PREV"
    if ! mv "$NEW" "$D"; then rollback; die 'Could not activate candidate.'; fi
    sync
    say "OTA_TRIAL version=$ver sequence=$seq"
    ;;
  confirm|menu-confirm)
    reserve
    [ -f "$D/.ota-trial" ] || die 'No trial boot awaiting confirmation.'
    [ -f /tmp/7h-ota-healthy ] || die 'The input watcher has not passed startup verification.'
    mv "$D/.ota-trial" "$D/.ota-active"
    sync
    say "OTA_CONFIRMED version=$(cat "$D/VERSION")"
    ;;
  rollback-now)
    reserve
    rollback || die 'Previous OTA slot unavailable.'
    ;;
  rollback|menu-rollback)
    reserve
    [ -d "$PREV" ] || die 'Previous OTA slot unavailable.'
    : > "$STORE/rollback"
    sync
    say 'Rollback scheduled for the next cold boot.'
    ;;
  status|menu-status)
    say "version=$(cat "$D/VERSION" 2>/dev/null || echo unknown)"
    if [ -f "$D/.ota-trial" ]; then stage=trial
    elif [ -d "$STORE/pending" ]; then stage=pending
    elif [ -f "$D/.ota-active" ]; then stage=confirmed
    else stage=bootstrap
    fi
    say "stage=$stage"
    say "highest_sequence=$(cat "$STORE/highwater" 2>/dev/null || echo 0)"
    ;;
  reboot)
    ! is_busy || die 'A camera job is active.'
    [ -d "$STORE/pending" ] || [ -f "$STORE/rollback" ] || die 'No update or rollback queued.'
    sync
    say 'Reboot requested.'
    "$BB" reboot
    ;;
  *) exit 2 ;;
esac
