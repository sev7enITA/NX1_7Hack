#!/bin/sh
# 7Hack installer for the Samsung NX1.
# Default scenario: a STOCK camera (official fw 1.41, never hacked).
# Existing mods (NX-KS2, nx-on-wake, ...) are detected and reported as a special case.
#
#   MODE=backup          read-only: pre-flight checks + full body backup to the SD card
#   MODE=install-dryrun  backup (if not done yet) + print every install action; writes only to the SD card
#   MODE=install         backup (if not done yet) + confirm + install 7Hack   (installer/install-7hack.sh)
#   MODE=uninstall       confirm + remove 7Hack's files and hook
#
# Nothing in MODE=backup / install-dryrun writes to the camera's internal memory. They only read block
# devices and files, and write to the SD card. See docs/08-install-mode.md for what install writes.
#
# Test hooks (used by tests/installer, never set on the camera):
#   SD=/mnt/mmc  DEV=/dev  SYSROOT=  BB=<busybox>  NO_OSD=1  NOW=<timestamp>
set -u
SD=${SD:-/mnt/mmc}
H=$SD/7hack                    # on the SD card: one-shot trigger + output only
RUN=${RUN:-$H}                 # our own tools; boot.sh copies them to RAM (/tmp/7hack-run)
DEV=${DEV:-/dev}
SYSROOT=${SYSROOT:-}
BB=${BB:-$RUN/bin/busybox}
MODE=${MODE:-backup}
NOW=${NOW:-$(date +%Y%m%d-%H%M%S)}
VERSION=$(cat $RUN/VERSION 2>/dev/null || echo dev)
TMP=${TMP7:-/tmp}
# Use the bundled busybox applets for every standard tool (camera rootfs lacks some, e.g. awk/du -x).
BBDIR=$TMP/7hack-bb
mkdir -p $BBDIR && $BB --install -s $BBDIR 2>/dev/null
PATH=$BBDIR:$PATH; export PATH
# Field finding (0.2.4): at ~39 s uptime the camera sends TERM, then ~5 s later KILL, to processes that
# use the SD card (it releases/remounts the card; upstream saw the same with keyscan). So: run from RAM,
# keep no cwd/files on the SD until the boot has settled.
cd /

# ---------- user feedback ----------
# No second `dfmsd -t` (0.2.2): OSD text via the running factory dfmsd if it answers, LED blink via the
# verified st IPC, EFL popup at the end.
OSD_LINE=1
export DISPLAY=:0 ELM_PROFILE=mobile EVAS_FONT_DPI=72 XDG_CACHE_HOME=/tmp/.cache
osd_start() { :; }
led() { [ -n "${NO_OSD:-}" ] && return 0; $RUN/bin/7h-ctl st "app led blink ${1:-2}" >/dev/null 2>&1; }
popup() { [ -n "${NO_OSD:-}" ] && return 0; timeout 60 $RUN/bin/popup_timeout "$1" "${2:-30}" >/dev/null 2>&1; }

