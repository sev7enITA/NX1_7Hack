#!/bin/sh
# Run any make target inside the 7Hack build container.
#   toolchain/build.sh            -> make all
#   toolchain/build.sh sysroot    -> make sysroot (needs firmware/nx1.bin)
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
docker build --platform linux/amd64 -t nx1-7hack-build "$ROOT/toolchain" >/dev/null
exec docker run --rm --platform linux/amd64 -v "$ROOT":/work nx1-7hack-build make "$@"
