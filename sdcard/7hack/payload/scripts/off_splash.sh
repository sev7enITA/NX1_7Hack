#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
# The user switched the start-up splash off (menu: Mods > Splash): remember it, start.sh must not switch
# this default mod on again.
mod_off_record splash.sh
is_auto || msg "Start-up banner OFF" 2
