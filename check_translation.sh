#!/bin/bash
# check_translation.sh <gmx project> [seeds]: run every script through a separate GML interpreter and the C++, and compare
set -e; cd "$(dirname "$0")"; O=build/obj_test; mkdir -p $O
clang++ -O1 -ffp-contract=off -shared runtime/fmath.cpp -o build/libfmath.dylib
python3 tools/gml2cpp.py "$1" build/gen --tests > build/translate.log
export O F='-std=c++17 -O1 -w -fsanitize=undefined -fno-sanitize-recover=bounds,null,alignment -fno-sanitize=float-cast-overflow,shift,vptr -ffp-contract=off -Iruntime -Ibuild/gen -Itests -include tests/tick.h'
export CC=clang++ OUT=$O; . ./one.sh
ls build/gen/g*.cpp build/gen/tables.cpp build/equiv_gen.cpp runtime/core.cpp runtime/fmath.cpp tests/equiv.cpp | xargs -P ${JOBS:-6} -n 1 bash -c 'cc1 "$0" $OUT/$(basename "$0" .cpp).o'
clang++ -fsanitize=undefined $O/*.o -o build/equiv; python3 tools/equiv.py "$1" build/gen build/equiv ${2:-6}