UPT() { cut -d' ' -f1 $SYSROOT/proc/uptime 2>/dev/null || echo ?; }
# Phase A (RAM only): these point to /tmp. Phase B (after settle): to the SD output folder.
RAMLOG=$TMP/7hack-install-$$.log;  RAMREP=$TMP/7hack-report-$$.txt;  RAMSIG=$TMP/7hack-signals-$$.txt
DONEF=$TMP/7hack-done-$$; HBF=$TMP/7hack-heartbeat-$$.txt
: > "$RAMLOG"; : > "$RAMREP"
LOG=""; REPORT=$RAMREP; SIGF=$RAMSIG; OUT=""
log() {   # timestamped; RAM mirror always, SD copy (synced) once the output folder exists
  l="[$(UPT)] $*"; echo "$l" >> "$RAMLOG"
  [ -n "$LOG" ] && { echo "$l" >> "$LOG"; sync; }
  return 0
}
osd() {   # osd "text"  -> next OSD line + log
  log "[osd] $*"
  [ -n "${NO_OSD:-}" ] && return 0
  [ $OSD_LINE -gt 8 ] && OSD_LINE=3
  timeout 3 dfmstool -s "osd string $OSD_LINE $*" >/dev/null 2>&1
  OSD_LINE=$((OSD_LINE + 1))
}
# Keep the camera awake while we work, WITHOUT changing the saved power-save setting.
# Field finding (0.2.6/0.2.7): with Power Save = 1 min the camera switched itself off mid-backup.
# `st app nx menu powersave off` suspends the power-save operation at runtime; we log the saved
# preference before/after (read-only prefman get) to prove it is not modified.
ps_pref() {  # prints "NAME=value ..." for the power-save related preferences (read-only)
  command -v prefman >/dev/null 2>&1 || { echo "prefman-unavailable"; return; }
  timeout 20 prefman info 0 2>/dev/null | grep -i -E 'POWER|AUTO_OFF|SLEEP' | while read -r off size name rest; do
    v=$(timeout 5 prefman get 0 "$off" l 2>/dev/null | grep value | cut -d' ' -f4)
    printf '%s=%s ' "$name" "$v"
  done
}
# Field finding (0.2.8): with `st app nx menu powersave off` the camera did not power off, but the SD only
# became writable at 118 s (76 s without it) and the system stalled at ~160 s (screen frozen, dd stopped).
# So it is a switch in 0.2.9: $H/KEEPAWAKE = none (default) | st.
KEEPAWAKE=$(cat $RUN/KEEPAWAKE 2>/dev/null || echo none)
awake_on()  { [ -n "${NO_OSD:-}" ] && return 0; [ "$KEEPAWAKE" = st ] || return 0; timeout 5 $RUN/bin/7h-ctl st "app nx menu powersave off" >/dev/null 2>&1; }
awake_off() { [ -n "${NO_OSD:-}" ] && return 0; [ "$KEEPAWAKE" = st ] || return 0; timeout 5 $RUN/bin/7h-ctl st "app nx menu powersave on" >/dev/null 2>&1; }

