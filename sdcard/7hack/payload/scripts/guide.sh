#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"

# guide.sh <topic> - Concise on-camera quick guide popups (ASCII safe for nx7_font_aa).
TOPIC=${1:-controls}

case "$TOPIC" in
  controls)
    TXT="CONTROLS: Open menu with [+/-]+OK, swipe from top bezel, or 2-finger tap. Navigate: D-Pad / Any Dial. Press DEL / FN or tap [? GUIDE] on ANY item to read how it works!" ;;
  superres)
    TXT="SUPER-RES (56/112/28MP): Hold camera naturally HANDHELD (do not shake intentionally, avoid rigid tripod). Fuses 4 bursts -> Playback folder DCIM/1017HACK/SR56*.JPG." ;;
  ghost)
    TXT="GHOST OVERLAY (ONION-SKIN): Display & HUD > Ghost Align. Freezes live view at 38% (Full: double exp/macro) or copies 30% border (Pano Right/Left/Down: stitch 60-100MP panoramas)." ;;
  focus)
    TXT="FOCUS PRO: Focus & AF. Precision CDAF/Eye-Zone locks sharpest plane. Focus-Trap auto-shoots when target enters plane. Save A & B first to run Cinema S-Curve Rack or Smart Stack!" ;;
  luts)
    TXT="LUMIX & FUJI LUTs: Look & Color. Pick 'Live LUT' for real-time rear LCD preview, toggle 'Auto-LUT New Shots' to auto-bake every shot into DCIM/1017HACK/, or apply .7hr recipes." ;;
  video)
    TXT="VIDEO & SCOPES: Movie & Cine. Run SD Benchmark first, then pick 4K Master 200M or NX-KS2 160M. Enable Waveform/False Color/Dual Peaking on LCD; +/- + AEL toggles Stealth REC." ;;
  *)
    TXT="Press DEL, FN, AEL or tap [? GUIDE] inside the 7Hack menu on any function for step-by-step instructions. Full guide on SD: 7hack/GUIDA-UTENTE.txt" ;;
esac

echo "guide_ok topic=$TOPIC"
msg "$TXT" 12
