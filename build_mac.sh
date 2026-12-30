#!/bin/bash
# build_mac.sh [gmx project]: translate the game and build build/hm for the Mac (run: build/hm data/pack --play)
set -e; cd "$(dirname "$0")"; mkdir -p build/obj; S="${1:-data/gmx}"
if [ -z "$PY" ] && [ -x ../class09-psp/.venv/bin/python ]; then PY=../class09-psp/.venv/bin/python; else PY=${PY:-python3}; fi
[ -f data/lang/loc.bin ] || "$PY" tools/extract_languages.py >/dev/null 2>&1 || true
python3 tools/gml2cpp.py "$S" build/gen > build/translate.log; head -1 build/translate.log
needp=0; for f in tools/export_pack.py tools/psp_art.py tools/extract_languages.py tools/achievements.py; do [ data/pack/meta.bin -nt "$f" ] || needp=1; done
[ -f data/pack/ach.bin ] || needp=1
for f in data/lang/loc.bin data/lang/fonts.json; do [ -f "$f" ] && { [ -f data/pack/lang.bin ] || needp=1; [ data/pack/meta.bin -nt "$f" ] || needp=1; [ data/pack/lang.bin -nt "$f" ] || needp=1; }; done
[ -f data/pack/lang.bin ] && [ ! -f data/lang/loc.bin ] && needp=1
[ $needp = 0 ] || "$PY" tools/export_pack.py "$S" data/pack
export F="-std=c++17 -O2 -w -ffp-contract=off -Iruntime -Ibuild/gen $CXXEXTRA"; command -v sdl2-config >/dev/null && { F="$F -DHM_SDL -I$(sdl2-config --prefix)/include"; L=$(sdl2-config --libs); }
export CC=clang++ OUT=build/obj; . ./one.sh
printf '%s\n' build/gen/*.cpp runtime/*.cpp tests/hm.cpp | xargs -P ${JOBS:-6} -n 1 bash -c 'cc1 "$0" $OUT/$(basename "$0" .cpp).o'
O=$(ls build/gen/*.cpp runtime/*.cpp tests/hm.cpp | sed 's/.*\//build\/obj\//;s/cpp$/o/'); clang++ $CXXEXTRA $O $L -lz -o build/hm; echo "built build/hm"
