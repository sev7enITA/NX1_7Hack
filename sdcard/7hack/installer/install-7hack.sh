# 7Hack install / install-dryrun / uninstall (docs/08-install-mode.md).
# Sourced by install.sh once a complete body backup exists for this camera (result=OK).
# Uses from install.sh: SD H RUN SYSROOT BB OUT LOG REPORT NOW MODE STATE BTD log osd led popup disarm osd_end sha
#
# Writes to the camera ONLY in MODE=install / MODE=uninstall:
#   /opt/usr/7hack/                      payload (user partition, rw, untouched by firmware updates)
#   /opt/usr/7hack-disabled/             NX-KS2 moved here (reversible, never deleted)
#   /usr/local/bin/7hack-wake            } rootfs, written in one short rw window,
#   /etc/udev/rules.d/99-7hack.rules     } each file via tmp + sync + atomic rename
#   /usr/sbin/bluetoothd                 restored from bluetoothd.orig ONLY if that is the stock 1.41 file

STOCK_BTD_SHA=${STOCK_BTD_SHA:-ca93db9fb1877ae003031896d9e747a9ea82f04af93454e75292e39436fb4330}  # fw 1.41
OPTU=$SYSROOT/opt/usr
DEST=$OPTU/7hack
DISABLED=$OPTU/7hack-disabled
WAKE_BIN=$SYSROOT/usr/local/bin/7hack-wake
RULE=$SYSROOT/etc/udev/rules.d/99-7hack.rules
INST=$OUT/install-run                       # crash-guard markers for this install attempt
REC=$OUT/install-record-$NOW.txt
DRY=""; [ "$MODE" = install-dryrun ] && DRY=1
# menu + tools: mod_gui, keyscan and popups are ottokiksmaler's GPLv3 tools (vendor/, CREDITS.md); poker writes in the
# RAM of the camera app (bitrate mod)
PAYLOAD_BINS="7h-ctl 7h-keys 7h-vision 7h-holygrail 7h-exif 7h-precapture 7h-cliprate 7h-touch-session 7h-hud 7h-stack 7h-lut3d 7h-ota-verify 7h-menu 7h-popup 7h-button 7h-viewer busybox mod_gui keyscan popup_ok popup_entry popup_timeout focus_buttons focus_stack onscreen_key shutter_to_rec mod_lapse poker"
RW=""

# ---------- SAFETY STOP (field finding 0.4.0, see docs/08-install-mode.md section 0) ----------
# Every cold boot restores Samsung's factory hibernation image, including the kernel's cached ext4 metadata of
# the rootfs (p10) as it was at the factory. Writing the rootfs from such a session uses stale bitmaps and inode
# tables: on the reference NX1 the 0.4.0 install produced "ext4_mb_generate_buddy … clusters in bitmap … in gd"
# during the write and "ext4_lookup … deleted inode referenced" at every later boot. So: no rootfs writes from a
# running camera, in install AND uninstall. The emulator (SYSROOT set) still exercises the code.
if [ -z "$SYSROOT" ] && [ "$MODE" != install-dryrun ]; then
  log "REFUSED: $MODE would write the system partition from a restored session (unsafe, see docs/08 section 0)"
  echo "install_result=REFUSED reason=rootfs-writes-unsafe" >> "$REPORT"; disarm
  osd_end "7Hack: $MODE disabled in this version (system partition writes are unsafe on the NX1). Nothing was changed. See RESTORE.md."; exit 7
fi

