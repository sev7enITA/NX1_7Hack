#!/bin/sh
# Emulated end-to-end test of sdcard/7hack/installer/install.sh (MODE=backup).
# Runs the installer with the ARM busybox shipped on the SD card (qemu-user), against a fake
# camera built from the real fw 1.41 /etc/parttab + version.info. Usage (in the build container):
#   sh tests/installer/run.sh
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
BB=$ROOT/vendor/bin/busybox
FIX=$ROOT/tests/installer/fixtures
pass=0; failn=0
ok()  { echo "PASS $*"; pass=$((pass+1)); }
ko()  { echo "FAIL $*"; failn=$((failn+1)); }

mkcam() {  # mkcam <dir> <stock|nxks2> [fw]
  C=$1; rm -rf "$C"; mkdir -p "$C/sys/etc" "$C/sys/usr/sbin" "$C/sys/opt/usr" "$C/sys/proc" \
    "$C/sys/sys/block/mmcblk0/device" "$C/sys/sys/class/power_supply/battery" "$C/dev" "$C/sd/7hack"
  cp "$FIX/parttab" "$C/sys/etc/parttab"
  if [ -n "${3:-}" ]; then printf '%s\nNX1\n' "$3" > "$C/sys/etc/version.info"; else cp "$FIX/version.info" "$C/sys/etc/"; fi
  echo 150100474e3530504211a3c4d61b2b00 > "$C/sys/sys/block/mmcblk0/device/cid"
  echo 85 > "$C/sys/sys/class/power_supply/battery/capacity"
  mkdir -p "$C/sys/opt/dbspace"; echo settings > "$C/sys/opt/dbspace/.app.db"
  mkdir -p "$C/sys/opt/storage/sdcard"; head -c 2000000 /dev/urandom > "$C/sys/opt/storage/sdcard/BIG.JPG"   # the SD itself
  : > "$C/sys/proc/partitions"
  i=1
  for p in mmcblk0p1 mmcblk0p2 mmcblk0p3 mmcblk0p5 mmcblk0p8 mmcblk0boot0 mmcblk0boot1; do
    head -c $((i*65536)) /dev/urandom > "$C/dev/$p"
    echo " 179 $i $((i*64)) $p" >> "$C/sys/proc/partitions"; i=$((i+1))
  done
  head -c 300000 /dev/urandom > "$C/sys/usr/sbin/bluetoothd"
  if [ "$2" = nxks2 ]; then
    mv "$C/sys/usr/sbin/bluetoothd" "$C/sys/usr/sbin/bluetoothd.orig"
    printf '#!/bin/bash\nif [ -x /opt/usr/nx-ks/init.sh ]; then\n  /opt/usr/nx-ks/init.sh\nfi\n' > "$C/sys/usr/sbin/bluetoothd"
    mkdir -p "$C/sys/opt/usr/nx-ks/auto"; echo x > "$C/sys/opt/usr/nx-ks/init.sh"
  fi
  cp -R "$ROOT/sdcard/7hack/." "$C/sd/7hack/"; cp "$ROOT/build/VERSION" "$C/sd/7hack/VERSION" 2>/dev/null || cp "$ROOT/VERSION" "$C/sd/7hack/VERSION"
  echo nx_cs.adj > "$C/sd/info.tg"
  # binaries the install mode copies from the SD (cross-built ones when available, else stand-ins)
  for b in 7h-ctl 7h-keys 7hack-wake 7h-vision 7h-holygrail 7h-exif 7h-precapture; do cp "$ROOT/build/bin/$b" "$C/sd/7hack/bin/" 2>/dev/null || echo "stand-in $b" > "$C/sd/7hack/bin/$b"; done
  for b in 7h-hud 7h-stack 7h-lut3d 7h-menu 7h-popup 7h-button 7h-viewer; do cp "$ROOT/build/dyn/$b" "$C/sd/7hack/bin/" 2>/dev/null || echo "stand-in $b" > "$C/sd/7hack/bin/$b"; done
  for b in mod_gui keyscan popup_ok popup_entry popup_timeout focus_buttons focus_stack onscreen_key shutter_to_rec mod_lapse poker; do
    cp "$ROOT/vendor/bin/$b" "$C/sd/7hack/bin/" 2>/dev/null || echo "stand-in $b" > "$C/sd/7hack/bin/$b"; done
  cp "$BB" "$C/sd/7hack/bin/busybox"
  # what macOS Finder leaves on a FAT card (AppleDouble files): must never reach the camera
  for f in payload/._init payload/scripts/._splash.sh payload/scripts/auto/._splash.sh payload/.DS_Store payload/scripts/auto/.DS_Store bin/._7h-keys; do echo junk > "$C/sd/7hack/$f"; done
}
# Shell used to run the installer: SHELL_UNDER_TEST=camera (default when build/sysroot exists: the
# NX1's /bin/sh is bash 4.1.5) or busybox (ash; signal-trap recording is not guaranteed there)
# (the camera's own /bin/bash from fw 1.41, run through the camera's glibc 2.13 under qemu).
CAMSH=""
[ -d "$ROOT/build/sysroot/lib" ] && DEFSH=camera || DEFSH=busybox
if [ "${SHELL_UNDER_TEST:-$DEFSH}" = camera ]; then
  S=$ROOT/build/sysroot; debugfs -R "dump /bin/bash /tmp/cam-bash" $ROOT/build/fw/06_chunk-06.img 2>/dev/null; chmod +x /tmp/cam-bash
  CAMSH="$S/lib/ld-2.13.so --library-path $S/lib:$S/usr/lib /tmp/cam-bash"
  echo "shell under test: camera bash ($($CAMSH --version | head -1))"
else echo "shell under test: busybox ash"; fi
runsh() { if [ -n "$CAMSH" ]; then $CAMSH "$@"; else "$BB" sh "$@"; fi; }
runinst() {  # runinst <dir> -> exit code
  C=$1
  SD=$C/sd DEV=$C/dev SYSROOT=$C/sys BB=$BB NO_OSD=1 SETTLE_UPTIME=0 NOW=TEST MODE=backup \
    runsh "$C/sd/7hack/installer/install.sh" >/dev/null 2>&1 && echo 0 || echo $?
}
runmode() {  # runmode <dir> <MODE> [VAR=value...] -> exit code
  C=$1; M=$2; shift 2
  ( for kv in "$@"; do export "$kv"; done
    SD=$C/sd DEV=$C/dev SYSROOT=$C/sys BB=$BB NO_OSD=1 SETTLE_UPTIME=0 NOW=$M-$(date +%s%N | cut -c1-13) MODE=$M \
      runsh "$C/sd/7hack/installer/install.sh" >/dev/null 2>&1 ) && echo 0 || echo $?
}
W=$(mktemp -d)
# fake prefman: instant for every section except 'dump 5', which hangs (tests the per-call timeout)
mkdir -p $W/fakebin
cat > $W/fakebin/prefman <<'PM'
#!/bin/sh
[ "$1 $2" = "dump 5" ] && sleep 60
echo "prefman $1 section $2 value = 0x1234"
PM
chmod +x $W/fakebin/prefman
# fake dfmstool (0.8): records what start.sh shows on the factory OSD
printf '#!/bin/sh\necho "$*" >> %s/osd.txt\n' $W > $W/fakebin/dfmstool; chmod +x $W/fakebin/dfmstool
rm -f $W/osd.txt
PATH=$W/fakebin:$PATH; export PATH

