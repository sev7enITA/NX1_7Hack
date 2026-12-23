#!/bin/sh
# Run only in a dedicated local VM. Tests create fake devices and use fixed /tmp paths.
set -eu
cd "$(dirname "$0")/.."
base=${NX1_REFERENCE:-"$PWD/../SamsungNX1-7Hack/build"}
test -f "$base/sysroot/lib/ld-2.13.so" && test -s "$base/fw/06_chunk-06.img" || {
    echo 'Set NX1_REFERENCE to the build directory with the extracted NX1 sysroot and firmware image.' >&2
    exit 1
}
exec docker --context colima-nx1 run --rm --network none --ulimit core=0 \
    -v "$PWD:/work" -v "$base/sysroot:/camera-root:ro" \
    -v "$base/sysroot:/work/build/sysroot:ro" \
    -v "$base/fw/06_chunk-06.img:/work/build/fw/06_chunk-06.img:ro" \
    -e 'PANO_RUNNER=qemu-arm-static /camera-root/lib/ld-2.13.so --library-path /camera-root/lib:/camera-root/usr/lib' \
    7hack-nx1:b2 "$@"