# ---------- helpers ----------
rec() { echo "$*" >> "$REC"; }
istep_skip() {  # crash guard for install steps (same rules as the backup: a step that took the camera down is not retried)
  [ -n "$DRY" ] && return 1
  mkdir -p "$INST"
  [ -f "$INST/.ok-$1" ] && { log "install step $1 already done (resume)"; return 0; }
  if [ -f "$INST/.try-$1" ]; then
    log "install step $1 SKIPPED: the camera went down during it last time"; echo "install_crashed_step=$1" >> "$REPORT"
    touch "$INST/.ok-$1" "$INST/.crashed-$1"; sync; return 0
  fi
  touch "$INST/.try-$1"; sync; return 1
}
istep_ok() { [ -n "$DRY" ] || { touch "$INST/.ok-$1"; sync; }; }
rootfs_rw() {
  [ -n "$DRY" ] && { log "WOULD: mount -o remount,rw /"; return 0; }
  [ -n "$SYSROOT" ] && { log "(test) rootfs rw"; RW=1; return 0; }
  mount -o remount,rw / 2>>"$LOG" && { RW=1; log "rootfs rw"; } || { log "rootfs rw FAILED"; return 1; }
}
rootfs_ro() {
  [ -n "$DRY" ] && { log "WOULD: sync; mount -o remount,ro /"; return 0; }
  sync; RW=""
  [ -n "$SYSROOT" ] && { log "(test) rootfs ro"; return 0; }
  mount -o remount,ro / 2>>"$LOG" && log "rootfs ro" || log "WARNING: rootfs ro remount failed (it returns ro at the next boot)"
}
put() {  # put <src> <dst> <mode>: tmp copy, sync, atomic rename, verify
  if [ -n "$DRY" ]; then log "WOULD: install $2 ($(sha "$1" | cut -c1-12), mode $3)"; rec "would-put $2 $(sha "$1")"; return 0; fi
  before=$( [ -e "$2" ] && sha "$2" || echo none )
  mkdir -p "$(dirname "$2")" && cp "$1" "$2.7h-tmp" && chmod "$3" "$2.7h-tmp" && sync && mv -f "$2.7h-tmp" "$2" && sync || {
    rm -f "$2.7h-tmp"; log "FAILED: install $2"; return 1; }
  [ "$(sha "$2")" = "$(sha "$1")" ] || { log "FAILED: verify $2"; return 1; }
  log "installed $2"; rec "put $2 before=$before after=$(sha "$2")"
}
ifail() {  # install failure: leave the rootfs ro, report precisely what was done
  log "INSTALL ABORT: $*"; echo "install_result=ABORTED reason=$*" >> "$REPORT"
  [ -n "$RW" ] && rootfs_ro
  cp "$REC" "$OUT/" 2>/dev/null; disarm; sync
  osd_end "7Hack install STOPPED: $*. Changes made so far are listed in ${OUT#$SD/}/$(basename "$REC")."; exit 5
}
confirm() {  # confirm <question>: OK -> 0. Cancel or timeout -> 1
  [ -n "${AUTO_CONFIRM:-}" ] && { log "confirm: auto (test)"; return 0; }
  [ -n "${NO_OSD:-}" ] && { log "confirm: no display, not confirmed"; return 1; }
  killall -KILL dfmsd 2>/dev/null; sleep 1
  timeout 120 $RUN/bin/popup_ok "$1" "Install" "Cancel" >/dev/null 2>&1
}

# ---------- what is on the camera now ----------
BTD_KIND=stock
if [ -e "$BTD.orig" ]; then
  if [ "$(sha "$BTD.orig")" = "$STOCK_BTD_SHA" ]; then BTD_KIND=wrapped-restorable; else BTD_KIND=wrapped-unknown-orig; fi
elif [ -f "$BTD" ] && [ "$($BB stat -c %s "$BTD")" -lt 4096 ]; then BTD_KIND=wrapped-no-orig
elif [ -f "$BTD" ] && [ "$(sha "$BTD")" != "$STOCK_BTD_SHA" ]; then BTD_KIND=modified-unknown
fi
INSTALLED=""; [ -e "$RULE" ] || [ -e "$WAKE_BIN" ] || [ -d "$DEST" ] && INSTALLED=1
log "install mode=$MODE state=$STATE bluetoothd=$BTD_KIND 7hack_installed=${INSTALLED:-no}"
echo "install_mode=$MODE bluetoothd=$BTD_KIND" >> "$REPORT"
: > "$REC"; rec "7Hack $VERSION $MODE $NOW body=${BODY:-?} state=$STATE"