# 1. stock camera (default scenario)
mkcam $W/a stock; rc=$(runinst $W/a); D=$(ls -d $W/a/sd/7hack-backup/NX1-*-TEST)
[ "$rc" = 0 ] && ok "stock: exit 0" || ko "stock: exit $rc"
grep -q '^state=stock' $D/REPORT.txt && ok "stock: detected as stock" || ko "stock: state"
grep -q '^result=OK' $D/REPORT.txt && ok "stock: result OK" || ko "stock: result"
n=$(ls $D/partitions | wc -l); [ "$n" = 7 ] && ok "stock: 7 partitions saved" || ko "stock: $n partitions"
(cd $D && "$BB" sha256sum -c SHA256SUMS >/dev/null) && ok "stock: SHA256SUMS verify" || ko "stock: sha"
cmp -s $D/partitions/adj.img $W/a/dev/mmcblk0p1 && ok "stock: adj byte-identical" || ko "stock: adj differs"
[ -f $W/a/sd/info.tg.done ] && [ ! -f $W/a/sd/info.tg ] && ok "stock: trigger disarmed" || ko "stock: trigger"
[ -f $D/files/opt.tar.gz ] && ok "stock: /opt archived" || ko "stock: opt"
"$BB" tar -tzf $D/files/opt.tar.gz | grep -q dbspace && ok "stock: opt has settings" || ko "stock: opt content"
"$BB" tar -tzf $D/files/opt.tar.gz | grep -q -E "storage|opt/usr" && ko "stock: opt archive includes SD or /opt/usr!" || ok "stock: SD and /opt/usr excluded"
ls $D/files | grep -q nx-ks && ko "stock: unexpected mod archive" || ok "stock: no mod archives"
n=$(ls $D/prefman | wc -l); [ "$n" = 2 ] && ok "stock: prefman section 0 only (info+dump)" || ko "stock: prefman files $n"
grep -q 'section 0' $D/prefman/info_0.txt && ok "stock: prefman content saved" || ko "stock: prefman empty"
[ -s $D/files/version.info ] && [ -s $D/files/parttab ] && ok "stock: version.info/parttab saved" || ko "stock: etc files empty"
grep -q 'keep-awake=none' $D/install.log && ok "stock: keep-awake off by default (0.2.9)" || ko "stock: keep-awake default"
[ -s $W/a/sd/7hack/logs/heartbeat-TEST.txt ] && ok "stock: heartbeat written to the SD" || ko "stock: no SD heartbeat"
grep -q 'usb=' $W/a/sd/7hack/logs/runs.txt && ok "stock: run recorded in logs/runs.txt" || ko "stock: runs.txt"
pl=$(grep -n 'prefman done' $D/install.log | cut -d: -f1); bl=$(grep -n 'verified boot1' $D/install.log | cut -d: -f1)
[ -n "$pl" ] && [ -n "$bl" ] && [ "$bl" -gt "$pl" ] && ok "stock: boot areas saved last (after settings)" || ko "stock: order pl=$pl bl=$bl"

# 1b. resume (0.2.11): a run that stops after the partitions is continued by the next cold boot
mkcam $W/r stock
SD=$W/r/sd DEV=$W/r/dev SYSROOT=$W/r/sys BB=$BB NO_OSD=1 SETTLE_UPTIME=0 NOW=R1 MODE=backup STOP_AFTER=partitions \
  runsh "$W/r/sd/7hack/installer/install.sh" >/dev/null 2>&1 && rc1=0 || rc1=$?
R=$(ls -d $W/r/sd/7hack-backup/NX1-*-R1)
[ "$rc1" = 9 ] && [ -f $R/.ok-part-adj ] && [ ! -f $R/.done ] && ok "resume: first run stopped after partitions" || ko "resume: first run rc=$rc1"
SD=$W/r/sd DEV=$W/r/dev SYSROOT=$W/r/sys BB=$BB NO_OSD=1 SETTLE_UPTIME=0 NOW=R2 MODE=backup \
  runsh "$W/r/sd/7hack/installer/install.sh" >/dev/null 2>&1 && rc2=0 || rc2=$?
[ "$rc2" = 0 ] && ! ls -d $W/r/sd/7hack-backup/NX1-*-R2 >/dev/null 2>&1 && ok "resume: second run reused the same folder" || ko "resume: rc=$rc2 / new folder created"
grep -q 'adj already saved (resume)' $R/install.log && ok "resume: saved partitions skipped" || ko "resume: partitions re-read"
grep -q '^result=OK' $R/REPORT.txt && (cd $R && "$BB" sha256sum -c SHA256SUMS >/dev/null) && ok "resume: completes, SHA256SUMS verify" || ko "resume: not completed"
[ "$(grep -c '  partitions/adj.img' $R/SHA256SUMS)" = 1 ] && [ "$(grep -c '  files/opt.tar.gz' $R/SHA256SUMS)" = 1 ] && ok "resume: no duplicate checksums" || ko "resume: duplicate sums"
cmp -s $R/partitions/pref.img $W/r/dev/mmcblk0p2 && ok "resume: chunked copy byte-identical" || ko "resume: pref differs"

# 1c. crash guard (0.2.12): a step that took the camera down (.try without .ok) is skipped, never retried
mkcam $W/g stock; G1=$W/g/sd/7hack-backup/NX1-x-G0; mkdir -p $G1/partitions $G1/files $G1/prefman
BODYG=$(echo 150100474e3530504211a3c4d61b2b00 | "$BB" sha256sum | cut -c1-8); mv $G1 $W/g/sd/7hack-backup/NX1-$BODYG-G0; G1=$W/g/sd/7hack-backup/NX1-$BODYG-G0
touch $G1/.resumable $G1/.try-pm-0; echo attempt=G0 > $G1/REPORT.txt
SD=$W/g/sd DEV=$W/g/dev SYSROOT=$W/g/sys BB=$BB NO_OSD=1 SETTLE_UPTIME=0 NOW=G1 MODE=backup \
  runsh "$W/g/sd/7hack/installer/install.sh" >/dev/null 2>&1 && rcg=0 || rcg=$?
grep -q 'step pm-0 SKIPPED' $G1/install.log && grep -q '^crashed_step=pm-0' $G1/REPORT.txt && ok "crash guard: crashed step skipped and reported" || ko "crash guard: rc=$rcg"
grep -q '^result=OK_WITH_SKIPPED_STEPS' $G1/REPORT.txt && [ ! -s $G1/prefman/dump_0.txt ] && ok "crash guard: result flags the skip, step not retried" || ko "crash guard: result"
# attempts cap
mkcam $W/h stock; H1=$W/h/sd/7hack-backup/NX1-$BODYG-H0; mkdir -p $H1/partitions $H1/files $H1/prefman; touch $H1/.resumable
for i in 1 2 3 4 5 6 7 8 9; do echo attempt=old$i >> $H1/REPORT.txt; done
for i in 1 2 3 4 5 6; do echo run=H$i >> $H1/REPORT.txt; done
SD=$W/h/sd DEV=$W/h/dev SYSROOT=$W/h/sys BB=$BB NO_OSD=1 SETTLE_UPTIME=0 NOW=H7 MODE=backup \
  runsh "$W/h/sd/7hack/installer/install.sh" >/dev/null 2>&1 && rch=0 || rch=$?
[ "$rch" = 4 ] && grep -q '^result=GAVE_UP' $H1/REPORT.txt && [ -f $W/h/sd/info.tg.done ] && ok "attempt cap: gives up after 6 tries and disarms" || ko "attempt cap: rc=$rch"

# 2. camera with NX-KS2 (the reference body)
mkcam $W/b nxks2; rc=$(runinst $W/b); D=$(ls -d $W/b/sd/7hack-backup/NX1-*-TEST)
[ "$rc" = 0 ] && ok "nxks2: exit 0" || ko "nxks2: exit $rc"
grep -q '^state=modified' $D/REPORT.txt && ok "nxks2: detected as modified" || ko "nxks2: state"
grep -q 'NX-KS2' $D/REPORT.txt && ok "nxks2: NX-KS2 named" || ko "nxks2: name"
[ -f $D/files/opt_usr_nx-ks.tar.gz ] && [ -f $D/files/bluetoothd.orig ] && ok "nxks2: mod + hook backed up" || ko "nxks2: mod backup"
[ -f $W/b/sys/usr/sbin/bluetoothd.orig ] && [ -d $W/b/sys/opt/usr/nx-ks ] && ok "nxks2: camera untouched" || ko "nxks2: camera modified!"