osd_end() {  # leave factory mode (restores touch), then show the final message as a popup
  awake_off
  PS_AFTER=$(ps_pref); log "power-save prefs after:  $PS_AFTER"
  [ -n "${PS_BEFORE:-}" ] && [ "$PS_AFTER" != "$PS_BEFORE" ] && log "WARNING: power-save preference changed!"
  touch "$DONEF"
  if [ -n "$OUT" ]; then
    dmesg > "$OUT/dmesg.txt" 2>/dev/null; cp "$RAMLOG" "$OUT/install-ram.log" 2>/dev/null
    cp "$HBF" "$OUT/heartbeat.txt" 2>/dev/null; cp $TMP/7hack-installer.out "$OUT/" 2>/dev/null; sync
  fi
  [ -n "${NO_OSD:-}" ] && return 0
  sleep 5; killall -KILL dfmsd 2>/dev/null; sleep 2
  popup "$1" 60
}
fail() {  # fail "reason": abort cleanly, nothing was changed on the camera
  log "ABORT: $*"; echo "result=ABORTED reason=$*" >> "$REPORT"; [ -n "$OUT" ] && touch "$OUT/.done"
  osd "STOPPED: $*"; osd "Camera NOT modified. Power off."
  disarm; sync; osd_end "7Hack backup STOPPED: $*. Last step: $(tail -n 2 $RAMLOG | head -n 1 | cut -c1-60). Camera not modified."; exit 1
}
disarm() {  # one-shot: next power-on is a normal boot
  [ -f "$SD/info.tg" ] && mv "$SD/info.tg" "$SD/info.tg.done" 2>/dev/null
  sync
}
sha() { $BB sha256sum "$1" | cut -d' ' -f1; }
# 0.2.12: crash guard. Field run 0.2.11: `prefman` on section 1 resets the camera instantly; with resume,
# every cold boot went straight back to that step -> endless reboot loop (every ~27 s, until USB was plugged).
# Every step now leaves .try-<step> before it starts and .ok-<step> when done. A .try without .ok on resume
# means that step took the camera down last time: it is skipped and reported, never retried.
step_skip() {  # step_skip <name> -> 0 if the step must be skipped (already done, or crashed before)
  [ -f "$OUT/.ok-$1" ] && return 0
  if [ -f "$OUT/.try-$1" ]; then
    log "step $1 SKIPPED: the camera went down during it last time"
    echo "crashed_step=$1" >> "$REPORT"; touch "$OUT/.ok-$1" "$OUT/.crashed-$1"; sync; return 0
  fi
  touch "$OUT/.try-$1"; sync; return 1
}
step_ok() { touch "$OUT/.ok-$1"; sync; }
# 0.2.11: throttled reads. 1 MiB at a time with a short pause, and a sync every 4 MiB, so the camera app
# is never starved of memory/I/O (heartbeat 0.2.9: di-camera-app stuck in D state, MemFree ~10 MB).
THROTTLE=${THROTTLE:-0.15}
rd_chunks() {  # rd_chunks <dev> [img]: copy to img, or to stdout when no img is given
  # number of 1 MiB chunks: block device -> size from /proc/partitions (KiB); regular file -> its size
  if [ -b "$1" ]; then kb=$(awk -v n="$(basename "$1")" '$4==n{print $3}' $SYSROOT/proc/partitions)
  else kb=$(( $($BB stat -c %s "$1") / 1024 + 1 )); fi
  [ -n "$kb" ] || return 1
  nch=$(( (kb + 1023) / 1024 )); k=0
  while [ $k -lt $nch ]; do
    if [ -n "${2:-}" ]; then timeout 30 $BB dd if="$1" of="$2" bs=1048576 count=1 skip=$k seek=$k conv=notrunc 2>$TMP/7hack-dd.err || return 1
    else timeout 30 $BB dd if="$1" bs=1048576 count=1 skip=$k 2>$TMP/7hack-dd.err || return 1; fi
    grep -q '^0+0 records in' $TMP/7hack-dd.err && return 0
    k=$((k + 1)); [ $((k % 4)) = 0 ] && sync; sleep $THROTTLE
  done
  return 0
}

# ---------- signals ----------
# Read-only mode: TERM/HUP are recorded with a process snapshot and ignored (a real power-off sends
# SIGKILL anyway). INT/QUIT abort.
on_sig() {
  log "SIGNAL $1 received - ignored (read-only backup continues)"
  echo "signal_$1=$(UPT)" >> "$REPORT"
  { echo "== ps at SIG$1 $(UPT)"; ps -o pid,ppid,pgid,sid,args 2>/dev/null || ps; } >> "$SIGF"
  return 0
}
trap 'on_sig TERM' TERM
trap 'on_sig HUP' HUP
for sig in INT QUIT; do
  trap "log 'KILLED by signal $sig'; echo result=KILLED signal=$sig >> \"\$REPORT\"; touch \"\$DONEF\"; sync; exit 143" $sig
done

# ---------- phase A: RAM only ----------
log "7Hack $VERSION installer mode=$MODE pid=$$ ppid=$PPID run=$RUN"
# Field finding (0.2.0-0.2.5): with the USB cable connected the camera switches to USB mass storage
# ~39 s after power-on; deviced force-unmounts the SD and TERM/KILLs every process using it
# (deviced fs.c: "kill app with SIGTERM/SIGKILL"). The backup must run with the cable unplugged.
USB_ONLINE=$SYSROOT/sys/devices/platform/jack/usb_online
# Field finding (0.2.9): usb_online is 0 (unplugged), 1 or 2 (both = cable connected; 2 seen at boot
# with the Mac attached, followed by mass storage). Anything but 0 counts as connected.
usb_on() { u=$(cat $USB_ONLINE 2>/dev/null); [ -n "$u" ] && [ "$u" != 0 ]; }
if usb_on; then
  log "USB cable connected - refusing to run (trigger kept for the next power-on)"
  osd "USB cable connected: unplug it, then power off and on."
  led 10
  touch "$DONEF"
  [ -z "${NO_OSD:-}" ] && { sleep 3; killall -KILL dfmsd 2>/dev/null; sleep 2; popup "7Hack: please UNPLUG the USB cable, then switch the camera off and on again. Nothing was changed." 60; }
  exit 3
