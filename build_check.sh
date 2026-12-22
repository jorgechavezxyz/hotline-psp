#!/bin/bash
# build_check.sh: build/hm_check, the Mac version that stops at memory errors and undefined behaviour (run build_mac.sh first)
cd "$(dirname "$0")"; mkdir -p build/obj_asan
export F="-std=c++17 -O1 -g1 -w -ffp-contract=off -fsanitize=address,undefined -fno-sanitize=float-cast-overflow,float-divide-by-zero -Iruntime -Ibuild/gen"
export CC=clang++ OUT=build/obj_asan; . ./one.sh
printf '%s\n' build/gen/*.cpp runtime/*.cpp tests/hm.cpp | xargs -P ${JOBS:-6} -n 1 bash -c 'cc1 "$0" $OUT/$(basename "$0" .cpp).o'
clang++ -fsanitize=address,undefined $(ls build/gen/*.cpp runtime/*.cpp tests/hm.cpp | sed 's/.*\//build\/obj_asan\//;s/cpp$/o/') -lz -o build/hm_check && echo "built build/hm_check"