# 2b. install modes (0.3.0)
mkcam $W/i nxks2; [ "$(runinst $W/i)" = 0 ] || ko "install: prior backup failed"
ORIG_SHA=$("$BB" sha256sum $W/i/sys/usr/sbin/bluetoothd.orig | cut -d' ' -f1)
I=$(ls -d $W/i/sd/7hack-backup/NX1-*-TEST)
echo nx_cs.adj > $W/i/sd/info.tg
rc=$(runmode $W/i install-dryrun STOCK_BTD_SHA=$ORIG_SHA)
[ "$rc" = 0 ] && grep -q '^install_result=DRYRUN_OK' $I/REPORT.txt && ok "dry run: completes (reuses the complete backup)" || ko "dry run: rc=$rc"
[ ! -e $W/i/sys/usr/local/bin/7hack-wake ] && [ ! -d $W/i/sys/opt/usr/7hack ] && [ -d $W/i/sys/opt/usr/nx-ks ] && [ -e $W/i/sys/usr/sbin/bluetoothd.orig ] \
  && ok "dry run: camera untouched" || ko "dry run: camera modified!"
grep -q 'WOULD: install .*7hack-wake' $I/install.log && ok "dry run: actions listed" || ko "dry run: no plan in log"
echo nx_cs.adj > $W/i/sd/info.tg
rc=$(runmode $W/i install STOCK_BTD_SHA=$ORIG_SHA AUTO_CONFIRM=1)
[ "$rc" = 0 ] && grep -q '^install_result=INSTALLED' $I/REPORT.txt && ok "install (NX-KS2 body): completes" || ko "install: rc=$rc"
S=$W/i/sys
[ -f $S/usr/local/bin/7hack-wake ] && grep -q 'KERNEL=="mmcblk1".*RUN+="/usr/local/bin/7hack-wake"' $S/etc/udev/rules.d/99-7hack.rules \
  && ok "install: hook binary and udev rule" || ko "install: hook files"
(cd $S/opt/usr/7hack && "$BB" sha256sum -c SHA256SUMS >/dev/null) && [ -x $S/opt/usr/7hack/init ] && ok "install: payload verified" || ko "install: payload"
[ -z "$(find $S/opt/usr/7hack -name '._*' 2>/dev/null)" ] && ok "install: macOS ._ files not copied to the camera" || ko "install: ._ files copied"
[ "$("$BB" sha256sum $S/usr/sbin/bluetoothd | cut -d' ' -f1)" = "$ORIG_SHA" ] && [ ! -e $S/usr/sbin/bluetoothd.orig ] \
  && ok "install: stock bluetoothd restored, .orig removed" || ko "install: bluetoothd"
[ -d $S/opt/usr/7hack-disabled/nx-ks ] && [ ! -e $S/opt/usr/nx-ks ] && [ -f $S/opt/usr/7hack-disabled/bluetoothd.nxks2 ] \
  && ok "install: NX-KS2 moved aside (not deleted)" || ko "install: NX-KS2 handling"
ls $S/usr/local/bin $S/etc/udev/rules.d | grep -q 7h-tmp && ko "install: temp files left" || ok "install: no temp files left"
[ -f $W/i/sd/info.tg.done ] && ls $I/install-record-*.txt >/dev/null 2>&1 && ok "install: disarmed, record written" || ko "install: record/disarm"
echo nx_cs.adj > $W/i/sd/info.tg
rc=$(runmode $W/i uninstall AUTO_CONFIRM=1)
[ "$rc" = 0 ] && [ ! -e $S/usr/local/bin/7hack-wake ] && [ ! -e $S/etc/udev/rules.d/99-7hack.rules ] && [ ! -d $S/opt/usr/7hack ] && ok "uninstall: hook and payload removed" || ko "uninstall: rc=$rc"
[ -d $S/opt/usr/7hack-disabled/nx-ks ] && [ "$("$BB" sha256sum $S/usr/sbin/bluetoothd | cut -d' ' -f1)" = "$ORIG_SHA" ] \
  && ok "uninstall: NX-KS2 files kept, stock bluetoothd kept" || ko "uninstall: kept files"
# stock body, install straight away (backup runs first), then a body with an unknown bluetoothd is refused
mkcam $W/j stock; SB=$("$BB" sha256sum $W/j/sys/usr/sbin/bluetoothd | cut -d' ' -f1)
rc=$(runmode $W/j install STOCK_BTD_SHA=$SB AUTO_CONFIRM=1); J=$(ls -d $W/j/sd/7hack-backup/NX1-*)
[ "$rc" = 0 ] && grep -qx 'result=OK' $J/REPORT.txt && grep -q '^install_result=INSTALLED' $J/REPORT.txt && [ -f $W/j/sys/usr/local/bin/7hack-wake ] \
  && [ "$("$BB" sha256sum $W/j/sys/usr/sbin/bluetoothd | cut -d' ' -f1)" = "$SB" ] && ok "install (stock body): backup then install, bluetoothd untouched" || ko "install stock: rc=$rc"
mkcam $W/k stock; rc=$(runmode $W/k install AUTO_CONFIRM=1); K=$(ls -d $W/k/sd/7hack-backup/NX1-*)
[ "$rc" = 5 ] && grep -q 'install_result=ABORTED' $K/REPORT.txt && [ ! -e $W/k/sys/usr/local/bin/7hack-wake ] && [ ! -d $W/k/sys/opt/usr/7hack ] \
  && ok "install: unknown bluetoothd refused before any write" || ko "install unknown btd: rc=$rc"
mkcam $W/n stock; SN=$("$BB" sha256sum $W/n/sys/usr/sbin/bluetoothd | cut -d' ' -f1)
rc=$(runmode $W/n install STOCK_BTD_SHA=$SN)    # no display, no auto-confirm -> not confirmed
N=$(ls -d $W/n/sd/7hack-backup/NX1-*)
grep -q 'install_result=CANCELLED' $N/REPORT.txt && [ ! -e $W/n/sys/usr/local/bin/7hack-wake ] && ok "install: not confirmed -> nothing written" || ko "install unconfirmed: rc=$rc"

# 2b'. installed menu: every entry resolves, scripts are executable, mod_gui limits respected
P=$W/j/sys/opt/usr/7hack/scripts
[ -x $P/EV_OK.sh ] && [ -x $P/EV_EV.sh ] && [ -f $P/mod_gui.cfg.NX1 ] && [ -x $W/j/sys/opt/usr/7hack/bin/mod_gui ] && [ -x $W/j/sys/opt/usr/7hack/bin/7h-keys ] \
  && ok "menu: installed (EV_EV.sh, EV_OK.sh, main menu, mod_gui, 7h-keys)" || ko "menu: not installed"
