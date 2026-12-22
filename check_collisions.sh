#!/bin/bash
# check_collisions.sh: every collision question is answered with the map of still things and by looking at everything; counts differing answers. Run build_mac.sh first.
set -e; cd "$(dirname "$0")"; mkdir -p build/objchk build/run/chk; F="-std=c++17 -O2 -w -ffp-contract=off -Iruntime -Ibuild/gen -DHM_SDL -I$(sdl2-config --prefix)/include"
clang++ $F -DCHECK_NEAR -c runtime/engine.cpp -o build/objchk/engine.o; clang++ $(ls build/obj/*.o | grep -v "/engine.o") build/objchk/engine.o $(sdl2-config --libs) -lz -o build/hm_chk
(build/hm_chk data/pack --fast --replay data/replays/metro.hmr 2>&1 | grep asked | sed 's/^/replay: /') &
(build/hm_chk data/pack --fast --script tests/scripts/chapter1.txt --out build/run/chk 2>&1 | grep asked | sed 's/^/bot: /') &
(ls build/run/rooms/*.txt | xargs -n 1 basename | grep -v result | sed 's/.txt//' | xargs -P ${JOBS:-6} -I{} sh -c 'build/hm_chk data/pack --fast --script build/run/rooms/{}.txt --out build/run/chk 2>&1 | grep asked' | tr -d , | awk '{a+=$6;b+=$10;n++;if($10>0)k++} END {print n+0,"rooms: collision questions asked both ways:",a,"answers that differ:",b,"in rooms:",k+0}') &
wait
