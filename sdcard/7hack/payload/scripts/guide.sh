#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
case "$1" in
  controls)
    TXT="MENU: Swipe down or hold +/- and OK. During a registered job, reopen the menu and choose Stop Active Job."
    ;;
  superres)
    TXT="JPEG STACK: Merge existing JPEGs first. Shoot & Stack requires JPEG or RAW+JPEG. 1.4x and 2x upscale the output."
    ;;
  ghost)
    TXT="GHOST: Capture a reference frame with a ghost tool, move the camera and align the next scene using the overlay."
    ;;
  focus)
    TXT="CONTRAST AF: Center and Upper are fixed regions. Contrast AF is experimental. Check focus in the captured image."
    ;;
  luts)
    TXT="JPEG LUTs: Preview changes the display overlay. Develop saves a separate graded JPEG in DCIM/1017HACK."
    ;;
  video)
    TXT="LCD TOOLS: Show waveform, false color, zebras or framing guides. Use the rear LCD and select Scopes Off when done."
    ;;
  *)
    exit 2 ;;
esac
msg "$TXT" 10
