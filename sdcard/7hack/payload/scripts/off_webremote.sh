#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
mod_off_record webremote.sh
exec "$D/scripts/webremote_off.sh"
