#!/bin/sh
N=$(popup_entry "Shots" OK Cancel 10 number) || exit 0
STEP=$(popup_entry "Focus step" OK Cancel 20 number) || exit 0
7h-ctl bracket-focus "$N" "$STEP" && popup_timeout "Focus bracket done: $N shots" 3
