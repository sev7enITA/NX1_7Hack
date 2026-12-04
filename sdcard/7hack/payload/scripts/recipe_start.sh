#!/bin/sh
. /opt/usr/7hack/scripts/env.sh
# Mod (OFF by default): load recipe 1 once per power-on from cold (battery change)
if is_auto; then
  [ -f /tmp/7hack-recipe.done ] && exit 0
  : > /tmp/7hack-recipe.done
  [ -f $D/state/recipes/recipe1.pref ] && prefman load_file 0 $D/state/recipes/recipe1.pref >/dev/null 2>&1
else
  if [ -f $D/state/recipes/recipe1.pref ]; then
    prefman load_file 0 $D/state/recipes/recipe1.pref >/dev/null 2>&1
    msg "Startup Recipe 1 enabled & applied" 2
  else
    msg "Startup Recipe 1 enabled (save Recipe 1 in Recipes first)" 3
  fi
fi
true
