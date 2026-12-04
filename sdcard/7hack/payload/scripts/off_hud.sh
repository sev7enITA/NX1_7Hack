#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

mkdir -p "$D/state"
cat > "$D/state/hud.conf" <<'EOF'
SCOPE=none
GUIDE=none
GUIDE_EXPLICIT=0
EOF

PIDF=/tmp/7h-hud.pid
if [ -f "$PIDF" ]; then
  OLDPID=$(cat "$PIDF" 2>/dev/null)
  [ -n "$OLDPID" ] && kill "$OLDPID" 2>/dev/null || true
  rm -f "$PIDF"
fi
killall 7h-hud >/dev/null 2>&1 || true
mod_off_record hud.sh
echo "hud=off"
is_auto || msg "HUD & scopes OFF" 2