fi
HB_TO_SD=1; mkdir -p $H/logs 2>/dev/null
echo "7Hack $VERSION run $NOW started at $(UPT) usb=$(cat $USB_ONLINE 2>/dev/null) keepawake=$KEEPAWAKE" >> $H/logs/runs.txt 2>/dev/null; sync
awake_on
PS_BEFORE=$(ps_pref); log "keep-awake=$KEEPAWAKE; power-save prefs before: $PS_BEFORE"
log "cgroup before: $(grep name=systemd /proc/$$/cgroup 2>/dev/null)"
# 0.6 (assessment 4.1): lowest best-effort I/O priority and lowest CPU priority for all our work, so the
# camera app is never starved (children inherit both). Best-effort 7 rather than idle: idle could stall us.
{ command -v ionice >/dev/null 2>&1 && ionice -c 2 -n 7 -p $$; $BB renice -n 19 -p $$; } >/dev/null 2>&1
log "priority: $(cat /proc/$$/stat 2>/dev/null | cut -d' ' -f19) nice, ionice $(ionice -p $$ 2>/dev/null)"
CG=$SYSROOT/sys/fs/cgroup/systemd/tasks          # leave di-camera-app.service's cgroup (runtime only)
[ -w "$CG" ] && echo $$ > "$CG" 2>/dev/null
log "cgroup after:  $(grep name=systemd /proc/$$/cgroup 2>/dev/null)"
# Heartbeat (ignores TERM/HUP). 0.2.9: also written straight to the SD (USB is unplugged here, so the
# card is not taken away), so a stall or freeze leaves a trace: SD mount, memory, load, and the state
# (R/S/D) + kernel wait channel of every process that is not sleeping normally.
HBSD=$H/logs/heartbeat-$NOW.txt
( trap '' TERM HUP; cd /
  n=0
  while [ ! -f "$DONEF" ]; do
    l="$(UPT) sd=$(grep -c ' /opt/storage/sdcard ' $SYSROOT/proc/mounts 2>/dev/null) usb=$(cat $USB_ONLINE 2>/dev/null) mem=$(awk '/MemFree/{print $2}' $SYSROOT/proc/meminfo 2>/dev/null) swap=$(awk 'NR>1{u+=$4} END{print u+0}' $SYSROOT/proc/swaps 2>/dev/null) wdt=$(cat $SYSROOT/sys/devices/platform/drime5_wdt/timer 2>/dev/null) load=$(cut -d' ' -f1-3 $SYSROOT/proc/loadavg 2>/dev/null) dfmsd=$(pidof dfmsd >/dev/null 2>&1 && echo up || echo -) app=$(pidof di-camera-app >/dev/null 2>&1 && echo up || echo -)"
    if [ $((n % 5)) = 0 ]; then   # every ~5 s: processes in R or D state, with wait channel
      for st in $SYSROOT/proc/[0-9]*/stat; do
        read -r pid comm state rest < "$st" 2>/dev/null || continue
        case "$state" in R|D) l="$l | $pid$comm$state:$(cat ${st%stat}wchan 2>/dev/null)";; esac
      done
    fi
    echo "$l" >> "$HBF"
    [ -n "${HB_TO_SD:-}" ] && { echo "$l" >> "$HBSD"
      # 0.2.11: last kernel messages, so a sudden power-off leaves its cause (watchdog, thermal, OOM...)
      [ $((n % 5)) = 0 ] && dmesg 2>/dev/null | tail -n 15 > "$H/logs/dmesg-last-$NOW.txt"
      sync; } 2>/dev/null
    n=$((n + 1)); sleep 1
  done ) &
