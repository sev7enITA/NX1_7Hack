#!/bin/sh
# Fetch prebuilt AGPL-3.0 helpers from ottokiksmaler/nx500_nx1_modding at a pinned commit.
set -e
REPO=https://github.com/ottokiksmaler/nx500_nx1_modding
PIN=485bbf4
D=vendor/src
[ -d "$D/.git" ] || git clone -q "$REPO" "$D"
git -C "$D" checkout -q "$PIN"
mkdir -p vendor/bin
for f in keyscan mod_gui/mod_gui popup_ok popup_timeout popup_entry focus_stack focus_buttons poker onscreen_key shutter_to_rec mod_lapse; do
  cp "$D/$f" vendor/bin/
done
echo "vendored helpers from $REPO@$PIN into vendor/bin (AGPL-3.0, see vendor/src/LICENSE)"

# Static armel busybox (provides telnetd/httpd, absent on stock NX1 fw 1.41).
# Runs inside the build container: ./toolchain/build.sh vendor
if command -v dpkg >/dev/null 2>&1; then
  dpkg --add-architecture armel && apt-get update -qq >/dev/null
  T=$(mktemp -d) && (cd "$T" && apt-get download -qq busybox-static:armel 2>/dev/null && dpkg-deb -x busybox-static_*_armel.deb x)
  cp "$T/x/bin/busybox" vendor/bin/busybox && rm -rf "$T"
  echo "vendored busybox-static:armel ($(sha256sum vendor/bin/busybox | cut -c1-16)...)"
else
  echo "skip busybox: run via ./toolchain/build.sh vendor"
fi
