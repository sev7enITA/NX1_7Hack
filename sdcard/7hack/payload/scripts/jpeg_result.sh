#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
last=$(head -n 1 /tmp/7h-jpeg-last 2>/dev/null)
msg "${last:-No JPEG message since cold boot. Start with JPEG Preset.}" 6