mbad=""
for c in $P/*.cfg $P/mod_gui.cfg.NX1; do
  n=$(grep -c '|' $c); [ "$n" -le 24 ] || mbad="$mbad $(basename $c):$n-items"
  while IFS='|' read -r typ label cmd; do
    case "$typ" in ''|\#*) continue;; esac
    case "$cmd" in
      @*) t=${cmd#@}; [ -f "$P/$t.NX1" ] || [ -f "$P/$t" ] || mbad="$mbad $(basename $c):missing-menu-$t" ;;
      *) f=${cmd%% *}; [ -x "$P/$f" ] || mbad="$mbad $(basename $c):not-executable-$f"
         [ "$typ" = checkbox ] && [ "$f" != "$cmd" ] && mbad="$mbad $(basename $c):checkbox-with-args-$cmd" ;;
    esac
  done < $c
done
[ -z "$mbad" ] && ok "menu: every entry resolves (submenus, executable scripts, <=24 items)" || ko "menu:$mbad"
grep -l '/mnt/mmc' $P/*.sh $W/j/sys/opt/usr/7hack/init >/dev/null 2>&1 && ko "menu: scripts depend on the SD path" || ok "menu: scripts run from /opt/usr/7hack only"
sbad=""; for f in $P/*.sh $W/j/sys/opt/usr/7hack/init; do runsh -n $f 2>/dev/null || sbad="$sbad $(basename $f)"; done
[ -z "$sbad" ] && ok "menu: all scripts parse with the camera shell" || ko "menu: syntax errors:$sbad"

# 2c. 7hack-wake daemon logic (--once), when the cross-built binary is available
if [ -x "$ROOT/build/bin/7hack-wake" ] && "$ROOT/build/bin/7hack-wake" --version >/dev/null 2>&1; then
  T=$W/wake; mkdir -p $T/sd; printf '#!/bin/sh\ntouch %s/ran\n' $T > $T/init
  echo "/dev/mmcblk1p1 $T/sd exfat rw 0 0" > $T/mounts
  E="SEVENH_MOUNTS=$T/mounts SEVENH_SD=$T/sd SEVENH_INIT=$T/init SEVENH_LOG=$T/log SEVENH_CGROUP=$T/cg"
  { env $E "$ROOT/build/bin/7hack-wake" --once || true; }; sleep 1
  [ -f $T/ran ] && ok "7hack-wake: runs init when the SD is mounted" || ko "7hack-wake: init not run"
  rm -f $T/ran; touch $T/sd/7hack-off; { env $E "$ROOT/build/bin/7hack-wake" --once || true; }; sleep 1
  [ ! -f $T/ran ] && grep -q 'kill switch' $T/log && ok "7hack-wake: kill switch respected" || ko "7hack-wake: kill switch"
  rm -f $T/sd/7hack-off; : > $T/mounts; { env $E "$ROOT/build/bin/7hack-wake" --once || true; }; sleep 1
  [ ! -f $T/ran ] && ok "7hack-wake: nothing when the SD is not mounted" || ko "7hack-wake: ran without SD"
fi

# 3. refusals
mkcam $W/c stock 1.40; rc=$(runinst $W/c); [ "$rc" != 0 ] && grep -q 'not supported' $W/c/sd/7hack-backup/*/REPORT.txt && ok "refuses fw 1.40" || ko "fw gate"
mkcam $W/d stock; echo 12 > $W/d/sys/sys/class/power_supply/battery/capacity; rc=$(runinst $W/d)
[ "$rc" != 0 ] && grep -q 'battery 12%' $W/d/sd/7hack-backup/*/REPORT.txt && ok "refuses low battery" || ko "battery gate"
[ -f $W/d/sd/info.tg.done ] && ok "aborted run also disarms trigger" || ko "abort disarm"

# 3b. USB cable connected -> refuse, keep the trigger, write nothing on the SD
mkcam $W/u stock; mkdir -p $W/u/sys/sys/devices/platform/jack; echo 1 > $W/u/sys/sys/devices/platform/jack/usb_online
rc=$(runinst $W/u)
[ "$rc" = 3 ] && ok "USB connected: refuses (exit 3)" || ko "USB connected: rc=$rc"
[ -f $W/u/sd/info.tg ] && ok "USB connected: trigger kept for next boot" || ko "USB connected: trigger lost"
[ ! -d $W/u/sd/7hack-backup ] && ok "USB connected: nothing written to SD" || ko "USB connected: SD written"
[ ! -e $W/u/sd/7hack/logs/heartbeat-TEST.txt ] && ok "USB connected: no SD heartbeat" || ko "USB connected: SD heartbeat written"
mkcam $W/u2 stock; mkdir -p $W/u2/sys/sys/devices/platform/jack; echo 2 > $W/u2/sys/sys/devices/platform/jack/usb_online
[ "$(runinst $W/u2)" = 3 ] && [ ! -d $W/u2/sd/7hack-backup ] && ok "USB usb_online=2: refuses, nothing written" || ko "usb_online=2 not refused"
mkcam $W/v stock; mkdir -p $W/v/sys/sys/devices/platform/jack; echo 0 > $W/v/sys/sys/devices/platform/jack/usb_online
[ "$(runinst $W/v)" = 0 ] && ok "USB unplugged (usb_online=0): runs" || ko "usb_online=0 blocked"

# 4. SIGTERM (seen on the real NX1 ~6 s after start) must be recorded and must NOT stop the read-only backup
mkcam $W/e stock; head -c 40000000 /dev/urandom > $W/e/dev/mmcblk0p8
( SD=$W/e/sd DEV=$W/e/dev SYSROOT=$W/e/sys BB=$BB NO_OSD=1 SETTLE_UPTIME=0 NOW=TEST MODE=backup \
    runsh "$W/e/sd/7hack/installer/install.sh" >/dev/null 2>&1 ) &
sleep 4
for d in /proc/[0-9]*; do   # signal only the installer shell
  { tr '\0' ' ' < $d/cmdline | grep -q "$W/e/sd/7hack/installer/install.sh" && kill -TERM ${d#/proc/}; } 2>/dev/null
done
wait 2>/dev/null || true
E=$(ls -d $W/e/sd/7hack-backup/*)
grep -q 'SIGNAL TERM received' $E/install.log && ok "TERM is recorded in log" || ko "TERM not recorded"
grep -q '^signal_TERM=' $E/REPORT.txt && ok "TERM is recorded in REPORT" || ko "TERM not in REPORT"
grep -q '^result=OK' $E/REPORT.txt && ok "backup completes despite TERM" || ko "backup stopped by TERM"
[ -s $E/signals.txt ] && ok "process snapshot taken at signal" || ko "no signals.txt"
[ -s $E/heartbeat.txt ] && [ -f $E/.done ] && ok "heartbeat ran and stopped" || ko "heartbeat"
grep -q -E '^\[[0-9.?]+\] ' $E/install.log && ok "log lines are timestamped" || ko "no timestamps"

# 5. every busybox applet the SD scripts rely on must exist in the shipped busybox
APPLETS=$("$BB" --list)
for a in setsid sha256sum dd tar du df stat awk cut tr sed grep basename wc killall mv cp mkdir sync date cat head telnetd pidof timeout ln rmdir readlink chmod setsid; do
  echo "$APPLETS" | grep -qx "$a" || ko "busybox applet missing: $a"
done
for a in $(cat $ROOT/sdcard/7hack/boot.sh $ROOT/sdcard/7hack/installer/install.sh $ROOT/sdcard/7hack/scripts/*.sh \
           | grep -v '^[[:space:]]*#' | grep -o -E '(/busybox|\$BB|\$\{BB\}) [a-z0-9]+' | awk '{print $2}' | grep -v -x -E 'sh' | sort -u); do
  echo "$APPLETS" | grep -qx "$a" && ok "applet used by scripts exists: $a" || ko "applet used by scripts MISSING: $a"
done

# 5b. tools must run from RAM: the installer may not execute anything from the SD card
grep -n '\$H/bin' $ROOT/sdcard/7hack/installer/install.sh >/dev/null && ko "installer runs tools from the SD (\$H/bin)" || ok "installer uses RAM copies of its tools"
grep -q 'RUN=${RUN:-/tmp/7hack-run}' $ROOT/sdcard/7hack/boot.sh && grep -q 'cd /' $ROOT/sdcard/7hack/boot.sh && ok "boot.sh copies tools to RAM and leaves the SD as cwd" || ko "boot.sh RAM launch"

# 6. full path as on the camera: boot.sh (MODE=backup) -> detached installer
mkcam $W/f stock; echo backup > $W/f/sd/7hack/MODE
mkdir -p $W/f/sd/7hack/bin; cp "$BB" $W/f/sd/7hack/bin/busybox
SHWRAP=$W/camsh; if [ -n "$CAMSH" ]; then printf '#!/bin/sh\nexec %s "$@"\n' "$CAMSH" > $SHWRAP; else printf '#!/bin/sh\nexec %s sh "$@"\n' "$BB" > $SHWRAP; fi; chmod +x $SHWRAP
H=$W/f/sd/7hack SD=$W/f/sd DEV=$W/f/dev SYSROOT=$W/f/sys BB=$BB NO_OSD=1 SETTLE_UPTIME=0 NOW=TEST INSTALLER_SH=$SHWRAP \
  runsh $W/f/sd/7hack/boot.sh >/dev/null 2>&1; rc=$?
[ "$rc" = 0 ] && ok "boot.sh returns immediately (installer detached)" || ko "boot.sh rc=$rc"
i=0; while [ $i -lt 120 ] && ! grep -q '^result=' $W/f/sd/7hack-backup/*/REPORT.txt 2>/dev/null; do sleep 1; i=$((i+1)); done
[ -x /tmp/7hack-run/bin/busybox ] && [ -f /tmp/7hack-run/installer/install.sh ] && ok "boot.sh staged tools in /tmp/7hack-run" || ko "no RAM staging"
grep -q '^result=OK' $W/f/sd/7hack-backup/*/REPORT.txt 2>/dev/null && ok "boot.sh -> installer completes (result=OK)" || { ko "boot.sh path did not complete"; cat $W/f/sd/7hack/logs/installer.out 2>/dev/null | head -5; }

# 7. MODE=start (v0.5): payload to /opt/usr/7hack, init run, keyscan up, no rootfs file, trigger kept armed
startrun() {  # startrun <dir>: boot.sh MODE=start, wait for the SD start log
  C=$1; echo start > $C/sd/7hack/MODE
  printf '#!/bin/sh\necho 7h-keys > /proc/$$/comm\nsleep 20\n' > $C/sd/7hack/bin/7h-keys
  for b in popup_timeout 7h-ctl onscreen_key; do printf '#!/bin/sh\nexit 0\n' > $C/sd/7hack/bin/$b; done
  chmod +x $C/sd/7hack/bin/*; rm -f /tmp/7hack-keyscan.pid
  rmdir "$C/run-start.start-lock" 2>/dev/null || true
  H=$C/sd/7hack OPTU=$C/sys/opt/usr RUN=$C/run-start VERSION_INFO=$C/sys/etc/version.info START_SETTLE=1 FACTORY_EXIT_WAIT=0 BUTTON_WAIT=0 USB_WAIT=0 INSTALLER_SH=$SHWRAP \
    runsh $C/sd/7hack/boot.sh >/dev/null 2>&1
  i=0; while [ $i -lt 40 ] && ! ls $C/sd/7hack/logs/start-*.txt >/dev/null 2>&1; do sleep 1; i=$((i+1)); done
  sleep 1
}
mkcam $W/s stock; startrun $W/s; S=$W/s/sys
grep -q 'start_result=OK' $W/s/sd/7hack/logs/start-*.txt 2>/dev/null && ok "start: 7h-keys running (start_result=OK)" \
  || { ko "start: no OK result"; cat $W/s/sd/7hack/logs/start-*.txt /tmp/7hack-start.out 2>/dev/null | head -20; }
[ -f $S/opt/usr/7hack/init ] && [ -f $S/opt/usr/7hack/.complete ] && [ -x $S/opt/usr/7hack/bin/7h-keys ] \
  && grep -q 'sdtrigger cold' $S/opt/usr/7hack/log/boot.log && ok "start: payload in /opt/usr/7hack, init ran (cold)" || ko "start: payload/init"
[ -z "$(find $S/opt/usr/7hack $W/s/run-start -name '._*' -o -name '.DS_Store' 2>/dev/null)" ] && ok "start: macOS ._ and .DS_Store files not copied to the camera" || ko "start: macOS metadata files copied"
[ ! -f $S/opt/usr/7hack/scripts/auto/onscreen.sh ] && [ -x $S/opt/usr/7hack/scripts/auto/splash.sh ] && [ -f $S/opt/usr/7hack/scripts/auto/order ] \
  && [ ! -f $S/opt/usr/7hack/scripts/auto/norec.sh ] && ok "start: default mods on and executable (splash only; onscreen button & preference mods are opt-in)" || ko "start: default mods"
grep -q 'osd string 2 7Hack' $W/osd.txt && grep -q 'starting keys' $W/osd.txt && ok "start: progress is shown on the factory OSD (no EFL needed)" || ko "start: no OSD progress ($(tr '\n' '|' < $W/osd.txt))"
[ ! -e $S/usr/local/bin/7hack-wake ] && [ ! -d $S/etc/udev ] && [ -f $W/s/sd/info.tg ] && ok "start: no rootfs file, trigger kept armed" || ko "start: rootfs touched or trigger disarmed"
kill $(cat /tmp/7hack-keyscan.pid 2>/dev/null) 2>/dev/null || true
# v1.3.1: upgrade preserves $D/config/ across VERSION changes
mkdir -p $S/opt/usr/7hack/config && echo "none" > $S/opt/usr/7hack/config/jpeg_comp
echo "1.3.0-old" > $S/opt/usr/7hack/VERSION
rm -f $W/s/sd/7hack/logs/start-*.txt
startrun $W/s
[ "$(cat $S/opt/usr/7hack/config/jpeg_comp 2>/dev/null)" = "none" ] \
  && ok "start: preserves config/ across payload version upgrades" || ko "start: config/ lost on upgrade"
kill $(cat /tmp/7hack-keyscan.pid 2>/dev/null) 2>/dev/null || true
mkcam $W/s2 stock; touch $W/s2/sd/7hack-off; startrun $W/s2
grep -q 'kill switch' $W/s2/sd/7hack/logs/start-*.txt 2>/dev/null && [ ! -d $W/s2/sys/opt/usr/7hack ] && ok "start: kill switch -> nothing started" || ko "start: kill switch"
# incomplete package on the card (files missing): said on the OSD and on the card, nothing is started
mkcam $W/p stock; echo start > $W/p/sd/7hack/MODE; rm -f $W/p/sd/7hack/bin/7h-keys
H=$W/p/sd/7hack OPTU=$W/p/sys/opt/usr RUN=$W/p/run-start VERSION_INFO=$W/p/sys/etc/version.info INSTALLER_SH=$SHWRAP runsh $W/p/sd/7hack/boot.sh >/dev/null 2>&1 || true
grep -q 'incomplete SD package' $W/p/sd/7hack/logs/boot-error.txt 2>/dev/null && [ -z "$(ls $W/p/sd/7hack/logs/start-*.txt 2>/dev/null)" ] \
  && ok "start: incomplete package -> OSD message + 7hack/logs/boot-error.txt, nothing started" || ko "start: incomplete package not reported"

# 8. 0.6.0 fixes (assessment P0)
mkcam $W/u stock; echo 1 > $W/u/usb_online; USB_ONLINE=$W/u/usb_online; export USB_ONLINE; startrun $W/u; unset USB_ONLINE
grep -q 'USB cable connected' $W/u/sd/7hack/logs/start-*.txt 2>/dev/null && [ ! -d $W/u/sys/opt/usr/7hack ] \
  && grep -q 'USB cable connected' $W/osd.txt && ok "start: USB cable in -> nothing started, said on the OSD" || ko "start: USB guard"
mkcam $W/r stock; startrun $W/r; R=$W/r/sys/opt/usr/7hack
[ ! -f /tmp/7hack-splash.done ] && ok "init: does not run auto/ itself (7h-keys does: no double splash)" || ko "init: ran auto/ scripts"
# update from an older version (pre-1.0.3): legacy auto/onscreen.sh present without .v103_clean_osd,
# splash.sh not yet active, norec.sh in mods.off, boot_blink.sh ticked, and telnet.pw exists
rm -f $R/scripts/auto/splash.sh $R/state/.v103_clean_osd; mkdir -p $R/state; echo "s h" > $R/state/telnet.pw
echo '#!/bin/sh' > $R/scripts/auto/onscreen.sh && chmod 0755 $R/scripts/auto/onscreen.sh
echo norec.sh > $R/state/mods.off
cp $R/scripts/boot_blink.sh $R/scripts/auto/boot_blink.sh; chmod 0755 $R/scripts/auto/boot_blink.sh
echo 1.0.3-next > $W/r/sd/7hack/VERSION
rm -f $W/r/sd/7hack/logs/start-*.txt; kill $(cat /tmp/7hack-keyscan.pid 2>/dev/null) 2>/dev/null || true; startrun $W/r
[ "$(cat $R/VERSION)" = 1.0.3-next ] && [ ! -f $R/scripts/auto/onscreen.sh ] && [ -f $R/state/previous-auto/onscreen.sh ] && grep -qx 'norec.sh' $R/state/mods.off && [ -f $R/state/telnet.pw ] && [ -d $R.prev ] \
  && ok "start: update keeps user state and previous payload" || ko "start: update lost user state"
[ -x $R/scripts/auto/splash.sh ] \
  && ok "start: update re-enables default mod (splash.sh) while respecting mods.off" || ko "start: default splash.sh not enabled after update"
[ ! -f $R/scripts/auto/boot_blink.sh ] && [ -f $R/state/previous-auto/boot_blink.sh ] \
  && ok "start: beta pauses inherited auto mods and keeps their record" || ko "start: inherited auto mods not isolated"
kill $(cat /tmp/7hack-keyscan.pid 2>/dev/null) 2>/dev/null || true
TL=$ROOT/sdcard/7hack/payload/scripts/tlogin.sh; TD=$W/tl; mkdir -p $TD/state; printf '#!/bin/sh\necho SHELL-OK\n' > $W/okshell; chmod +x $W/okshell
rc=0; out=$(echo x | SEVENH_D=$TD BB=$BB SHELL_AFTER_LOGIN=$W/okshell "$BB" sh $TL 2>&1) || rc=$?
[ $rc != 0 ] && echo "$out" | grep -q 'no telnet password set' && ok "telnet: refused while no password is set" || ko "telnet: no-password rc=$rc"
SALT=abc; echo "$SALT $(printf '%s%s' "$SALT" secret77 | "$BB" sha256sum | cut -d' ' -f1)" > $TD/state/telnet.pw
out=$(echo secret77 | SEVENH_D=$TD BB=$BB SHELL_AFTER_LOGIN=$W/okshell "$BB" sh $TL 2>&1) || true
echo "$out" | grep -q SHELL-OK && ok "telnet: right password gives the shell" || ko "telnet: right password: $out"
out=$(echo wrong | SEVENH_D=$TD BB=$BB SHELL_AFTER_LOGIN=$W/okshell "$BB" sh $TL 2>&1) || true
echo "$out" | grep -q SHELL-OK && ko "telnet: WRONG password accepted" || ok "telnet: wrong password refused"
grep -rn --exclude-dir='.*' 'telnetd -l /bin/bash' $ROOT/sdcard >/dev/null && ko "telnet: an open root shell is still started somewhere" || ok "telnet: no open root shell anywhere"
grep -rln --exclude-dir='.*' 'dev_menu\|nx_dev.adj\|custom firmware' $ROOT/sdcard/7hack/payload >/dev/null && ko "payload: obsolete DEV menu / wording left" || ok "payload: no DEV menu or 'custom firmware' wording"

# 9. 0.7.0/0.8: 7h-keys (cross-built, run under qemu): keys and touch gestures through named pipes
if [ -x "$ROOT/build/bin/7h-keys" ] && "$ROOT/build/bin/7h-keys" --version >/dev/null 2>&1; then
  K=$W/keys; mkdir -p $K/sc/auto; mkfifo $K/ev0 $K/ev1 $K/ev2
  for n in EV_OK EV_EV TOUCH_SWIPE TOUCH_TAP2; do printf '#!/bin/sh\necho %s >> %s/ran\n' $n $K > $K/sc/$n.sh; done
  printf '#!/bin/sh\necho auto >> %s/ran\n' $K > $K/sc/auto/a.sh
  printf '#!/bin/sh\necho zfirst >> %s/ran\n' $K > $K/sc/auto/z_first.sh
  printf '# z_first is listed in auto/order: it runs first and only once\nz_first\n' > $K/sc/auto/order
  SEVENH_KEYS_DEVS="$K/ev0 $K/ev1 $K/ev2" SEVENH_KEYS_TOUCH=$K/ev2 SEVENH_KEYS_PID=$K/pid SEVENH_KEYS_STATUS=$K/status SEVENH_KEYS_LOG=$K/dbg \
    SEVENH_CGROUP=$K/cgroup.tasks "$ROOT/build/bin/7h-keys" $K/sc debug >/dev/null 2>&1 & KPID=$!
  python3 - $K <<'PY'
import os, struct, sys, time
K=sys.argv[1]
# a reader must already hold the pipes (7h-keys opened them): otherwise say it and stop instead of hanging
for i in range(3):
    fd = os.open(K+'/ev%d'%i, os.O_WRONLY|os.O_NONBLOCK); os.close(fd)
w=[open(K+'/ev%d'%i,'wb',buffering=0) for i in range(3)]
def ev(t,c,v): return struct.pack('<IIHHi',0,0,t,c,v)
SYN,KEY,ABS=0,1,3
SLOT,TMAJ,MTX,MTY,MTID=0x2f,0x30,0x35,0x36,0x39
BTN_TOUCH=0x14a
def frame(touch,fingers):     # one MT protocol B frame, as the Melfas touchscreen sends it
    for slot,tid,x,y in fingers:
        w[2].write(ev(ABS,SLOT,slot)); w[2].write(ev(ABS,MTID,tid))
        if tid>=0:
            w[2].write(ev(ABS,MTX,x)); w[2].write(ev(ABS,MTY,y)); w[2].write(ev(ABS,TMAJ,8))
    w[2].write(ev(KEY,BTN_TOUCH,1 if touch else 0)); w[2].write(ev(SYN,0,0))
def k(c,v): w[0].write(ev(KEY,c,v))
time.sleep(1.0)
for y in (10,40,80,120,150): frame(True,[(0,101,300,y)]); time.sleep(0.03)    # from the top edge, 140 px down: TOUCH_SWIPE
frame(False,[(0,-1,300,150)]); time.sleep(0.5)
for y in (490,530,580,640,700): frame(True,[(0,108,500,y)]); time.sleep(0.03)  # same swipe with HDMI connected: the driver reports it in a
frame(False,[(0,-1,500,700)]); time.sleep(0.5)                                 # 1280x720 virtual screen below the LCD (y >= 480)
for y in (100,150,200,260): frame(True,[(0,102,300,y)]); time.sleep(0.03)    # starts mid-screen: nothing
frame(False,[(0,-1,300,260)]); time.sleep(0.5)
for y in (5,35,65): frame(True,[(0,103,300,y)]); time.sleep(0.03)            # from the edge but only 60 px: nothing
frame(False,[(0,-1,300,65)]); time.sleep(0.5)
frame(True,[(0,104,300,200)]); time.sleep(0.05)                              # two-finger tap: TOUCH_TAP2
frame(True,[(0,104,300,200),(1,105,420,260)]); time.sleep(0.10)
frame(False,[(0,-1,300,200),(1,-1,420,260)]); time.sleep(0.5)
frame(True,[(0,106,300,200)]); time.sleep(0.05)                              # two fingers sliding apart (a zoom): nothing
for x in (330,370,420): frame(True,[(0,106,x,200),(1,107,700-x,260)]); time.sleep(0.03)
frame(False,[(0,-1,420,200),(1,-1,280,260)]); time.sleep(0.5)
k(150,1);k(150,0); time.sleep(0.7)                                          # single +/- press: nothing
k(150,1);k(96,1);k(96,0);k(150,0); time.sleep(0.7)                          # +/- held + OK: EV_OK
k(150,1);k(150,0);k(150,1);k(150,0)                                         # +/- twice: EV_EV
time.sleep(1.5)
PY
  sleep 1; kill $KPID 2>/dev/null || true; wait $KPID 2>/dev/null || true
  RAN=$(cat $K/ran 2>/dev/null | tr '\n' ' ')
  [ "$(grep -c EV_OK $K/ran 2>/dev/null)" = 1 ] && ok "7h-keys: +/- held + OK opens the menu (EV_OK)" || ko "7h-keys: EV_OK ($RAN)"
  [ "$(grep -c EV_EV $K/ran 2>/dev/null)" = 1 ] && ok "7h-keys: +/- twice opens the menu, a single press does nothing" || ko "7h-keys: EV_EV count ($RAN)"
  [ "$(grep -c TOUCH_SWIPE $K/ran 2>/dev/null)" = 2 ] && ok "7h-keys: swipe down from the top edge = menu (also as reported with HDMI connected); mid-screen and short swipes ignored" || ko "7h-keys: swipe ($RAN)"
  [ "$(grep -c TOUCH_TAP2 $K/ran 2>/dev/null)" = 1 ] && ok "7h-keys: two-finger tap = menu; two fingers sliding ignored" || ko "7h-keys: two-finger tap ($RAN)"
  [ "$(head -n 1 $K/ran 2>/dev/null)" = zfirst ] && [ "$(grep -c zfirst $K/ran 2>/dev/null)" = 1 ] && grep -q auto $K/ran 2>/dev/null \
    && ok "7h-keys: auto/order runs first and once, then the other auto/ scripts" || ko "7h-keys: auto scripts ($RAN)"
  grep -q 'swipe=2 tap2=1' $K/status 2>/dev/null && grep -q "$K/ev2 (touch)" $K/status 2>/dev/null \
    && ok "7h-keys: status report for the SD log (devices, counters)" || ko "7h-keys: status file"
  grep -q 'gesture TOUCH_SWIPE y0=10 dy=140' $K/dbg 2>/dev/null && grep -q 'gesture TOUCH_SWIPE y0=6 dy=140' $K/dbg 2>/dev/null && grep -q 'gesture TOUCH_TAP2' $K/dbg 2>/dev/null \
    && ok "7h-keys: debug log names the gestures and their numbers (to map keys and the touchscreen on the camera)" || ko "7h-keys: debug log"
  [ -s $K/cgroup.tasks 2>/dev/null ] && [ "$(cat $K/cgroup.tasks 2>/dev/null)" = "$(cat $K/pid 2>/dev/null)" ] \
    && ok "7h-keys: leaves the cgroup of the service it was started in (di-camera-app.service from the SD trigger)" || ko "7h-keys: cgroup"
  grep -q 'debug=1' $K/status 2>/dev/null && ok "7h-keys: the status report says whether the input debug log is on" || ko "7h-keys: no debug flag in the status"
  # the "Input debug log" mod (menu > Mods): ticked = flag file + the watcher started again with it; unticked = flag
  # removed + the watcher started again. Run with the camera shell on a copy of the payload (env.sh honours SEVENH_D).
  PD=$K/pd; mkdir -p $PD/scripts $PD/state; cp $ROOT/sdcard/7hack/payload/scripts/env.sh $PD/scripts/
  for s in keysdebug off_keysdebug; do sed "s|/opt/usr/7hack/scripts/env.sh|$PD/scripts/env.sh|" $ROOT/sdcard/7hack/payload/scripts/$s.sh > $PD/scripts/$s.sh; done
  printf '#!/bin/sh\necho "init $*" >> %s/calls\necho "7h-keys test debug=1" > /tmp/7h-keys.status\n' $K > $PD/init; chmod +x $PD/init
  echo "7h-keys test debug=0" > /tmp/7h-keys.status; : > $K/calls
  SEVENH_D=$PD ${CAMSH:-$BB sh} $PD/scripts/keysdebug.sh >/dev/null 2>&1
  A1="$([ -f $PD/state/keys.debug ] && echo flag || echo noflag):$(grep -c 'init menu' $K/calls || true)"
  SEVENH_D=$PD ${CAMSH:-$BB sh} $PD/scripts/keysdebug.sh >/dev/null 2>&1       # from auto/ after a start: nothing to do
  A2=$(grep -c 'init menu' $K/calls || true)
  SEVENH_D=$PD ${CAMSH:-$BB sh} $PD/scripts/off_keysdebug.sh >/dev/null 2>&1
  A3="$([ -f $PD/state/keys.debug ] && echo flag || echo noflag):$(grep -c 'init menu' $K/calls || true)"
  [ "$A1" = "flag:1" ] && [ "$A2" = 1 ] && [ "$A3" = "noflag:2" ] \
    && ok "menu mod: input debug log on restarts the watcher with the flag, is silent at every start, off removes it" || ko "menu mod: input debug log (on:$A1 start:$A2 off:$A3)"
else ko "7h-keys: binary missing (toolchain/build.sh all)"; fi
# the menu scripts of the new gestures and mods, and the defaults mechanism
P2=$ROOT/sdcard/7hack/payload/scripts
[ -x $P2/TOUCH_TAP2.sh ] && [ -x $P2/button_show.sh ] && [ -x $P2/off_splash.sh ] && [ -f $P2/defaults ] && [ -f $P2/auto/order ] \
  && ok "payload: two-finger tap, show-button, off-splash, defaults and auto/order present" || ko "payload: 0.8 scripts missing"
Dmissing=""; for m in $(grep -v '^#' $P2/defaults); do [ -f "$P2/$m" ] || Dmissing="$Dmissing $m"; done
[ -z "$Dmissing" ] && ok "payload: every default mod has a script" || ko "payload: default mod without script:$Dmissing"
grep -q 'onscreen' $P2/auto/order && grep -q 'splash' $P2/auto/order && ok "payload: button and splash run before the other mods" || ko "payload: auto/order"
[ -x $P2/keysdebug.sh ] && [ -x $P2/off_keysdebug.sh ] && grep -q '^checkbox|Input debug log (keys, touch)|keysdebug.sh$' $P2/mods.cfg \
  && ok "payload: the input debug log is a mod of the menu (on/off)" || ko "payload: input debug log mod"
grep -q '7h-keys.status' $P2/save_logs.sh && grep -q '7h-keys.log' $P2/save_logs.sh && grep -q '/proc/bus/input/devices' $P2/save_logs.sh \
  && ok "payload: Save logs to SD keeps the watcher report, its debug log and the input devices" || ko "payload: save_logs.sh"
# 0.9: the bitrate mod. Five instructions of the stock movie library (mm_util_movie_video_bit_rate), rewritten in RAM at the
# places and with the bytes NX-KS2 uses on NX1 1.41. Stand-in poker, fake /proc/<pid>/maps, memory = stock bytes.
B=$W/br; PD=$B/pd; mkdir -p $PD/scripts $PD/state $PD/bin; cp $BB $PD/bin/busybox
cp $ROOT/sdcard/7hack/payload/scripts/env.sh $PD/scripts/
for s in bitrate off_bitrate; do sed "s|/opt/usr/7hack/scripts/env.sh|$PD/scripts/env.sh|" $ROOT/sdcard/7hack/payload/scripts/$s.sh > $PD/scripts/$s.sh; done
cp $ROOT/tests/installer/fixtures/poker-stub.sh $PD/bin/poker; chmod +x $PD/bin/poker
printf 'b40f6000-b40f8000 r-xp 00000000 b3:05 4242   /usr/lib/libmmutil_movie.so.0.0.0\nb40f8000-b40fa000 ---p 00002000 b3:05 4242   /usr/lib/libmmutil_movie.so.0.0.0\n' > $B/maps
# fake memory = the five stock instructions, at load address b40f6000 + their offset in the library
printf 'b40f69dc c0f2c443\nb40f6a24 c0f29333\nb40f683a c0f2fa23\nb40f6936 c0f23423\nb40f6a38 c0f27d13\n' > $B/mem
BR()  { SEVENH_D=$PD SEVENH_PID=4242 SEVENH_MAPS=$B/maps POKER_MEM=$B/mem ${CAMSH:-$BB sh} $PD/scripts/bitrate.sh "$@" 2>/dev/null; }
BRO() { SEVENH_D=$PD SEVENH_PID=4242 SEVENH_MAPS=$B/maps POKER_MEM=$B/mem ${CAMSH:-$BB sh} $PD/scripts/off_bitrate.sh 2>/dev/null; }
MEM() { cut -d' ' -f2 $B/mem | tr '\n' ' '; }
has() { case "$1" in *"$2"*) return 0;; esac; return 1; }
STOCKMEM="c0f2c443 c0f29333 c0f2fa23 c0f23423 c0f27d13 "
NXKMEM="c0f68913 c0f6ba23 c0f25d53 c0f25d53 c0f25d53 "
S0=$(BR status || true); M0=$(MEM)
BR nxks2 >/dev/null || true; M1=$(MEM); S1=$(BR || true); M2=$(MEM)
[ "$M0" = "$STOCKMEM" ] && [ "$S0" = "bitrate: caps now (Mbps): Pro 4K/FHD 80 Pro small 60 HQ 4K/FHD 50 HQ HD 37 HQ small 25" ] \
  && ok "bitrate: reads the five stock caps of fw 1.41 (80/60/50/37/25 Mbps)" || ko "bitrate: stock status ($S0 | $M0)"
[ "$M1" = "$NXKMEM" ] && ok "bitrate: NX-KS2 profile writes exactly the bytes NX-KS2 writes on this camera (160/180/90/90/90)" || ko "bitrate: NX-KS2 bytes ($M1)"
[ "$M2" = "$NXKMEM" ] && [ "$S1" = "bitrate: caps now (Mbps): Pro 4K/FHD 160 Pro small 180 HQ 4K/FHD 90 HQ HD 90 HQ small 90" ] \
  && ok "bitrate: applying again changes nothing; status reads the new caps" || ko "bitrate: idempotent ($M2 | $S1)"
awk '$1!="b40f6936"' $B/mem > $B/m2; echo "b40f6936 deadbeef" >> $B/m2; mv $B/m2 $B/mem
S2=$(BR stock || true); M3=$(MEM)
[ "$M3" = "c0f68913 c0f6ba23 c0f25d53 c0f25d53 deadbeef " ] && has "$S2" "unexpected code at hq2" \
  && ok "bitrate: an unexpected instruction (other firmware) -> nothing at all is written" || ko "bitrate: unknown bytes ($S2 | $M3)"
printf 'b40f69dc c0f2c443\nb40f6a24 c0f29333\nb40f683a c0f2fa23\nb40f6936 c0f23423\nb40f6a38 c0f27d13\n' > $B/mem
BR set pro1 120 >/dev/null; M4=$(MEM)
[ "$M4" = "c0f22773 c0f6ba23 c0f25d53 c0f25d53 c0f25d53 " ] && grep -qx 'pro1=120 pro2=180 hq1=90 hq2=90 hq3=90' $PD/state/bitrate.conf \
  && ok "bitrate: one cap of the profile can be changed (120 Mbps = the NX-KS2 encoding) and is saved" || ko "bitrate: set ($M4 $(cat $PD/state/bitrate.conf 2>/dev/null))"
S3=$(BR set pro1 500 || true); M5=$(MEM)
[ "$M5" = "$M4" ] && has "$S3" "35..400" && ok "bitrate: outside 35..400 Mbps is refused" || ko "bitrate: range ($S3)"
BR stock >/dev/null; M6=$(MEM); CP=$(cat $PD/state/bitrate.conf 2>/dev/null)
[ "$M6" = "$STOCKMEM" ] && [ "$CP" = "pro1=80 pro2=60 hq1=50 hq2=37 hq3=25" ] && ok "bitrate: stock restores the Samsung caps and saves them as the profile" || ko "bitrate: stock ($M6 | $CP)"
BR nxks2 >/dev/null; BRO; M7=$(MEM)
[ "$M7" = "$STOCKMEM" ] && [ ! -f $PD/state/bitrate.conf ] && ok "bitrate: the mod switched off = stock caps, profile forgotten" || ko "bitrate: off ($M7)"
S4=$(SEVENH_D=$PD SEVENH_PID= SEVENH_MAPS=/nonexistent POKER_MEM=$B/mem ${CAMSH:-$BB sh} $PD/scripts/bitrate.sh 2>/dev/null || true)
[ "$M7" = "$(MEM)" ] && has "$S4" "not found: nothing changed" && ok "bitrate: no camera app -> nothing changed" || ko "bitrate: no app ($S4)"
[ -x $P2/bitrate.sh ] && [ -x $P2/off_bitrate.sh ] && grep -q '^checkbox|Higher video bitrate, RAM only (NX-KS2 values)|bitrate.sh$' $P2/video.cfg \
  && ok "payload: the bitrate mod is in the Video menu, off by default" || ko "payload: bitrate mod/menu"
grep -q ' poker' $ROOT/sdcard/7hack/boot.sh && grep -q 'poker"' $ROOT/sdcard/7hack/installer/install-7hack.sh && [ -x $ROOT/vendor/bin/poker ] \
  && ok "payload: poker (upstream, GPLv3) is staged with the tools" || ko "payload: poker not staged"
grep -rn --exclude-dir='.*' -i 'killall dfmsd' $ROOT/sdcard/7hack/start.sh >/dev/null 2>&1 && ko "start: dfmsd still stopped with SIGTERM (use -KILL like the validated installer)" || ok "start: factory mode is left with SIGKILL, as the validated installer does"
grep -q 'st app disp lcd' $ROOT/sdcard/7hack/start.sh && ko "start: the start path still switches the display (black-screen suspect)" || ok "start: no display switching in the start path"
for a in httpd ftpput find date setsid timeout; do echo "$APPLETS" | grep -qx "$a" && ok "applet for 0.7/0.8 features: $a" || ko "applet missing: $a"; done
grep -l 'soon.sh' $ROOT/sdcard/7hack/payload/scripts/*.cfg $ROOT/sdcard/7hack/payload/scripts/mod_gui.cfg.NX1 >/dev/null 2>&1 && ko "menu: placeholders left" || ok "menu: no placeholder entries"

# 10. 0.9: the "camera-dynamic" toolchain: our start code + the camera's own glibc 2.13 and EFL 1.7.99 (make DYNAMIC=1)
SYS=$ROOT/build/sysroot
if make -s -C $ROOT DYNAMIC=1 build/dyn/efl-probe >/dev/null 2>&1 && [ -x $ROOT/build/dyn/efl-probe ]; then
  V=$(arm-linux-gnueabi-readelf -V $ROOT/build/dyn/efl-probe | grep -o 'GLIBC_[0-9.]*' | sort -u | tr '\n' ' ')
  O=$(timeout 60 $SYS/lib/ld-2.13.so --library-path $SYS/lib:$SYS/usr/lib $ROOT/build/dyn/efl-probe 2>&1 | head -3 | tr '\n' '|')
  case "$O" in *"efl-probe"*"X11 display"*|*"efl-probe"*"elm_init returned"*) T1=ok;; *) T1=ko;; esac
  case "$V" in *GLIBC_2.1[4-9]*|*GLIBC_2.[2-9][0-9]*) T2=ko;; *) T2=ok;; esac
  [ "$T1" = ok ] && ok "toolchain: a program of ours linked against the camera's glibc 2.13 and EFL 1.7.99 starts and runs elm_init (qemu, camera loader)" || ko "toolchain: camera-dynamic probe ($O)"
  [ "$T2" = ok ] && ok "toolchain: it needs only glibc symbols the camera has ($V)" || ko "toolchain: needs newer glibc symbols ($V)"
else ko "toolchain: camera-dynamic build (make DYNAMIC=1 build/dyn/efl-probe)"; fi

echo "---- $pass passed, $failn failed"
rm -rf "$W"
[ "$failn" = 0 ]
