#!/bin/sh
. /opt/usr/7hack/scripts/env.sh; . $D/scripts/pref.sh
# Mod (ON by default): shutter release without a lens / adapted manual lenses - APPPREF_B_ENABLE_NO_LENS_RELEASE 0x3071
pref_on 0x3071 1
is_auto || msg "Shutter without lens ON" 2
