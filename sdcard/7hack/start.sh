#!/bin/sh
# MODE=start: start 7Hack at a cold boot WITHOUT any system-partition write. Runs from RAM (boot.sh stages it).
# Writes only:  $OPTU/7hack          (user partition p14, mounted after the factory-image restore: safe)
#               $H/logs/start-*.txt  on the SD card; $RUN/start.log in RAM
# Normal start does not change p10, firmware or photos. Explicit recovery only restores journaled preferences.
#
# 0.8: every step is shown on the factory OSD (the green text of the dfmsd daemon that the info.tg trigger
# starts: it needs no EFL and works whatever the display setting) and written to the SD card, so whatever
# fails on a real camera is visible and on the card.
RUN=${RUN:-/tmp/7hack-run}
H=${H:-/mnt/mmc/7hack}
SD=${SD:-$(dirname "$H")}
OPTU=${OPTU:-/opt/usr}
D=$OPTU/7hack
VERSION_INFO=${VERSION_INFO:-/etc/version.info}
BB=${BB:-$RUN/bin/busybox}
L=$RUN/start.log
V=$(cat "$RUN/VERSION" 2>/dev/null)
log() { echo "$(date '+%H:%M:%S') $*" >> "$L"; }
save() {   # log + 7h-keys report/debug on the SD card
  mkdir -p "$H/logs" 2>/dev/null || return 0
  cp "$L" "$H/logs/start-$(date '+%Y%m%d-%H%M%S').txt" 2>/dev/null
  cp /tmp/7h-keys.status "$H/logs/7h-keys-status.txt" 2>/dev/null
  cp /tmp/7h-keys.log "$H/logs/7h-keys-debug.txt" 2>/dev/null
  sync
}
# Progress on the factory OSD: best effort, never blocks (timeout 3 s). Lines 2..7, then wrap.
OSDN=${OSDN:-2}
osd() {
  log "[osd] $*"
  [ -n "${NO_OSD:-}" ] && return 0
  $BB timeout 3 dfmstool -s "osd string $OSDN $*" >/dev/null 2>&1
  OSDN=$((OSDN + 1)); [ "$OSDN" -gt 7 ] && OSDN=3
}
popup() {
  [ -n "${NO_OSD:-}" ] && return 0
  if [ -x "$RUN/payload/bin/7h-popup" ]; then
    $BB timeout 30 "$RUN/payload/bin/7h-popup" "$1" "${2:-5}" >/dev/null 2>&1
  else
    $BB timeout 30 "$RUN/payload/bin/popup_timeout" "$1" "${2:-5}" >/dev/null 2>&1
  fi
}

log "7Hack start $V uptime=$(cut -d' ' -f1 /proc/uptime 2>/dev/null) usb=$(cat /sys/devices/platform/jack/usb_online 2>/dev/null)"
osd "7Hack $V: SD trigger OK, starting..."

# 0. kill switch (a file on the card) and the USB cable
if [ -f "$SD/7hack-off" ]; then
  log "kill switch $SD/7hack-off present: nothing started"
  osd "7Hack is switched OFF: file 7hack-off on the card"; save; exit 0
fi
# USB cable in the camera: the camera switches the card to USB use and unmounts it at ~39 s. Start nothing.
USB_ONLINE=${USB_ONLINE:-/sys/devices/platform/jack/usb_online}
u=$(cat "$USB_ONLINE" 2>/dev/null)
if [ -n "$u" ] && [ "$u" != 0 ]; then
  log "USB cable connected (usb_online=$u): nothing started"
  osd "USB cable connected: unplug it from the camera"
  osd "then remove and refit the battery. Nothing was started."
  save; sleep ${USB_WAIT:-12}; exit 0
fi

# Validate both values before touching the payload on p14.
model=$(sed -n '2p' "$VERSION_INFO" 2>/dev/null | tr -d '\r')
fw=$(sed -n '1p' "$VERSION_INFO" 2>/dev/null | tr -d '\r')
if [ "$model" != NX1 ] || [ -z "$fw" ] || ! grep -Fxq "$fw" "$RUN/supported_fw.txt"; then
  osd "7Hack refused: requires Samsung NX1 firmware 1.41"
  log "start_result=UNSUPPORTED_BODY model=${model:-missing} firmware=${fw:-missing}"
  save
  exit 2
fi

if [ -f "$SD/7hack-restore" ]; then
  osd "7Hack: restoring saved preferences..."
  if NX7_BOOT=1 SEVENH_D="$D" /bin/sh "$RUN/payload/scripts/restore_prefs.sh" >> "$L" 2>&1 &&
     touch "$SD/7hack-off" && rm -f "$SD/7hack-restore"; then
    osd "7Hack restore complete. Power off, then remove the SD or cold boot."
    log "start_result=RESTORED"
    save
    exit 0
  fi
  osd "7Hack restore incomplete. See 7hack/logs before retrying."
  log "start_result=RESTORE_FAILED"
  save
  exit 5
fi

# Recover the old directory if an earlier power loss interrupted the rename.
if [ ! -e "$D" ] && [ -d "$D.prev" ]; then
  mv "$D.prev" "$D" || exit 3
