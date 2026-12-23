#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
version=$(cat "$D/VERSION" 2>/dev/null)
msg "7Hack ${version:-unknown version} for Samsung NX1 by Fabrizio Degni. GPLv3. Credits include ottokiksmaler (mod_gui, keyscan, popups), KinoSeed NX-KS2 (study base), nx-on-wake and nx-patch." 10