# 0.2.10: 45 s (was 75). The 75 s wait only protected against the USB mass-storage switch at ~39 s, which
# the USB guard now rules out; a shorter wait keeps the backup inside the 1-minute auto power-off window.
SETTLE=${SETTLE_UPTIME:-45}
osd "7Hack $VERSION - waiting for the camera to finish starting..."; led 5
while [ "$(UPT | cut -d. -f1)" -lt "$SETTLE" ] 2>/dev/null; do sleep 1; done
# also require the SD card to be mounted and writable
# (the SD's real mount point is /opt/storage/sdcard; /mnt/mmc is a symlink to it)
i=0; until { [ -n "$SYSROOT" ] || grep -q ' /opt/storage/sdcard ' /proc/mounts; } && [ -w "$SD" ] || [ $i -ge 60 ]; do sleep 1; i=$((i+1)); done
log "boot settled (uptime >= $SETTLE s; waited ${i}s more for the SD; mounted=$(grep -c ' /opt/storage/sdcard ' $SYSROOT/proc/mounts 2>/dev/null))"

# ---------- phase B: output folder on the SD card ----------
CID=$(cat $SYSROOT/sys/block/mmcblk0/device/cid 2>/dev/null || echo unknown)
BODY=$(echo "$CID" | $BB sha256sum | cut -c1-8)          # anonymous body id, stable per eMMC
OUT=$SD/7hack-backup/NX1-$BODY-$NOW
# 0.2.11: resume. Field runs 0.2.7-0.2.10: the camera switches itself off ~40-47 s after heavy I/O starts,
# whatever the uptime. Each cold boot now continues the unfinished backup of this body instead of
# starting again: every finished step leaves a .ok-* marker in the folder.
RESUMED=""; PREV_OK=""
if [ "$MODE" != backup ]; then   # install modes: a complete backup of this body is enough
  for d in $(ls -d $SD/7hack-backup/NX1-$BODY-* 2>/dev/null | sort -r); do
    [ -f "$d/.done" ] && grep -qx 'result=OK' "$d/REPORT.txt" 2>/dev/null && { PREV_OK=$d; break; }
  done
fi
[ -n "$PREV_OK" ] && { OUT=$PREV_OK; RESUMED=1; }
[ -n "$PREV_OK" ] || for d in $(ls -d $SD/7hack-backup/NX1-$BODY-* 2>/dev/null | sort -r); do
  [ -f "$d/.resumable" ] && [ ! -f "$d/.done" ] && { OUT=$d; RESUMED=1; break; }
done
mkdir -p "$OUT/partitions" "$OUT/files" "$OUT/prefman" || {
  usb_on && M="USB cable was connected" || M="SD card not writable"
  osd_end "7Hack: cannot write to the SD card ($M). Unplug USB, power off and on. Nothing was changed."; exit 1; }
touch "$OUT/.resumable"
LOG=$OUT/install.log; REPORT=$OUT/REPORT.txt; SIGF=$OUT/signals.txt
if [ -n "$RESUMED" ]; then
  echo "attempt=$NOW resumed" >> "$REPORT"; echo "run=$NOW" >> "$REPORT"; { echo "----- resumed by run $NOW -----"; cat "$RAMLOG"; } >> "$LOG"
  cat "$RAMSIG" >> "$SIGF" 2>/dev/null
else
  cat "$RAMLOG" > "$LOG"; cat "$RAMREP" > "$REPORT"; cat "$RAMSIG" > "$SIGF" 2>/dev/null
  echo "attempt=$NOW" >> "$REPORT"; echo "run=$NOW" >> "$REPORT"
fi
log "output folder: ${OUT#$SD/} $( [ -n "$RESUMED" ] && echo '(resumed)')"
MAX_ATTEMPTS=${MAX_ATTEMPTS:-6}
NA=$(grep -c '^run=' "$REPORT" 2>/dev/null)   # run= lines: attempts made by 0.2.12+
if [ "${NA:-0}" -gt "$MAX_ATTEMPTS" ]; then
  log "too many attempts ($NA): giving up, trigger disarmed"; echo "result=GAVE_UP attempts=$NA" >> "$REPORT"
  touch "$OUT/.done"; disarm
  osd_end "7Hack: backup stopped after $NA attempts. Saved parts are on the SD (${OUT#$SD/}). Camera not modified."; exit 4
