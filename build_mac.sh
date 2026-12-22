#!/bin/bash
# build_mac.sh [gmx project]: translate the game and build build/hm for the Mac (run: build/hm data/pack --play)
set -e; cd "$(dirname "$0")"; mkdir -p build/obj; S="${1:-data/gmx}"
python3 tools/gml2cpp.py "$S" build/gen > build/translate.log; head -1 build/translate.log
[ data/pack/meta.bin -nt tools/export_pack.py ] && [ data/pack/meta.bin -nt tools/psp_art.py ] || "${PY:-../class09-psp/.venv/bin/python}" tools/export_pack.py "$S" data/pack
export F="-std=c++17 -O2 -w -ffp-contract=off -Iruntime -Ibuild/gen $CXXEXTRA"; command -v sdl2-config >/dev/null && { F="$F -DHM_SDL -I$(sdl2-config --prefix)/include"; L=$(sdl2-config --libs); }
export CC=clang++ OUT=build/obj; . ./one.sh
printf '%s\n' build/gen/*.cpp runtime/*.cpp tests/hm.cpp | xargs -P ${JOBS:-6} -n 1 bash -c 'cc1 "$0" $OUT/$(basename "$0" .cpp).o'
O=$(ls build/gen/*.cpp runtime/*.cpp tests/hm.cpp | sed 's/.*\//build\/obj\//;s/cpp$/o/'); clang++ $CXXEXTRA $O $L -lz -o build/hm; echo "built build/hm"
