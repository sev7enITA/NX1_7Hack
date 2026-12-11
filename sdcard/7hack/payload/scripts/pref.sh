# Section 0 only. Record the original preference before changing it.
pref_supported() {
  case "$1" in
    0x210|0x306d|0x3071|0x3a4|0x604|0x608) return 0 ;;
    *) return 1 ;;
  esac
}
pref_number() {
  case "$1" in ''|*[!0-9]*) return 1 ;; *) return 0 ;; esac
}
pref_read() {
  value=$(prefman get 0 "$1" l 2>/dev/null |
    sed -n 's/.*value = [[:space:]]*\([^[:space:]][^[:space:]]*\)[[:space:]]*$/\1/p' | head -n 1)
  if pref_number "$value"; then
    printf '%s\n' "$value"
    return 0
  fi
  case "$value" in
    0x*|0X*)
      case "${value#??}" in ''|*[!0-9A-Fa-f]*) return 1 ;; esac
      printf '%u\n' "$value"
      ;;
    *) return 1 ;;
  esac
}
pref_on() (
  pref_supported "$1" && pref_number "$2" || exit 1
  journal="$D/state/prefs.orig"
  mkdir -p "$D/state" || exit 1
  original=$(awk -v offset="$1" '$1 == offset {print $2; exit}' "$journal" 2>/dev/null)
  if [ -z "$original" ]; then
    original=$(pref_read "$1") || exit 1
    printf '%s %s\n' "$1" "$original" >> "$journal" && sync || exit 1
  fi
  pref_number "$original" || exit 1
  prefman set 0 "$1" l "$2" >/dev/null 2>&1 || exit 1
  [ "$(pref_read "$1")" = "$2" ]
)
pref_off() (
  pref_supported "$1" || exit 1
  journal="$D/state/prefs.orig"
  [ -f "$journal" ] || exit 0
  original=$(awk -v offset="$1" '$1 == offset {print $2; exit}' "$journal")
  [ -n "$original" ] || exit 0
  pref_number "$original" || exit 1
  prefman set 0 "$1" l "$original" >/dev/null 2>&1 || exit 1
  [ "$(pref_read "$1")" = "$original" ] || exit 1
  tmp="$journal.tmp.$$"
  if ! awk -v offset="$1" '$1 != offset' "$journal" > "$tmp" || ! mv -f "$tmp" "$journal"; then
    rm -f "$tmp"
    exit 1
  fi
  sync
)
