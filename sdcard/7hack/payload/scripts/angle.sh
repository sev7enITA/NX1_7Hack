#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
# Shutter-angle calculator: shutter speed = 1 / (fps x 360 / angle)
monitor_sure_lcd || exit 1
F=$(busybox timeout -s KILL 45 popup_entry "Frame rate (fps)" OK Cancel 25 number) || exit 1
A=$(busybox timeout -s KILL 45 popup_entry "Shutter angle (degrees)" OK Cancel 180 number) || exit 1
case "$F" in ''|0*|*[!0-9]*|????*) msg "Use 1 to 240 fps" 3; exit 2;; esac
case "$A" in ''|0*|*[!0-9]*|????*) msg "Use 1 to 360 degrees" 3; exit 2;; esac
[ "$F" -le 240 ] && [ "$A" -le 360 ] || { msg "Invalid fps or shutter angle" 3; exit 2; }
msg "$F fps at ${A} degrees = shutter 1/$(( (F * 360 + A / 2) / A )) s. Set it in mode M (video)." 8
