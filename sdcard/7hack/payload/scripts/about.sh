#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
version=$(cat "$D/VERSION" 2>/dev/null)
msg "7Hack ${version:-unknown version}: independent SD-boot extension for Samsung NX1 (official fw 1.41) by Fabrizio Degni. GPLv3. Credits: ottokiksmaler, KinoSeed NX-KS2 (study base), nx-on-wake, nx-patch." 10
