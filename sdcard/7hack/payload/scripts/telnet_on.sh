#!/bin/sh
. /opt/usr/7hack/scripts/env.sh; . $D/scripts/telnet_start.sh
# Mod (checkbox): start telnet at every power-on, only with the 7Hack password (never an open root shell).
telnet_start && { is_auto || msg "Telnet ON (starts at boot)" 2; }
