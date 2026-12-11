#!/bin/sh
# Signed 7Hack payload updates and recovery on the camera's user partition.
set -eu
D=${SEVENH_D:-/opt/usr/7hack}
B=${SEVENH_OTA_BOOTSTRAP:-$D}
BB=${SEVENH_OTA_BUSYBOX:-$B/bin/busybox}
VERIFY="$B/bin/7h-ota-verify"
TRUST="$B/ota/trusted.pem"
STORE="$D-ota"
PENDING="$STORE/pending"
PREV="$D.ota-prev"
NEW="$D.ota-new"
RETIRED="$D.ota-retired"
FAILED="$D.ota-failed"
INFO=${SEVENH_VERSION_INFO:-/etc/version.info}
LOCK=${SEVENH_OTA_LOCK:-/tmp/7h-ota.lock}
action=${1:-status}
umask 077

is_menu=0
case "$action" in menu-*) is_menu=1 ;; esac
menu_toast() {
  [ "$is_menu" = 1 ] && [ -r "$D/scripts/env.sh" ] || return 0
  (
    set +eu
    EFL_NO_SWITCH=1
    export EFL_NO_SWITCH
    . "$D/scripts/env.sh"
    msg "$1" "${2:-4}"
  ) >/dev/null 2>&1 || true
}
say() { printf '%s\n' "$*"; }
die() { menu_toast "$*" 4; say "$*" >&2; exit 1; }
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
read_floor() {
  floor=0
  if [ -e "$STORE/highwater" ]; then
    floor=$(cat "$STORE/highwater") || return 1
    valid_number "$floor"
  fi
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
  read_floor || die 'Invalid update history.'
  base=$(cat "$B/ota/SEQUENCE" 2>/dev/null) || die 'Missing bootstrap sequence.'
  valid_number "$base" || die 'Invalid bootstrap sequence.'
  installed=$base
  if [ -e "$D/ota/SEQUENCE" ]; then
    installed=$(cat "$D/ota/SEQUENCE") || die 'Cannot read installed sequence.'
    valid_number "$installed" || die 'Invalid installed sequence.'
  fi
  [ "$seq" -gt "$floor" ] && [ "$seq" -gt "$base" ] && [ "$seq" -gt "$installed" ] ||
    die 'Release sequence was already used or is older.'
}
verify_archive() {
  [ "$("$BB" wc -c < "$1/payload.tar")" -eq "$bytes" ] || die 'Incomplete or oversized payload.'
  actual=$("$BB" sha256sum "$1/payload.tar" | "$BB" cut -d ' ' -f1)
  [ "$actual" = "$digest" ] || die 'Update payload checksum failed.'
  "$VERIFY" archive "$1/payload.tar" || die 'Update archive layout rejected.'
}
atomic_value() {
  printf '%s\n' "$2" > "$1.tmp" && sync && mv -f "$1.tmp" "$1" && sync
}
record_trial() {
  trial=$(cat "$D/.ota-trial") && valid_number "$trial" && read_floor || return 1
  [ "$trial" -le "$floor" ] || atomic_value "$STORE/highwater" "$trial"
}
complete() { [ -f "$1/.complete" ] && [ -s "$1/VERSION" ] && [ -x "$1/init" ]; }
move_slot() { mv "$1" "$2" && sync; }
discard_pending() {
  rm -rf "$STORE/discarded" || return 1
  [ ! -e "$PENDING" ] || move_slot "$PENDING" "$STORE/discarded" || return 1
  rm -rf "$STORE/discarded"
}
rollback() {
  if [ -f "$D/.ota-trial" ]; then
    complete "$PREV" && record_trial || return 1
  fi
  if complete "$PREV"; then
    # Persist the intent before moving either slot so boot can finish the same rollback.
    : > "$STORE/rollback" && sync && discard_pending || return 1
    if [ -e "$D" ]; then
      rm -rf "$FAILED" && move_slot "$D" "$FAILED" || return 1
    fi
    move_slot "$PREV" "$D" || return 1
  else
    # A previous boot may have restored D and lost power before clearing the intent.
    [ -f "$STORE/rollback" ] && complete "$D" && [ ! -e "$D/.ota-trial" ] || return 1
    discard_pending || return 1
  fi
  rm -rf "$NEW" "$RETIRED" || return 1
  rm -f "$STORE/rollback" && sync || return 1
  say "OTA_ROLLED_BACK version=$(cat "$D/VERSION")"
}
is_busy() {
  test -s /tmp/7h-busy || test -s /tmp/7h-webjob.pid
}

