#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
# focus_mem.sh set <name> | go <name> [speed]: remember a focus position (infinity, A, B) and return to it.
mkdir -p $D/state; F=$D/state/focus.$2
P=$(7h-ctl focus pos 2>/dev/null)
case "$1" in
  set) [ -n "$P" ] && [ "$P" != -1 ] || { msg "Focus position not readable (AF lens needed)" 4; exit 0; }
       echo "$P" > $F && sync && msg "Focus $2 = $P saved" 3 ;;
  go)  [ -f $F ] || { msg "Focus $2 not set yet" 4; exit 0; }
       T=$(cat $F); [ -n "$P" ] && [ "$P" != -1 ] || { msg "Focus position not readable" 4; exit 0; }
       7h-ctl focus move $((T - P)) ${3:-80} && msg "Focus -> $2 ($T)" 2 ;;
esac
