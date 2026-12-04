#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

# ghost.sh <full|edge-r|edge-l|edge-b|off>
# Onion-skin Live View alignment reference overlay via 7h-hud (zero continuous CPU load).
MODE=${1:-full}

case "$MODE" in
  off|none|OFF)
    SEVENH_DRY_HUD="${SEVENH_DRY_HUD:-}" "$D/scripts/hud.sh" scope none >/dev/null 2>&1 || true
    echo "ghost=off"
    msg "Ghost Overlay OFF" 2
    ;;
  full|edge-r|edge-l|edge-b)
    # Give menu window 1s to finish closing so we capture unobstructed Live View
    if [ -z "$SEVENH_FAST_TEST" ] && [ -z "$SEVENH_DRY_HUD" ]; then
      sleep 1
    fi
    "$D/scripts/hud.sh" scope "ghost:$MODE" >/dev/null 2>&1 || { msg "Ghost Overlay requires rear LCD" 4; exit 1; }
    echo "ghost=on mode=$MODE"
    case "$MODE" in
      full)   msg "Ghost FULL (38%): align subject & shoot!" 3 ;;
      edge-r) msg "Ghost PANO RIGHT: pan right, match left 30%!" 3 ;;
      edge-l) msg "Ghost PANO LEFT: pan left, match right 30%!" 3 ;;
      edge-b) msg "Ghost PANO DOWN: tilt down, match top 30%!" 3 ;;
    esac
    ;;
  *)
    msg "Usage: ghost.sh full|edge-r|edge-l|edge-b|off" 3
    exit 2
    ;;
esac