fi

previous=0
updated=0
install_failed() {
  osd "7Hack could not activate the new payload. See 7hack/logs."
  log "start_result=INSTALL_FAILED"
  save
  exit 3
}

if [ "$(cat "$D/VERSION" 2>/dev/null)" != "$V" ] || [ ! -f "$D/.complete" ]; then
  osd "1/3 installing 7Hack $V in camera user storage..."
  (
    set -e
    test -s "$RUN/payload/init"
    test -x "$RUN/payload/bin/7h-keys"
    rm -rf "$D.new"
    cp -R "$RUN/payload" "$D.new"
    mkdir -p "$D.new/log" "$D.new/state" "$D.new/scripts/auto"
    chmod 0755 "$D.new/init" "$D.new/bin/"* "$D.new/scripts/"*.sh "$D.new/www/cgi-bin/7h"
    rm -f "$D.new/scripts/auto/"*.sh
    for dir in log state config; do
      if [ -d "$D/$dir" ]; then
        mkdir -p "$D.new/$dir"
        cp -R "$D/$dir/." "$D.new/$dir/"
      fi
    done
    # Inherit settings, but do not automatically re-enable old mods during beta.
    if [ -d "$D/scripts/auto" ] && [ ! -d "$D.new/state/previous-auto" ]; then
      cp -R "$D/scripts/auto" "$D.new/state/previous-auto"
    fi
    "$BB" find "$D.new" \( -name '._*' -o -name '.DS_Store' \) -type f -exec rm -f {} \;
    touch "$D.new/.complete"
    sync
  )
  [ "$?" -eq 0 ] || install_failed
  if [ -d "$D" ]; then
    rm -rf "$D.prev" && mv "$D" "$D.prev" || install_failed
    previous=1
  fi
  if ! mv "$D.new" "$D"; then
    [ "$previous" -eq 0 ] || mv "$D.prev" "$D"
    install_failed
  fi
  updated=1
  sync
  log "payload staged at $D"
fi

# The beta starts only its splash automatically. Keep prior settings for recovery.
mkdir -p "$D/scripts/auto" "$D/state" || install_failed
if [ -f "$D/scripts/defaults" ]; then
  while IFS= read -r m; do
    case "$m" in splash.sh) ;; *) continue ;; esac
    [ -f "$D/scripts/$m" ] || continue
    grep -Fxq "$m" "$D/state/mods.off" 2>/dev/null && continue
    if [ ! -f "$D/scripts/auto/$m" ]; then
      cp "$D/scripts/$m" "$D/scripts/auto/$m" && chmod 0755 "$D/scripts/auto/$m"
    fi
  done < "$D/scripts/defaults"
fi

# 3. Leave factory mode the way the field-validated installer does (SIGKILL, then 2 s): the factory OSD goes
#    away and the screen is clean for the on-screen button and the popups. No display switching here.
#    (This is the last OSD line: the factory OSD is gone after the kill.)
osd "2/3  starting keys and gestures..."
$BB killall -KILL dfmsd 2>/dev/null; sleep ${FACTORY_EXIT_WAIT:-2}

# 4. Start: 7h-keys (keys + touch gestures) runs the enabled mods (7Hack button, splash) itself. The popup of
#    the splash is the "3/3 done" message.
cd /
/bin/sh "$D/init" sdtrigger >> "$L" 2>&1
sleep ${START_SETTLE:-4}
KP=$(cat "${KEYS_PID_FILE:-/tmp/7h-keys.pid}" 2>/dev/null)
if [ -n "$KP" ] && grep -qx 7h-keys "/proc/$KP/comm" 2>/dev/null; then
  log "7h-keys running pid=$KP"; R=OK
else
  log "7h-keys not ready (pid: ${KP:-none}); no further mods started"
  R=NO_KEYS
fi
sleep ${BUTTON_WAIT:-2}
OS=$(for d in /proc/[0-9]*; do tr '\0' ' ' < $d/cmdline 2>/dev/null | grep -E "$D/bin/(7h-button|onscreen_key)" >/dev/null && echo "$d"; done | head -1)
log "on-screen 7Hack button: $( [ -n "$OS" ] && echo running || echo NOT running)"
log "mods enabled: $(ls "$D/scripts/auto" 2>/dev/null | $BB tr '\n' ' ')"
log "boot.log:"; tail -n 5 "$D/log/boot.log" >> "$L" 2>/dev/null
log "start_result=$R"
save
if [ "$R" = OK ]; then
  exit 0
fi
popup "7Hack $V: input watcher did not start. See 7hack/logs." 8
if [ "$updated" -eq 1 ] && [ "$previous" -eq 1 ]; then
  # The failed tree and its logs remain available. Never start the older version in this boot.
  failed="$D.failed.$(date +%Y%m%d-%H%M%S).$$"
  if mv "$D" "$failed"; then
    mv "$D.prev" "$D" || log "Automatic rollback rename failed"
    sync
  fi
fi
touch "$SD/7hack-off" 2>/dev/null || log "Could not arm SD kill switch"
exit 6
