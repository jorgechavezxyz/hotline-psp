# one.sh: compile one file if something it includes has changed. The compiler lists the included files (.d)
[ -d build/check_all.lock ] && [ -z "$IN_ALL" ] && { echo "not built: check_all.sh is running"; exit 1; }
printf '%s\n' "$CC $F" | cmp -s - $OUT/flags || printf '%s\n' "$CC $F" > $OUT/flags      # changed options rebuild everything
need() { [ -f "$1" ] && [ -f "${1%.o}.d" ] || return 0; [ -n "$(find $(sed 's/^[^:]*://;s/\\$//' "${1%.o}.d") "${1%/*}/flags" -newer "$1" -print 2>/dev/null || echo gone)" ]; }
cc1() { need "$2" || return 0; touch "$2.t"; $CC $F -MMD -c "$1" -o "$2" && touch -r "$2.t" "$2"; r=$?; rm -f "$2.t"; [ $r = 0 ] || { rm -f "$2"; return 1; }; }      # dated from before the compile, so an edit made meanwhile is noticed
export -f need cc1