case "$action" in
  receive)
    reserve
    [ -f "$D/.complete" ] && supported || die 'Install the OTA bootstrap before staging an update.'
    [ ! -e "$PENDING" ] && [ ! -e "$D/.ota-trial" ] && [ ! -e "$STORE/rollback" ] ||
      die 'A pending or trial update must be resolved first.'
    mkdir -p "$STORE"
    incoming=$("$BB" mktemp -d "$STORE/upload.XXXXXX")
    count=$("$BB" timeout 10 "$BB" dd bs=1 count=4 2>/dev/null) || die 'OTA transfer header timed out.'
    case "$count" in [0-9][0-9][0-9][0-9]) ;; *) die 'Invalid OTA transfer header.' ;; esac
    count=$(printf '%s' "$count" | "$BB" sed 's/^0*//')
    [ -n "$count" ] && [ "$count" -gt 0 ] && [ "$count" -le 1024 ] || die 'Invalid manifest length.'
    "$BB" timeout 10 "$BB" dd bs=1 count=384 of="$incoming/signature" 2>/dev/null || die 'OTA signature transfer timed out.'
    "$BB" timeout 10 "$BB" dd bs=1 count="$count" of="$incoming/manifest" 2>/dev/null || die 'OTA manifest transfer timed out.'
    metadata "$incoming"
    "$BB" timeout 150 "$BB" head -c "$((bytes + 1))" > "$incoming/payload.tar" || die 'OTA payload transfer timed out.'
    verify_archive "$incoming"
    sync
    mv "$incoming" "$PENDING"
    incoming=''
    sync
    say "OTA_STAGED version=$ver sequence=$seq"
    ;;
  boot)
    [ -e "$STORE" ] || exit 0
    reserve
    if [ -f "$D/.ota-trial" ] || [ -f "$STORE/rollback" ]; then
      rollback || die 'Previous OTA slot unavailable.'
      exit 0
    fi
    if [ ! -e "$D" ] && complete "$PREV"; then
      move_slot "$PREV" "$D" || die 'Could not restore the interrupted activation.'
    fi
    if [ -e "$RETIRED" ]; then
      if [ ! -e "$PREV" ] && complete "$RETIRED"; then
        move_slot "$RETIRED" "$PREV"
      else
        rm -rf "$RETIRED"
      fi
    fi
    [ -d "$PENDING" ] || exit 0
    complete "$D" || die 'Existing installation required.'
    if ! checked=$(metadata "$PENDING"; verify_archive "$PENDING"; say "$ver $seq"); then
      discard_pending
      die 'Rejected pending OTA package.'
    fi
    read -r ver seq <<EOF
$checked
EOF
    rm -rf "$NEW"
    mkdir "$NEW"
    "$BB" tar -xf "$PENDING/payload.tar" -C "$NEW"
    if ! { [ "$(cat "$NEW/VERSION")" = "$ver" ] && [ -x "$NEW/init" ] &&
      [ -x "$NEW/bin/7h-keys" ] && [ -x "$NEW/bin/7h-ota-verify" ] &&
      [ -x "$NEW/scripts/ota.sh" ] && [ -x "$NEW/bin/busybox" ] &&
      [ -x "$NEW/bin/dropbearmulti" ] && [ ! -e "$NEW/bin/dropbear" ] &&
      [ ! -e "$NEW/bin/dropbearkey" ]; }; then
      discard_pending
      rm -rf "$NEW"
      die 'Invalid OTA version or missing runtime files.'
    fi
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
    [ ! -e "$PREV" ] || move_slot "$PREV" "$RETIRED"
    move_slot "$D" "$PREV"
    if ! mv "$NEW" "$D"; then
      move_slot "$PREV" "$D" || die 'Could not restore the previous payload after activation failed.'
      die 'Could not activate candidate. The pending package can be retried.'
    fi
    sync
    record_trial || die 'Could not persist the activated sequence.'
    discard_pending
    rm -rf "$RETIRED"
    say "OTA_TRIAL version=$ver sequence=$seq"
    ;;
  confirm|menu-confirm)
    reserve
    [ -f "$D/.ota-trial" ] || die 'No trial boot awaiting confirmation.'
    [ -f /tmp/7h-ota-healthy ] || die 'The input watcher has not passed startup verification.'
    [ ! -e "$STORE/rollback" ] || die 'A rollback is already scheduled.'
    record_trial || die 'Could not persist the activated sequence.'
    discard_pending
    move_slot "$D/.ota-trial" "$D/.ota-active"
    ver_now=$(cat "$D/VERSION" 2>/dev/null || echo unknown)
    say "OTA_CONFIRMED version=$ver_now"
    menu_toast "OTA confirmed: $ver_now" 4
    ;;
  rollback-now)
    reserve
    rollback || die 'Previous OTA slot unavailable.'
    ;;
  rollback|menu-rollback)
    reserve
    complete "$PREV" || die 'Previous OTA slot unavailable.'
    : > "$STORE/rollback"
    sync
    say 'Rollback scheduled for the next cold boot.'
    menu_toast 'OTA rollback armed for next cold boot.' 5
    ;;
  status|menu-status)
    ver_now=$(cat "$D/VERSION" 2>/dev/null || echo unknown)
    say "version=$ver_now"
    if [ -f "$STORE/rollback" ]; then stage=rollback-pending
    elif [ -f "$D/.ota-trial" ]; then stage=trial
    elif [ -d "$PENDING" ]; then stage=pending
    elif [ -f "$D/.ota-active" ]; then stage=confirmed
    else stage=bootstrap
    fi
    high_seq=$(cat "$STORE/highwater" 2>/dev/null || cat "$D/ota/SEQUENCE" 2>/dev/null || echo 0)
    say "stage=$stage"
    say "highest_sequence=$(cat "$STORE/highwater" 2>/dev/null || echo 0)"
    menu_toast "7Hack $ver_now | OTA: $stage (seq $high_seq)" 5
    ;;
  reboot)
    reserve
    supported || die 'Native OTA reboot requires a Samsung NX1 on firmware 1.41.'
    ! is_busy || die 'A camera job is active.'
    [ -d "$PENDING" ] || [ -f "$STORE/rollback" ] || die 'No update or rollback queued.'
    [ -x /sbin/reboot ] || die 'Native reboot is unavailable. Use a cold boot on the camera.'
    sync
    # On the NX1, /sbin/reboot invokes systemd. The BusyBox applet did not restart the body.
    /sbin/reboot || die 'Native reboot failed. Use a cold boot on the camera.'
    say 'Native reboot request accepted. Reconnect and check OTA status.'
    ;;
  *) exit 2 ;;
esac