fi
sync
osd "7Hack $VERSION installer - mode: $MODE"

# ---------- 1. pre-flight ----------
MODEL=$(sed -n 2p $SYSROOT/etc/version.info 2>/dev/null)
FW=$(sed -n 1p $SYSROOT/etc/version.info 2>/dev/null)
[ -n "$RESUMED" ] || echo "model=$MODEL firmware=$FW body=$BODY" >> "$REPORT"
[ "$MODEL" = "NX1" ] || fail "model '$MODEL' is not NX1"
grep -qx "$FW" "$H/supported_fw.txt" || fail "firmware $FW not supported"
osd "Camera: NX1, firmware $FW - OK"

# battery: soft check (sysfs layout differs between kernels; never blocks a read-only backup)
# 0.6: the NX1 has no power_supply class; ask the camera (st bat get_soc), then fall back to sysfs.
BAT=""
if [ -z "$SYSROOT" ] && [ -x /usr/bin/st ]; then
  BAT=$($BB timeout 10 /usr/bin/st bat get_soc 2>/dev/null | $BB tr -c '0-9.\n' ' ' | $BB awk '{for(i=1;i<=NF;i++) if ($i+0>0 && $i+0<=100) {printf "%d", $i; exit}}')
  log "st bat get_soc -> '${BAT:-?}'"
