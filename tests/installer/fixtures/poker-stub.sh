#!/bin/sh
# Test stand-in for upstream's poker (vendor/bin/poker), for the bitrate mod tests of tests/installer/run.sh.
# Same command line and output:  <pid> 0x<addr>            read 4 bytes   -> "0x<addr>:<8 hex>"
#                               <pid> 0x<addr>:<new>       write 4 bytes
#                               <pid> 0x<addr>:<new>:<old> write, only if the bytes are still <old>
# The "memory" is a list of "<address without 0x> <bytes>" lines in the file $POKER_MEM.
arg=${2#0x}; a=${arg%%:*}
cur=$(awk -v a="$a" '$1==a{print $2}' "$POKER_MEM")
case "$arg" in
  *:*)
    new=${arg#*:}; old=${new#*:}; new=${new%%:*}
    [ -z "$old" ] || [ "$cur" = "$old" ] || { echo "Buffers not the same: ERROR"; exit 1; }
    awk -v a="$a" -v n="$new" '$1==a{$2=n} {print}' "$POKER_MEM" > "$POKER_MEM.n" && mv "$POKER_MEM.n" "$POKER_MEM"
    exit 0 ;;
esac
printf '0x%08x:%s\n' $((0x$a)) "$cur"
