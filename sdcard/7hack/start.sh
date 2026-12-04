#!/bin/sh
# MODE=start: start 7Hack at a cold boot WITHOUT any system-partition write. Runs from RAM (boot.sh stages it).
# Writes only:  $OPTU/7hack          (user partition p14, mounted after the factory-image restore: safe)
#               $H/logs/start-*.txt  on the SD card; $RUN/start.log in RAM
# Never touches the rootfs (p10), the firmware, prefman or the photos. The SD trigger stays armed, so 7Hack
# starts at every cold boot while this card is in the camera (remove the card = stock camera).
#
# 0.8: every step is shown on the factory OSD (the green text of the dfmsd daemon that the info.tg trigger
# starts: it needs no EFL and works whatever the display setting) and written to the SD card, so whatever
# fails on a real camera is visible and on the card.
RUN=${RUN:-/tmp/7hack-run}
H=${H:-/mnt/mmc/7hack}
SD=${SD:-$(dirname "$H")}
OPTU=${OPTU:-/opt/usr}
D=$OPTU/7hack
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

# 1. payload: install it, or refresh it, from the staged copy (never the rootfs)
if [ -f "$RUN/payload/init" ]; then
  if [ -f "$D/VERSION" ] && [ "$(cat "$D/VERSION")" = "$V" ] && [ -f "$D/.complete" ]; then
    log "payload $V already in $D"
  else
    osd "1/3  installing 7Hack $V in camera memory..."
    log "payload: $(cat "$D/VERSION" 2>/dev/null || echo none) -> $V"
    rm -rf "$D.new" && cp -R "$RUN/payload" "$D.new" && mkdir -p "$D.new/log" \
      && chmod 0755 "$D.new/init" "$D.new/bin/"* "$D.new/scripts/"*.sh "$D.new/scripts/auto/"*.sh \
      && chmod 0755 "$D.new/www/cgi-bin/7h" 2>/dev/null \
      && touch "$D.new/.complete" && sync || {
        log "FAIL: payload copy to $D.new"; osd "FAILED: 7Hack could not be copied to camera memory"; save; exit 3; }
    [ -d "$D/log" ] && cp -R "$D/log/." "$D.new/log/" 2>/dev/null       # keep the boot history
    [ -d "$D/state" ] && cp -R "$D/state" "$D.new/" 2>/dev/null        # passwords, journals, mod choices
    [ -d "$D/config" ] && cp -R "$D/config" "$D.new/" 2>/dev/null      # JPEG quality & runtime configs
    # The mods the user switched on are copies in scripts/auto: keep them (and keep them executable, or the
    # menu would show them as off). The copies shipped in the new payload are only for a fresh install.
    rm -f "$D.new/scripts/auto/"*.sh
    if [ -d "$D/scripts/auto" ]; then
      for m in "$D/scripts/auto/"*.sh; do
        [ -f "$m" ] || continue; n=$(basename "$m")
        [ -f "$D.new/scripts/$n" ] && cp "$D.new/scripts/$n" "$D.new/scripts/auto/$n" && chmod 0755 "$D.new/scripts/auto/$n"
      done
    fi
    mkdir -p "$D.new/state"
    if [ ! -f "$D.new/state/.v103_clean_osd" ]; then
      rm -f "$D.new/scripts/auto/onscreen.sh"
      : > "$D.new/state/.v103_clean_osd"
    fi
    # macOS Finder metadata (._<name>, .DS_Store) never goes into the camera
    $BB find "$D.new" \( -name '._*' -o -name '.DS_Store' \) -type f -exec rm -f {} \; 2>/dev/null
    rm -rf "$D.prev"; [ -d "$D" ] && mv "$D" "$D.prev"
    mv "$D.new" "$D" && sync && rm -rf "$D.prev" || {
      log "FAIL: payload rename"; osd "FAILED: 7Hack could not be activated (rename)"; save; exit 3; }
    log "payload installed in $D"
  fi
fi
[ -f "$D/init" ] || { log "FAIL: no payload in $D"; osd "FAILED: 7Hack files missing on the card (7hack/payload)"; save; exit 4; }

# 2. The mods that are on by default (one name per line in scripts/defaults) are switched on unless the user
#    switched them off in the menu (state/mods.off). Before 0.8 an update kept only the mods of the previous
#    install, so the 7Hack button never appeared on a camera updated from an older version.
if [ -f "$D/scripts/defaults" ]; then
  mkdir -p "$D/scripts/auto" "$D/state"; touch "$D/state/mods.off"
  while read -r m; do
    case "$m" in ''|\#*) continue;; esac
    [ -f "$D/scripts/$m" ] || continue
    [ -f "$D/scripts/auto/$m" ] && continue
    grep -qx "$m" "$D/state/mods.off" && continue
    cp "$D/scripts/$m" "$D/scripts/auto/$m" && chmod 0755 "$D/scripts/auto/$m" && log "default mod on: $m"
  done < "$D/scripts/defaults"
  sync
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
KP=$(cat /tmp/7h-keys.pid 2>/dev/null)
[ -n "$KP" ] || KP=$(cat /tmp/7hack-keyscan.pid 2>/dev/null)
[ -n "$KP" ] || KP=$($BB pidof 7h-keys 2>/dev/null | $BB awk '{print $1}')
if [ -n "$KP" ] && grep -q 7h-keys "/proc/$KP/cmdline" 2>/dev/null; then
  log "7h-keys running pid=$KP"; R=OK
else
  log "7h-keys NOT running (pid file: ${KP:-none}): applying the enabled mods here"
  R=NO_KEYS
  for m in "$D/scripts/auto/"*.sh; do [ -f "$m" ] && /bin/sh "$m" >> "$L" 2>&1; done
fi
sleep ${BUTTON_WAIT:-2}
OS=$(for d in /proc/[0-9]*; do tr '\0' ' ' < $d/cmdline 2>/dev/null | grep -E "$D/bin/(7h-button|onscreen_key)" >/dev/null && echo "$d"; done | head -1)
log "on-screen 7Hack button: $( [ -n "$OS" ] && echo running || echo NOT running)"
log "mods enabled: $(ls "$D/scripts/auto" 2>/dev/null | $BB tr '\n' ' ')"
log "boot.log:"; tail -n 5 "$D/log/boot.log" >> "$L" 2>/dev/null
log "start_result=$R"
save
[ "$R" = OK ] || popup "7Hack $V: the key and gesture program did not start. Logs saved on the SD card (7hack/logs)." 8
exit 0