# ---------- uninstall ----------
if [ "$MODE" = uninstall ]; then
  [ -n "$INSTALLED" ] || { log "7Hack is not installed: nothing to remove"; echo "install_result=NOTHING_TO_DO" >> "$REPORT"
    disarm; osd_end "7Hack is not installed on this camera. Nothing was changed."; exit 0; }
  if [ -e "$RULE" ] && ! grep -q 7Hack "$RULE"; then ifail "unexpected file at $RULE (not 7Hack's)"; fi
  confirm "Remove 7Hack from this camera?" || { log "uninstall cancelled"; echo "install_result=CANCELLED" >> "$REPORT"; disarm
    osd_end "Uninstall cancelled. Nothing was changed."; exit 0; }
  rootfs_rw || ifail "cannot remount the system read-write"
  for f in "$RULE" "$WAKE_BIN"; do [ -e "$f" ] && { rm -f "$f" && rec "removed $f" && log "removed $f"; }; done
  rootfs_ro
  rm -rf "$DEST" && rec "removed $DEST" && log "removed $DEST"
  sync
  echo "install_result=UNINSTALLED" >> "$REPORT"; cp "$REC" "$OUT/" 2>/dev/null
  disarm
  M=""; [ -d "$DISABLED" ] && M=" NX-KS2 files kept in /opt/usr/7hack-disabled."
  osd_end "7Hack removed.$M Cold boot (battery out/in) to finish."
  exit 0
fi

# ---------- install / install-dryrun ----------
case "$BTD_KIND" in
  wrapped-unknown-orig|modified-unknown) ifail "bluetoothd is not the stock 1.41 file and cannot be restored safely" ;;
esac
[ -x "$H/bin/7hack-wake" ] || [ -f "$H/bin/7hack-wake" ] || ifail "7hack-wake missing from the SD package"
[ -f "$H/hook/99-7hack.rules" ] && [ -f "$H/payload/init" ] || ifail "SD package incomplete (hook/payload)"

PLAN="payload -> /opt/usr/7hack; start-up hook 7hack-wake (2 small system files)"
[ -d "$OPTU/nx-ks" ] && PLAN="$PLAN; NX-KS2 moved to /opt/usr/7hack-disabled"
[ "$BTD_KIND" = wrapped-restorable ] && PLAN="$PLAN; original Samsung bluetoothd restored (Bluetooth works again)"
[ "$BTD_KIND" = wrapped-no-orig ] && PLAN="$PLAN; WARNING: bluetoothd wrapper has no original - left as is"
log "plan: $PLAN"; rec "plan: $PLAN"
if [ -z "$DRY" ]; then
  confirm "Install 7Hack $VERSION? Backup OK. Changes: $PLAN." || { log "install cancelled"; echo "install_result=CANCELLED" >> "$REPORT"
    disarm; osd_end "Install cancelled. Nothing was changed."; exit 0; }
fi

