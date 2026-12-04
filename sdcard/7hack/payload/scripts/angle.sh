#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
# Shutter-angle calculator: shutter speed = 1 / (fps x 360 / angle)
F=$(popup_entry "Frame rate (fps)" OK Cancel 25 number) || exit 0
A=$(popup_entry "Shutter angle (degrees)" OK Cancel 180 number) || exit 0
[ "$A" -gt 0 ] 2>/dev/null && [ "$F" -gt 0 ] 2>/dev/null || exit 0
msg "$F fps at ${A} degrees = shutter 1/$(( (F * 360 + A / 2) / A )) s. Set it in mode M (video)." 8
