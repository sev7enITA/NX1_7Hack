#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
SD=${SEVENH_SD:-$SD}
root=$SD/7hack-logs
if ! mkdir -p "$root" || ! T=$(busybox mktemp -d "$root/$(date +%Y%m%d-%H%M%S)-XXXXXX"); then
  msg "Could not create the SD log export folder." 5
  exit 1
fi

report=$T/export-status.tsv
if ! printf 'status\tfile\n' > "$report"; then
  msg "Could not write export-status.tsv to the SD card." 5
  exit 1
fi

failures=0
first_failure=
record_failure() {
  failures=$((failures + 1))
  [ -n "$first_failure" ] || first_failure=$1
}
report_item() {
  printf '%s\t%s\n' "$1" "$2" >> "$report" || record_failure export-status.tsv
}
export_file() {
  source=$1
  name=${source##*/}
  [ -e "$source" ] || { report_item missing "$name"; return; }
  if cp -R "$source" "$T/.copying" 2>/dev/null && mv -f "$T/.copying" "$T/$name" 2>/dev/null; then
    report_item copied "$name"
  else
    rm -rf "$T/.copying"
    record_failure "$name"
    report_item failed "$name"
  fi
}

# Write each file individually to report errors and preserve the rest of the bundle.
logs=$SD/7hack/logs
for name in power-b4.tsv power-b4.tsv.1 touch-s3.log actions.log trace.log viewer.log \
  power-trace.tsv power-trace.tsv.1 panorama.tsv samsung-look.log started.txt ssh-access.txt telnet_ip.txt; do
  export_file "$logs/$name"
done
for source in "$logs"/start-*.txt "$logs"/power-*.txt; do
  [ -e "$source" ] && export_file "$source"
done
export_file "$root/selftest.txt"
for name in 7hack-wake.log 7h-keys.status 7h-keys.log 7h-menu.touch 7h-viewer.touch \
  7h-menu.location 7h-power.phase 7h-power.log 7h-menu.log 7h-popup.log 7h-hud.log \
  7h-motion.log 7h-precap.log 7h-focustrap.log 7h-autolut.log; do
  export_file "/tmp/$name"
done

# Include runtime log directories. Keep earlier SD and volatile exports on name clashes.
for source in "$D"/log/* "$D"/log/.[!.]* "$D"/log/..?*; do
  [ -e "$source" ] && [ ! -e "$T/${source##*/}" ] && export_file "$source"
done
if dmesg > "$T/.copying" 2>/dev/null; then
  if mv -f "$T/.copying" "$T/dmesg.txt" 2>/dev/null; then
    report_item copied dmesg.txt
  else
    rm -f "$T/.copying"
    record_failure dmesg.txt
    report_item failed dmesg.txt
  fi
else
  rm -f "$T/.copying"
  report_item unavailable dmesg.txt
fi

if {
    printf 'Input devices and 7Hack process snapshot\n'
    cat /proc/bus/input/devices 2>/dev/null
    for p in $(pidof 7h-keys 7h-hud 7h-menu 7h-viewer 7h-touch-session 7h-cliprate 7h-button onscreen_key mod_gui telnetd dropbear 2>/dev/null); do
      printf '%s: %s | %s\n' "$p" "$(tr '\0' ' ' < "/proc/$p/cmdline" 2>/dev/null)" "$(grep name=systemd "/proc/$p/cgroup" 2>/dev/null)"
    done
  } > "$T/.copying" 2>/dev/null && [ -s "$T/.copying" ] && mv -f "$T/.copying" "$T/processes.txt" 2>/dev/null; then
  report_item copied processes.txt
else
  rm -f "$T/.copying"
  record_failure processes.txt
  report_item failed processes.txt
fi

if ! sync; then
  record_failure sync
  report_item failed sync
fi
if [ "$failures" -ne 0 ]; then
  msg "Log export incomplete: $first_failure ($failures failed). See export-status.tsv." 7
  exit 1
fi
msg "Process report and available logs: ${T#$SD/}" 4
exit 0
