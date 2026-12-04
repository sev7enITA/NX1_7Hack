#!/bin/sh
. /opt/usr/7hack/scripts/env.sh; . $D/scripts/pref.sh
pref_off 0x306d
mod_off_record norec.sh
is_auto || msg "29:59 recording limit restored" 2
