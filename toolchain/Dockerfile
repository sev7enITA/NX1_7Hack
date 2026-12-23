# 7Hack build container: ARMv7-A, soft-float ABI (armel) - matches the NX1 userland
# (glibc 2.13, /lib/ld-2.13.so, Tag_CPU_arch v7-A, EABI5, VFP via softfp).
FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
      gcc-arm-linux-gnueabi g++-arm-linux-gnueabi binutils-arm-linux-gnueabi \
      make python3 busybox qemu-user-static python3-pil python3-pytest file e2fsprogs e2tools squashfs-tools \
      mtd-utils lzop p7zip-full zip unzip curl bzip2 ca-certificates git \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /work
ENV CROSS=arm-linux-gnueabi-
