#!/bin/sh
. "${SEVENH_D:-/opt/usr/7hack}/scripts/env.sh"
. "$D/scripts/pref.sh"
SD_ROOT=${SEVENH_SD:-$SD}
# recipe_share.sh: portable human-readable .7hr recipes (safe section-0 offsets only; never touches Wi-Fi/serial)

SAFE_OFFS="0x3a4 0x604 0x608"

find_recipe() {
  Q="$1"
  case "$Q" in ""|*..* ) return 1 ;; esac
  [ -f "$Q" ] && { echo "$Q"; return 0; }
  for dir in "$SD_ROOT/7hack/recipes" "$D/recipes" "$D/state/recipes"; do
    for cand in "$dir/$Q" "$dir/$Q.7hr"; do
      [ -f "$cand" ] && { echo "$cand"; return 0; }
    done
  done
  return 1
}

case "${1:-list}" in
  list)
    for dir in "$D/recipes" "$SD_ROOT/7hack/recipes" "$D/state/recipes"; do
      [ -d "$dir" ] || continue
      for f in "$dir"/*.7hr; do
        [ -f "$f" ] && basename "$f" .7hr
      done
    done
    ;;
  apply)
    F=$(find_recipe "$2") || { msg "Recipe '$2' not found" 4; exit 1; }
    APPLIED=0
    LUT=""
    while IFS= read -r line; do
      case "$line" in
        "# lut="*) LUT=${line#\# lut=} ;;
        pref\ *)
          set -- $line
          [ -n "$2" ] && [ -n "$3" ] && pref_on "$2" "$3" && APPLIED=$((APPLIED + 1))
          ;;
      esac
    done < "$F"
    NAME=$(basename "$F" .7hr)
    mkdir -p "$D/state"
    echo "$NAME" > "$D/state/active_recipe"
    [ -n "$LUT" ] && echo "$LUT" > "$D/state/active_lut"
    if [ -n "$LUT" ] && [ -z "$SEVENH_DRY_HUD" ] && [ -x "$D/scripts/lut_live.sh" ]; then
      NX7_BOOT=1 SEVENH_FAST_TEST=1 "$D/scripts/lut_live.sh" "$LUT" >/dev/null 2>&1 || true
    fi
    echo "recipe_applied name=$NAME prefs=$APPLIED lut=${LUT:-none}"
    if [ -n "$LUT" ]; then
      msg "Recipe $NAME applied ($APPLIED prefs, LUT: $LUT)" 4
    else
      msg "Recipe $NAME applied ($APPLIED prefs)" 3
    fi
    ;;
  export)
    NAME=${2:-CustomLook}
    OUT_DIR="$D/state/recipes"
    [ -d "$SD_ROOT/7hack" ] && OUT_DIR="$SD_ROOT/7hack/recipes"
    mkdir -p "$OUT_DIR"
    OUT="$OUT_DIR/$NAME.7hr"
    {
      echo "# 7Hack Portable Film Simulation Recipe v1 (.7hr)"
      echo "# name=$NAME"
      echo "# desc=Exported from camera prefman section 0 (camera-safe portable offsets)"
      for off in $SAFE_OFFS; do
        V=$(prefman get 0 "$off" l 2>/dev/null | sed -n 's/.*value = \([0-9]*\).*/\1/p' | head -1)
        echo "pref $off ${V:-0}"
      done
    } > "$OUT"
    echo "recipe_exported path=$OUT"
    msg "Exported $NAME.7hr" 3
    ;;
  restore)
    for off in $SAFE_OFFS; do pref_off "$off"; done
    rm -f "$D/state/active_recipe" "$D/state/active_lut"
    msg "Recipe preferences restored" 3
    ;;
  *)
    echo "usage: recipe_share.sh list|apply <name|file.7hr>|export <name>|restore"
    exit 2
    ;;
esac
