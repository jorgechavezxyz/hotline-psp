#!/bin/bash
# run.sh LABEL recording... : run build/obj_psp-O2/hotline.elf (or ELF=) in the PSP model (mx.cpp: every instruction, both 16 KB caches; within about 10% of one real run). Recordings: chapters/c3, clear/c8, metro.
# SETS=folder: NAME.sets with lines "step number" put steps in groups 0-5; group g's functions are functions.py g*2 (logic) and g*2+1 (drawing).
# Results in build/run/model/LABEL. Compare two with compare.py OLD NEW. Checksums must match.
cd "$(dirname "$0")/../.."; [ build/mx -nt tools/pspmodel/mx.cpp ] || clang++ -O2 -std=c++17 -w tools/pspmodel/mx.cpp -o build/mx || exit 1
export L=build/run/model/$1; shift; mkdir -p $L; cp ${ELF:-build/obj_psp-O2/hotline.elf} $L/hotline.elf
one() { n=${1//\//_}; r=build/run/$1.hmr; [ $1 = metro ] && r=data/replays/metro.hmr; C=$L/card_$n; mkdir -p $C/PSP/GAME/HMBENCH; ln -sfn "${DATA:-$PWD/build/psp/HOTLINE}" $C/PSP/GAME/HOTLINE; cp $r $C/PSP/GAME/HMBENCH/metro.hmr; touch $C/PSP/GAME/HMBENCH/nosound; [ $1 = metro ] || touch $C/PSP/GAME/HMBENCH/unlock
  [ -n "$SETS" ] && export SETS=$SETS/$n.sets; build/mx $L/hotline.elf $C $L/$n 2> $L/$n.err; cp $C/PSP/GAME/HMBENCH/log.txt $L/$n.log; echo "$1 $(grep -o '[0-9]* of [0-9]* checksums differ' $L/$n.log || echo NOT FINISHED) $(tail -1 $L/$n.err)"; }
export -f one; printf '%s\n' "$@" | xargs -P ${JOBS:-6} -I{} bash -c 'one {}'
