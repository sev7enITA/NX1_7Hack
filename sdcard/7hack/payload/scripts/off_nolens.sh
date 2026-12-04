#!/bin/sh
. /opt/usr/7hack/scripts/env.sh; . $D/scripts/pref.sh
pref_off 0x3071
mod_off_record nolens.sh
is_auto || msg "Shutter without lens OFF" 2
