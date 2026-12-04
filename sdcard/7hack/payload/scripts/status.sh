#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
N=$(ls $D/scripts/auto/*.sh 2>/dev/null | wc -l)
FREE=$(df -m /opt/usr 2>/dev/null | awk 'NR==2{print $4}')
SDF=$(df -m $SD 2>/dev/null | awk 'NR==2{print $4}')
UP=$(cut -d' ' -f1 /proc/uptime | cut -d. -f1)
BAT=$(/usr/bin/st bat get_soc 2>/dev/null | tr -c '0-9.\n' ' ' | awk '{for(i=1;i<=NF;i++) if ($i+0>0 && $i+0<=100) {printf "%d", $i; exit}}')
RAMF=$(awk '/^MemFree:/{printf "%d", $2/1024; exit}' /proc/meminfo 2>/dev/null)
msg "7Hack $(cat $D/VERSION) - fw $(sed -n 1p /etc/version.info 2>/dev/null || echo ?) - $N mods on - battery ${BAT:-?}% - RAM free ${RAMF:-?} MB - camera free ${FREE:-?} MB - SD free ${SDF:-?} MB - up ${UP}s" 10
