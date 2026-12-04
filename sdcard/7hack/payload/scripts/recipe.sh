#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
# recipe.sh save|load <1-6>: a complete camera set-up (picture wizard, exposure, AF, video, custom keys...)
# = Samsung preference section 0, saved and loaded with prefman save_file / load_file.
R=$D/state/recipes; mkdir -p $R; F=$R/recipe$2.pref
case "$1" in
  save) prefman save_file 0 $F >/dev/null 2>&1 && sync && msg "Recipe $2 saved" 3 || msg "Recipe $2: save failed" 4 ;;
  load) [ -f $F ] || { msg "Recipe $2 is empty: save it first" 4; exit 0; }
        prefman load_file 0 $F >/dev/null 2>&1 && msg "Recipe $2 loaded" 3 || msg "Recipe $2: load failed" 4 ;;
esac
