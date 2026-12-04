#!/bin/sh
# 7Hack boot - runs entirely from the SD card. Nothing is written to camera flash.
# Removing the card (or deleting /7hack) fully disables 7Hack.
H=${H:-/mnt/mmc/7hack}
LOG=/tmp/7hack.log
export PATH=$H/bin:$PATH
# One-shot modes selected by the MODE file on the SD card:
#   backup -> installer, read-only body backup   (default for the public package)
#   diag   -> read-only diagnostics
#   start  -> v0.5 test: start 7Hack from /opt/usr/7hack, no system-partition write (start.sh)
case "$(cat $H/MODE 2>/dev/null)" in
  backup|install|install-dryrun|uninstall)
    # Run from RAM: the camera TERMs/KILLs processes that use the SD card at ~39-44 s uptime.
    # Copy our tools to /tmp, cd /, launch detached (setsid; busybox has no nohup: ignore SIGHUP).
    RUN=${RUN:-/tmp/7hack-run}
    rm -rf $RUN && mkdir -p $RUN/bin $RUN/installer
    for f in busybox 7h-ctl 7h-popup popup_timeout popup_ok; do cp $H/bin/$f $RUN/bin/ 2>/dev/null; done
    cp $H/installer/*.sh $RUN/installer/ && cp $H/VERSION $H/supported_fw.txt $RUN/; cp $H/KEEPAWAKE $RUN/ 2>/dev/null
    chmod +x $RUN/bin/* 2>/dev/null
    M=$(cat $H/MODE)
    cd /
    ( trap '' HUP; cd /; MODE=$M RUN=$RUN exec $RUN/bin/busybox setsid ${INSTALLER_SH:-/bin/sh} $RUN/installer/install.sh \
        > /tmp/7hack-installer.out 2>&1 < /dev/null ) &
    exit 0 ;;
  start)
    # Start 7Hack from /opt/usr/7hack with NO system-partition write (start.sh). Stage the payload + tools in
    # RAM (the camera takes the SD card back ~39 s after power-on when a USB cable is plugged in) and launch
    # detached. The trigger stays armed: 7Hack starts at every cold boot while this card is in the camera.
    RUN=${RUN:-/tmp/7hack-run}
    rm -rf $RUN && mkdir -p $RUN/bin $RUN/payload/bin
    cp $H/bin/busybox $RUN/bin/ && cp $H/start.sh $H/VERSION $RUN/ && cp -R $H/payload/. $RUN/payload/
    for f in 7h-ctl 7h-keys 7h-vision 7h-holygrail 7h-exif 7h-precapture 7h-hud 7h-stack 7h-lut3d 7h-menu 7h-popup 7h-button 7h-viewer busybox mod_gui keyscan popup_ok popup_entry popup_timeout focus_buttons focus_stack onscreen_key shutter_to_rec mod_lapse poker; do
      cp $H/bin/$f $RUN/payload/bin/ 2>/dev/null; done
    cp $H/VERSION $RUN/payload/VERSION; chmod +x $RUN/bin/* $RUN/payload/bin/* 2>/dev/null
    # macOS Finder leaves ._<name> and .DS_Store files on the card: they never go into the camera
    $RUN/bin/busybox find $RUN \( -name '._*' -o -name '.DS_Store' \) -type f -exec rm -f {} \; 2>/dev/null
    if [ ! -x $RUN/bin/busybox ] || [ ! -f $RUN/start.sh ] || [ ! -f $RUN/payload/init ] || [ ! -x $RUN/payload/bin/7h-keys ]; then
      # incomplete package on the card: say it on the factory OSD and on the card, start nothing
      mkdir -p $H/logs
      echo "7hack boot $(date): incomplete package on the SD card (need 7hack/bin/busybox, 7hack/bin/7h-keys, 7hack/start.sh, 7hack/payload)" >> $H/logs/boot-error.txt 2>/dev/null
      sync
      # on the factory OSD, never blocking (busybox may be the file that is missing)
      ( dfmstool -s "osd string 2 7Hack: files missing on the SD card" >/dev/null 2>&1 & )
      sleep 1
      ( dfmstool -s "osd string 3 Copy the whole 7hack folder again (see 7hack/logs)" >/dev/null 2>&1 & )
      sleep ${BOOT_ERROR_WAIT:-10}
      exit 1
    fi
    cd /
    ( trap '' HUP; cd /; RUN=$RUN H=$H exec $RUN/bin/busybox setsid ${INSTALLER_SH:-/bin/sh} $RUN/start.sh \
        > /tmp/7hack-start.out 2>&1 < /dev/null ) &
    exit 0 ;;
  diag) DIAG=1 ;;
esac
# Diagnostic-only mode: on-screen feedback through the factory OSD (upstream nxinfo pattern),
# run read-only probes synchronously, then leave factory mode. No keyscan/menu.
if [ -n "${DIAG:-}" ] || [ -f $H/diag.only ]; then
  dfmsd -t & sleep 3
  dfmstool -s "osd string 2 7Hack $(cat $H/VERSION) - diagnostics running..."
  echo "[7hack] diag boot $(date) entry=${ENTRY:-dfms}" >> $LOG
  ENTRY=$ENTRY sh $H/diag.sh
  dfmstool -s "osd string 3 Done: $(ls $H/logs | wc -l) log(s) on SD. Power off now."
  sleep 20
  killall -KILL dfmsd 2>/dev/null
  exit 0
fi
# Both entry paths (nx-on-wake and info.tg) may fire; run once per wake.
pgrep -f "keyscan.*7hack" >/dev/null 2>&1 && exit 0
pgrep -f 7h-keys >/dev/null 2>&1 && exit 0
killall dfmsd 2>/dev/null          # factory-script entry leaves dfmsd on top of the touchscreen
echo "[7hack] boot $(cat $H/VERSION 2>/dev/null) $(date)" >> $LOG
MODEL=$(sed -n 2p /etc/version.info); FW=$(sed -n 1p /etc/version.info)
case "$MODEL" in NX1) ;; *) popup_timeout "7Hack: unsupported model $MODEL" 5; exit 0;; esac
# Hard gate: only firmware versions in the allow-list (patch offsets are version-specific)
grep -qx "$FW" $H/supported_fw.txt || { popup_timeout "7Hack: fw $FW not supported - safe mode" 5; SAFE=1; }
# Start the key and gesture watcher once (7h-keys, our static binary: keys, +/- twice, swipe from the top
# edge; it runs scripts/auto itself), the upstream keyscan only with an old package; it maps keys and
# gestures to $H/scripts/*.sh
if [ -x $H/bin/7h-keys ]; then $H/bin/7h-keys $H/scripts/ >/dev/null 2>&1 < /dev/null &
elif keyscan /dev/event0 /dev/event1 $H/scripts/ ; then :; fi &
# Re-apply mods the user enabled as defaults (each is a script in scripts/auto)
[ -z "$SAFE" ] && [ ! -x $H/bin/7h-keys ] && for m in $H/scripts/auto/*.sh; do [ -f "$m" ] && sh "$m" >> $LOG 2>&1; done
MSG_READY="7Hack $(cat $H/VERSION) ready. Menu: swipe down from the top edge, or press +/- twice"
if [ -x "$H/bin/7h-popup" ]; then "$H/bin/7h-popup" "$MSG_READY" 3
else popup_timeout "$MSG_READY" 3; fi
