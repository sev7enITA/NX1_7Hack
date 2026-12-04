#!/bin/sh
# 7Hack first-boot diagnostics: read-only probes, results written to the SD card.
H=/mnt/mmc/7hack
mkdir -p $H/logs
OUT=$H/logs/diag-$(date +%Y%m%d-%H%M%S).txt
sec() { echo; echo "===== $*"; }
{
  sec "entry path";      echo "${ENTRY:-info.tg/dfms}"
  sec "date / uptime";   date; cat /proc/uptime
  sec "version.info";    cat /etc/version.info
  sec "uname";           uname -a
  sec "cpuinfo";         grep -E "Processor|processor|model name|Features|CPU part|Hardware" /proc/cpuinfo
  sec "meminfo";         head -5 /proc/meminfo
  sec "mounts";          cat /proc/mounts
  sec "df";              df -h 2>&1
  sec "input devices";   ls -l /dev/event* /dev/input 2>&1; cat /proc/bus/input/devices 2>&1
  sec "sysv msg queues"; ipcs -q 2>&1 || cat /proc/sysvipc/msg
  sec "processes";       ps aux 2>/dev/null || ps
  sec "mod detection";   pgrep -fl "keyscan|nx-on-wake|NX-KS|mod_gui|nx-patch" 2>&1
                         ls -la /opt/usr/nx-on-wake /opt/usr/devel /opt/usr/devel/bin /opt/home/root 2>&1 | head -40
                         grep -n -i -E "mmc|sh |script|keyscan" /usr/sbin/bluetoothd 2>/dev/null | head; file /usr/sbin/bluetoothd 2>/dev/null; ls -l /usr/sbin/bluetooth* 2>&1
  sec "network";         /usr/sbin/ip addr 2>&1 | head -30
  sec "7h-ctl version";  $H/bin/7h-ctl version 2>&1; echo "exit=$?"
  sec "busybox";         $H/bin/busybox 2>&1 | head -1
  sec "st focus pos (read-only)"; $H/bin/7h-ctl focus pos 2>&1; echo "exit=$?"
  sec "7hack.log";       cat /tmp/7hack.log 2>&1
  sec "cpu cores";       cat /sys/devices/system/cpu/online /sys/devices/system/cpu/present 2>&1; grep -c -i "^processor" /proc/cpuinfo
  sec "rtc";             cat /sys/class/rtc/rtc0/date /sys/class/rtc/rtc0/time 2>&1; ls /sys/class/rtc 2>&1
  sec "nx-ks2 hook";     cat /usr/sbin/bluetoothd 2>&1
                         ls -la /opt/usr/nx-ks 2>&1 | head -60
                         cat /opt/usr/nx-ks/init.sh 2>&1 | head -80
                         ls -la /opt/usr/nx-ks/auto /opt/usr/nx-ks/scripts 2>&1 | head -40
  sec "st raw: cap iq af pos"; /usr/bin/st cap iq af pos 2>&1 | head -3 | od -c | head -8
  sec "7h-ctl focus pos (fixed parser)"; $H/bin/7h-ctl focus pos 2>&1
  sec "st raw: capdtm AFMODE"; /usr/bin/st cap capdtm getusr AFMODE 2>&1 | head -3
  sec "IPC test: LED blink via msg queue 0x8828"; $H/bin/7h-ctl st "app led blink 5" 2>&1; echo "exit=$?"
  # --- 0.3.0: boot model for the install hook (docs/08-install-mode.md section 7) ---
  sec "boot model: bootmode, uptime, printk clock"
                         cat /sys/power/bootmode 2>&1; cat /proc/uptime; dmesg 2>/dev/null | head -3; dmesg 2>/dev/null | grep -i -E "PM:|restor|resume|hibern|swsusp" | head -20
  sec "processes: start time (s since kernel start) / pid / name  (started after the image restore = recent)"
                         HZ=100; for d in /proc/[0-9]*; do read -r pid comm st ppid rest < $d/stat 2>/dev/null || continue
                           set -- $(cat $d/stat 2>/dev/null); echo "$(( ${22:-0} / HZ )) $pid $comm ppid=$ppid"; done | sort -n
  sec "systemd: active units of interest"
                         systemctl list-units --no-pager 2>&1 | grep -i -E "xscim|multi-user|graphical|bluetooth|nx-on-wake|7hack|hibernation|di-camera" | head -30
                         systemctl show multi-user.target -p ActiveEnterTimestampMonotonic -p ActiveState 2>&1
                         systemctl show xscim.service -p ExecMainStartTimestampMonotonic -p ActiveState 2>&1
                         systemctl show -p UserspaceTimestampMonotonic -p FinishTimestampMonotonic 2>&1
  sec "etc/systemd/system";  ls -la /etc/systemd/system 2>&1; ls -la /usr/local/bin 2>&1
  sec "bluetoothd running?"; for d in /proc/[0-9]*; do grep -l bluetoothd $d/cmdline 2>/dev/null; done | head -3
  # --- 0.4.1: installed 7Hack runtime state ---
  sec "7Hack installed: hook files";  ls -la /etc/udev/rules.d /usr/local/bin 2>&1; cat /etc/udev/rules.d/99-7hack.rules 2>&1 | tail -1
  sec "7Hack installed: payload";     cat /opt/usr/7hack/VERSION 2>&1; ls -la /opt/usr/7hack /opt/usr/7hack/scripts/auto 2>&1 | head -30
  sec "7Hack boot.log";               cat /opt/usr/7hack/log/boot.log 2>&1 | tail -20
  sec "7hack-wake.log";               cat /tmp/7hack-wake.log 2>&1 | tail -20
  sec "7Hack processes (cmdline)";    for d in /proc/[0-9]*; do c=$($H/bin/busybox tr '\0' ' ' < $d/cmdline 2>/dev/null); case "$c" in *7hack*|*keyscan*|*mod_gui*|*udevd*) echo "${d#/proc/} $c";; esac; done
  sec "keyscan pid file";             cat /tmp/7hack-keyscan.pid 2>&1
  sec "kernel: udev / mmcblk1 events"; dmesg 2>/dev/null | grep -i -E "udev|mmcblk1|7hack" | tail -15
  # --- 0.6.0: probes from the assessment (P0.1). All read-only; every st call has a timeout. ---
  T="$H/bin/busybox timeout 10"
  sec "watchdog (drime5_wdt)";      for f in timer boot_shutdown; do echo "$f=$(cat /sys/devices/platform/drime5_wdt/$f 2>&1)"; done
                                    ls /sys/devices/platform/drime5_wdt 2>&1 | head -20; dmesg 2>/dev/null | grep -i -E "wdt|watchdog" | tail -10
  sec "swap / zram";                cat /proc/swaps 2>&1; cat /sys/block/zram0/disksize 2>&1
  sec "bootloader log (cause of the last start)"
                                    rm -f /tmp/bootloader_log.txt; $T /usr/bin/st log bootloader 2>&1 | head -5; sleep 1
                                    cat /tmp/bootloader_log.txt 2>&1 | head -200
  sec "battery: st bat";            $T /usr/bin/st bat get_soc 2>&1 | head -5; $T /usr/bin/st bat get_voltage 2>&1 | head -5
  sec "battery: st micom bat";      $T /usr/bin/st micom bat 2>&1 | head -20
  sec "battery: vconf / sysfs";     cat /sys/devices/platform/micom-ctrl/body_bat_soc /var/run/memory/Battery/Capacity 2>&1
                                    vconftool get memory/sysman/body_battery_soc 2>&1 | head -3
                                    dmesg 2>/dev/null | grep "Battery event" | tail -3
  sec "rootfs: kernel view (df, in-memory superblock)"; df / 2>&1; df -i / 2>&1
  sec "rootfs: disk view (dumpe2fs -h, read-only)";     /sbin/dumpe2fs -h /dev/mmcblk0p10 2>&1 | grep -i -E "state|free blocks|free inodes|block count|inode count|mount count|last write|errors|first error|last error"
  sec "rootfs: ext4 errors this boot";                  dmesg 2>/dev/null | grep -c "EXT4-fs error"; dmesg 2>/dev/null | grep "EXT4-fs error" | tail -5
  sec "cpu governor";               cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>&1
  # --- 0.8.0: input devices and the key/gesture watcher (touch axes, events seen, gestures recognised) ---
  sec "input: axes of every device"; for i in /sys/class/input/input*; do echo "$(cat $i/name 2>/dev/null): abs=$(cat $i/capabilities/abs 2>/dev/null) key=$(cat $i/capabilities/key 2>/dev/null | cut -c1-60) $(ls $i/ 2>/dev/null | grep -E '^event' | tr '\n' ' ')"; done
  sec "7h-keys status";             cat /tmp/7h-keys.status 2>&1
  sec "7h-keys debug log (tail)";   tail -n 60 /tmp/7h-keys.log 2>&1
  sec "7Hack start logs on the SD"; ls $H/logs/start-*.txt 2>&1 | tail -5
} > $OUT 2>&1
sync; sync; sync
