#!/bin/sh
T=/opt/usr/7hack/scripts/killswitch_toggle.sh
if [ -r "$T" ]; then
  exec /bin/sh "$T" "$@"
fi
MSG="7Hack payload not installed in /opt/usr/7hack: boot once with MODE=start"
echo "$MSG" >&2
if command -v popup_timeout >/dev/null 2>&1; then
  popup_timeout "$MSG" 4 >/dev/null 2>&1
elif [ -x /opt/storage/sdcard/7hack/bin/popup_timeout ]; then
  /opt/storage/sdcard/7hack/bin/popup_timeout "$MSG" 4 >/dev/null 2>&1
fi
exit 1
