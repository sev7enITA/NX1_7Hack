#!/bin/sh
# SD dispatcher. The default mode stages in RAM, then start.sh validates the body before writing p14.
H=${H:-/mnt/mmc/7hack}
LOG=/tmp/7hack.log
export PATH=$H/bin:$PATH
# One-shot modes selected by the MODE file on the SD card:
#   backup -> read-only body backup
#   diag   -> read-only diagnostics
#   start  -> start 7Hack from /opt/usr/7hack (default); optional SD preference recovery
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
    # info.tg and the optional nx-on-wake hook can both call this dispatcher.
    # The lock lives in RAM and is cleared by a cold boot.
    mkdir "$RUN.start-lock" 2>/dev/null || exit 0
    (
      set -e
      rm -rf "$RUN"
      mkdir -p "$RUN/bin" "$RUN/payload/bin"
      cp "$H/bin/busybox" "$RUN/bin/"
      cp "$H/start.sh" "$H/VERSION" "$H/supported_fw.txt" "$RUN/"
      cp -R "$H/payload/." "$RUN/payload/"
      for f in 7h-ctl 7h-keys 7h-vision 7h-holygrail 7h-exif 7h-precapture 7h-cliprate 7h-touch-session 7h-hud 7h-stack 7h-lut3d 7h-ota-verify 7h-menu 7h-popup 7h-button 7h-viewer busybox mod_gui keyscan popup_ok popup_entry popup_timeout focus_buttons focus_stack onscreen_key shutter_to_rec mod_lapse poker; do
        cp "$H/bin/$f" "$RUN/payload/bin/"
      done
      if [ -r "$H/bin/dropbearmulti" ]; then
        cp "$H/bin/dropbearmulti" "$RUN/payload/bin/"
        ln -s dropbearmulti "$RUN/payload/bin/dropbear"
        ln -s dropbearmulti "$RUN/payload/bin/dropbearkey"
      fi
      cp "$H/VERSION" "$RUN/payload/VERSION"
      chmod +x "$RUN/bin/busybox" "$RUN/payload/bin/"*
      "$RUN/bin/busybox" find "$RUN" \( -name '._*' -o -name '.DS_Store' \) -type f -exec rm -f {} \;
      test -s "$RUN/payload/init"
      test -s "$RUN/payload/scripts/menu.7hm"
    )
    if [ "$?" -ne 0 ]; then
      mkdir -p "$H/logs"
      echo "7hack boot $(date): incomplete SD package; activation refused" >> "$H/logs/boot-error.txt"
      sync
      (dfmstool -s "osd string 2 7Hack: incomplete SD package" >/dev/null 2>&1) &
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
# An absent or unknown mode must never fall back to starting camera controls.
mkdir -p "$H/logs"
printf '%s\n' '7Hack: absent or unsupported MODE; nothing started' >> "$H/logs/boot-error.txt"
exit 2
