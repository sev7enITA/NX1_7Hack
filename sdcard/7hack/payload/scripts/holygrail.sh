#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
SD_ROOT=${SEVENH_SD:-$SD}

mkdir -p "$SD_ROOT/7hack/logs"
SHOTS=${1:-60}
IV_MS=${2:-5000}
TARGET=${3:-118}
CSV="$SD_ROOT/7hack/logs/holygrail.csv"
msg "Holy-Grail: $SHOTS shots @ ${IV_MS}ms" 3
exec "$D/bin/7h-holygrail" "$SHOTS" "$IV_MS" "$TARGET" --csv "$CSV"