# 1. payload (user partition, no rootfs change)
if ! istep_skip payload; then
  osd "Installing 7Hack files..."; led 2
  if [ -n "$DRY" ]; then log "WOULD: copy payload (init + $(ls $H/payload/scripts | wc -l) menu files + bin: $PAYLOAD_BINS) to /opt/usr/7hack"
  else
    rm -rf "$DEST.new" && mkdir -p "$DEST.new/bin" "$DEST.new/log" || ifail "cannot create $DEST.new"
    cp -R "$H/payload/." "$DEST.new/" 2>>"$LOG" || ifail "payload copy failed"
    for b in $PAYLOAD_BINS; do cp "$H/bin/$b" "$DEST.new/bin/" 2>>"$LOG" || ifail "payload binary $b missing"; done
    $BB find "$DEST.new" -name '._*' -type f 2>/dev/null | while read -r f; do rm -f "$f"; done   # macOS ._ metadata files
    cp "$RUN/VERSION" "$DEST.new/VERSION"; chmod 0755 "$DEST.new/init" "$DEST.new/bin/"* "$DEST.new/scripts/"*.sh
    (cd "$DEST.new" && for f in init VERSION bin/* scripts/*; do [ -f "$f" ] && echo "$($BB sha256sum "$f" | cut -d' ' -f1)  $f"; done) > "$DEST.new/SHA256SUMS"
    (cd "$DEST.new" && $BB sha256sum -c SHA256SUMS >/dev/null 2>&1) || ifail "payload verify failed"
    [ -d "$DEST" ] && { rm -rf "$DEST.prev"; mv "$DEST" "$DEST.prev"; }
    mv "$DEST.new" "$DEST" && sync || ifail "payload rename failed"
    rm -rf "$DEST.prev"; sync
    rec "payload $DEST $(cat "$DEST/VERSION")"; log "payload installed in $DEST"
  fi
  istep_ok payload
fi

# 2. NX-KS2: move its files aside (same partition: a rename, nothing deleted)
if [ -d "$OPTU/nx-ks" ] && ! istep_skip nxks-files; then
  if [ -n "$DRY" ]; then log "WOULD: move /opt/usr/nx-ks to /opt/usr/7hack-disabled/nx-ks"
  else
    mkdir -p "$DISABLED" && rm -rf "$DISABLED/nx-ks" && mv "$OPTU/nx-ks" "$DISABLED/nx-ks" && sync || ifail "cannot move NX-KS2 aside"
    rec "moved /opt/usr/nx-ks -> /opt/usr/7hack-disabled/nx-ks"; log "NX-KS2 moved to $DISABLED"
  fi
  istep_ok nxks-files
fi

# 3. system files: one short rw window
if ! istep_skip hook; then
  osd "Installing the start-up hook..."; led 2
  [ "$BTD_KIND" = wrapped-restorable ] && [ -z "$DRY" ] && { mkdir -p "$DISABLED"; cp "$BTD" "$DISABLED/bluetoothd.nxks2"; sync; }
  rootfs_rw || ifail "cannot remount the system read-write"
  put "$H/bin/7hack-wake" "$WAKE_BIN" 0755 || ifail "hook binary"
  put "$H/hook/99-7hack.rules" "$RULE" 0644 || ifail "hook rule"
  if [ "$BTD_KIND" = wrapped-restorable ]; then
    put "$BTD.orig" "$BTD" 0755 || ifail "bluetoothd restore"
    if [ -z "$DRY" ]; then
      [ "$(sha "$BTD")" = "$STOCK_BTD_SHA" ] && rm -f "$BTD.orig" && rec "removed $BTD.orig (stock restored)" || ifail "bluetoothd verify"
    else log "WOULD: remove $BTD.orig after verifying the stock hash"; fi
  fi
  rootfs_ro
  istep_ok hook
fi

# 4. done
cp "$REC" "$DEST/install-record.txt" 2>/dev/null
if [ -n "$DRY" ]; then
  echo "install_result=DRYRUN_OK" >> "$REPORT"; log "dry run complete: nothing was written to the camera"
  disarm; osd_end "7Hack install dry run OK. Nothing was changed. Plan saved on the SD card."; exit 0
fi
mv "$INST" "$OUT/install-$NOW-ok" 2>/dev/null
echo "install_result=INSTALLED version=$VERSION" >> "$REPORT"; log "7Hack $VERSION installed"
disarm
osd_end "7Hack $VERSION installed. Cold boot (battery out/in) to start it. Menu: hold +/- and press OK. Kill switch: a file named 7hack-off on the SD."
exit 0