fi
[ -n "$BAT" ] || for c in $SYSROOT/sys/class/power_supply/*/capacity; do [ -r "$c" ] && BAT=$(cat "$c") && break; done
[ -n "$RESUMED" ] || echo "battery=${BAT:-unknown}" >> "$REPORT"
log "power_supply: $(ls $SYSROOT/sys/class/power_supply 2>&1 | tr '\n' ' ')"
if [ -n "$BAT" ] && [ "$BAT" -lt 30 ] 2>/dev/null; then fail "battery ${BAT}% (need 30%+)"; fi

# ---------- 2. what is on this body? (stock is the expected answer) ----------
STATE=stock
MODS=""
BTD=$SYSROOT/usr/sbin/bluetoothd
if [ -e "$BTD.orig" ]; then STATE=modified; MODS="$MODS bluetoothd-hook"; fi
if [ -f "$BTD" ] && [ "$($BB stat -c %s "$BTD")" -lt 4096 ]; then STATE=modified; MODS="$MODS bluetoothd-wrapper"; fi
for d in /opt/usr/nx-ks:NX-KS2 /opt/home/scripts:NX-KS1 /opt/usr/nx-on-wake:nx-on-wake /opt/usr/devel:devel-scripts /opt/usr/scripts:nx-patch; do
  p=${d%%:*}; n=${d##*:}
  [ -d "$SYSROOT$p" ] && { STATE=modified; MODS="$MODS $n"; }
done
[ -n "$RESUMED" ] || { echo "state=$STATE" >> "$REPORT"; echo "mods_found=${MODS:- none}" >> "$REPORT"; }
if [ "$STATE" = stock ]; then osd "Firmware state: stock (no mods found)"
else osd "Existing mods found:$MODS (kept, backed up)"; fi

if [ -n "$PREV_OK" ]; then
  log "complete backup already on the SD: ${PREV_OK#$SD/} - going straight to $MODE"
  . $RUN/installer/install-7hack.sh; exit $?
fi
[ "$MODE" = uninstall ] && osd "No complete backup yet: taking one before uninstalling"

# ---------- 3. space on the SD card ----------
NEED_KB=0
PARTS=""
# Partitions NOT restored by a firmware update (from the camera's own /etc/parttab):
# image 'none' or not shipped in the firmware -> unique to this body. Plus eMMC boot areas (research).
while read -r vol dev size image order comp fs rest; do
  case "$vol" in ''|\#*) continue;; esac
  case "$vol" in adj|pref|pref_default|pref_recovery|rtos_data) PARTS="$PARTS $vol:$dev";; esac
done < $SYSROOT/etc/parttab
BOOTAREAS="boot0:/dev/mmcblk0boot0 boot1:/dev/mmcblk0boot1"   # research copy, saved last
for e in $PARTS $BOOTAREAS; do
  dev=${e#*:}; b=$(basename "$dev")
  kb=$(awk -v n="$b" '$4==n{print $3}' $SYSROOT/proc/partitions)
  [ -n "$kb" ] && NEED_KB=$((NEED_KB + kb))
done
OPT_KB=$(du -skx $SYSROOT/opt 2>/dev/null | cut -f1)
NEED_KB=$((NEED_KB + ${OPT_KB:-0} + 20480))
FREE_KB=$($BB df -k "$SD" | awk 'NR==2{print $4}')
[ -n "$RESUMED" ] || echo "sd_free_kb=$FREE_KB needed_kb=$NEED_KB" >> "$REPORT"
[ "${FREE_KB:-0}" -gt "$NEED_KB" ] || fail "SD card: need $((NEED_KB/1024)) MB free"
osd "SD space OK ($((NEED_KB/1024)) MB needed)"

# ---------- 4. backup: unique partitions (raw, read-only) ----------
osd "Backing up calibration + settings..."
[ -n "$RESUMED" ] || echo "[partitions]" >> "$REPORT"
NP=$(echo $PARTS $BOOTAREAS | wc -w); I=0
save_part() {  # save_part vol:/dev/x <required|optional>
  e=$1; I=$((I + 1)); osd "  saving ${e%%:*} ($I/$NP)..."; led 2
  vol=${e%%:*}; dev=$DEV/$(basename "${e#*:}")
  if [ ! -b "$dev" ] && [ ! -f "$dev" ]; then echo "$vol $dev MISSING" >> "$REPORT"; return 0; fi
  img=$OUT/partitions/$vol.img
  [ -f "$OUT/.ok-part-$vol" ] && [ ! -f "$OUT/.crashed-part-$vol" ] && { log "$vol already saved (resume)"; return 0; }
  step_skip "part-$vol" && return 0
  rm -f "$img"
  rd_chunks "$dev" "$img" || { log "retry $vol"; rm -f "$img"; rd_chunks "$dev" "$img"; } || {
    [ "$2" = optional ] && { log "skipped $vol (read error/timeout)"; echo "$vol $dev SKIPPED" >> "$REPORT"; rm -f "$img"; return 0; }
    fail "read error on $vol"; }
  sync; log "read $vol done"
  # verify: read the device a second time and compare hashes
  h1=$(sha "$img"); h2=$(rd_chunks "$dev" | $BB sha256sum | cut -d' ' -f1)
  [ "$h1" = "$h2" ] || { [ "$2" = optional ] && { log "skipped $vol (verify)"; echo "$vol $dev UNVERIFIED" >> "$REPORT"; return 0; }; fail "verify mismatch on $vol"; }
  log "verified $vol $h1"
  echo "$h1  partitions/$vol.img" >> "$OUT/SHA256SUMS"
  echo "$vol $dev $($BB stat -c %s "$img") bytes OK" >> "$REPORT"
  step_ok "part-$vol"
}
for e in $PARTS; do save_part "$e" required; done
osd "Calibration + settings partitions saved and verified"
[ "${STOP_AFTER:-}" = partitions ] && { log "test hook: stop after partitions"; touch "$DONEF"; exit 9; }

# ---------- 5. backup: settings files + prefman ----------
# /opt holds the user's settings. /opt/usr (user partition) and /opt/storage (the SD card itself!)
# are separate mounts and must never be included. busybox tar has no --exclude, so list entries explicitly.
if [ -f "$OUT/.ok-files" ] && [ ! -f "$OUT/.crashed-files" ]; then log "files already saved (resume)"
elif step_skip files; then :; else
osd "  saving settings files..."
OPT_LIST=$(cd $SYSROOT/opt && for e in * .[!.]*; do
  [ -e "$e" ] || continue
  case "$e" in (usr|storage) continue;; esac
  echo "opt/$e"
done)
[ -n "$OPT_LIST" ] && { tar -C $SYSROOT/ -czf "$OUT/files/opt.tar.gz" $OPT_LIST 2>>"$LOG" || log "warn: opt tar"; }
[ -e "$BTD" ] && $BB cp -a "$BTD" "$OUT/files/bluetoothd"
[ -e "$BTD.orig" ] && $BB cp -a "$BTD.orig" "$OUT/files/bluetoothd.orig"
for d in /opt/usr/nx-ks /opt/home/scripts /opt/usr/nx-on-wake /opt/usr/devel /opt/usr/scripts; do
  [ -d "$SYSROOT$d" ] && $BB tar -C $SYSROOT/ -czf "$OUT/files/$(echo ${d#/} | tr / _).tar.gz" "${d#/}" 2>>"$LOG"
done
cp $SYSROOT/etc/version.info $SYSROOT/etc/parttab "$OUT/files/" 2>/dev/null
sync; log "files saved"; step_ok files
fi
# prefman: read-only info/dump of each preference section, with progress and a per-call timeout
# (0.2.6 field run: no progress shown here, the camera looked frozen and was switched off).
if command -v prefman >/dev/null 2>&1; then
  # 0.2.12: section 0 (application settings) only. `prefman info/dump 1` resets the NX1 (field run 0.2.11);
  # sections 1-11 are views of the pref/pref_default partitions, which are already saved raw above.
  for id in ${PREFMAN_IDS:-0}; do
    step_skip "pm-$id" && continue
    osd "  settings section $id..."; led 2
    timeout 20 prefman info "$id" > "$OUT/prefman/info_$id.txt" 2>/dev/null || log "prefman info $id: rc=$?"
    timeout 20 prefman dump "$id" > "$OUT/prefman/dump_$id.txt" 2>/dev/null || log "prefman dump $id: rc=$?"
    step_ok "pm-$id"
  done
  log "prefman done"
fi
grep -v -E '  (files|prefman)/' "$OUT/SHA256SUMS" > "$OUT/SHA256SUMS.tmp" 2>/dev/null; mv "$OUT/SHA256SUMS.tmp" "$OUT/SHA256SUMS"
(cd "$OUT" && for f in files/* prefman/*; do [ -f "$f" ] && echo "$($BB sha256sum "$f" | cut -d' ' -f1)  $f"; done) >> "$OUT/SHA256SUMS"
osd "Settings saved (opt, prefman$( [ -n "$MODS" ] && echo ", mods"))"
# eMMC boot areas: identical to the firmware's bootloader.bin / devicem4.bin on every body checked so far,
# kept for research only. Optional: a read problem here never fails the backup.
for e in $BOOTAREAS; do save_part "$e" optional; done

# ---------- 6. done ----------
if ls "$OUT"/.crashed-* >/dev/null 2>&1; then echo "result=OK_WITH_SKIPPED_STEPS" >> "$REPORT"
else echo "result=OK" >> "$REPORT"; fi
echo "backup_dir=${OUT#$SD/}" >> "$REPORT"
if [ "$MODE" != backup ]; then
  touch "$OUT/.done"; sync
  if grep -qx 'result=OK' "$REPORT"; then log "backup complete - continuing with $MODE"; . $RUN/installer/install-7hack.sh; exit $?; fi
  log "backup has skipped steps: $MODE refused"; echo "install_result=REFUSED reason=backup-incomplete" >> "$REPORT"
  disarm; osd_end "7Hack: backup incomplete (a step was skipped). $MODE not started. Camera not modified."; exit 6
fi
disarm
osd "DONE. Backup: ${OUT#$SD/}"
osd "Camera NOT modified. Power off now."
touch "$OUT/.done"; sync; sync
osd_end "7Hack backup DONE - ${OUT#$SD/7hack-backup/}. Camera not modified. You can power off."
exit 0
