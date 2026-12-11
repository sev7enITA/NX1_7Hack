#!/bin/sh
# Build the optional NX1 SSH server from an externally verified Dropbear release.
set -eu
cd "$1"
cat > localoptions.h <<'OPTIONS'
#define DROPBEAR_SVR_PASSWORD_AUTH 0
#define DROPBEAR_SVR_PAM_AUTH 0
#define DROPBEAR_SVR_LOCALTCPFWD 0
#define DROPBEAR_SVR_REMOTETCPFWD 0
#define DROPBEAR_SVR_LOCALSTREAMFWD 0
#define DROPBEAR_SVR_REMOTESTREAMFWD 0
#define DROPBEAR_SVR_AGENTFWD 0
#define DROPBEAR_SFTPSERVER 0
#define MAX_AUTH_TRIES 3
OPTIONS

CC=arm-linux-gnueabi-gcc CFLAGS="-Os -march=armv7-a -mfloat-abi=soft" \
  ./configure --host=arm-linux-gnueabi --enable-static --enable-bundled-libtom \
  --disable-zlib --disable-syslog --disable-lastlog --disable-utmp --disable-utmpx \
  --disable-wtmp --disable-wtmpx --disable-shadow
make -j3 PROGRAMS="dropbear dropbearkey" MULTI=1
arm-linux-gnueabi-strip dropbearmulti
