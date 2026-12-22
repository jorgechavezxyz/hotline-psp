#!/bin/bash
# check_pictures.sh [at once=5]: the PSP's pictures against the Mac's, in every kind of room (tests/pictures.txt), the same steps on both. Fails if too many points of a picture are off; both pictures then lie side by side in build/run/pictures/off_ROOM_RUN_STEP.png
# The run with the pause menu draws every step on the Mac too (no --fast): the menu keeps the picture of the step it opens in
# USUAL=1: with the emulator's usual renderer, the one a player sees; it cannot do all the chip can (letters: plain in the log)
# Run build_mac.sh and build_psp.sh first. BENCH=folder: another PSP build
cd "$(dirname "$0")"; E=ppsspp-exact/.config/ppsspp; W=pic; [ -z "$USUAL" ] || { E=ppsspp; W=pus; }; export E W O=build/run/pictures${USUAL:+_usual}; [ -n "$USUAL" ] && unset EXACT || export EXACT=1; export READY=1 BENCH=${BENCH:-build/psp/HMBENCH}; PY="${PY:-../class09-psp/.venv/bin/python}"; rm -rf "${O:?}"; mkdir -p $O
N=$("$PY" tools/cmp_pictures.py scripts tests/pictures.txt $O) || exit 1; (. tools/small.sh; G=~/.config/ppsspp/PSP/GAME; mkdir -p $G/HOTLINE $G/HMBENCH; rsync -a --exclude music build/psp/HOTLINE/ $G/HOTLINE/)
one() { mkdir -p $O/mac$1; build/hm data/pack --fast --unlock --letters --script $O/$1.txt --record $O/$1.hmr > $O/$1.log 2>&1; q=--fast; ! grep -q 'tap 27' $O/$1.txt || q=; build/hm data/pack $q --unlock --letters --replay $O/$1.hmr --every 60 --out $O/mac$1 >> $O/$1.log 2>&1
  for t in 1 2; do UNLOCK=1 LETTERS=1 EVERY=60 REPLAY=$O/$1.hmr ./run_ppsspp.sh HMBENCH$W$1 90 pictures > $O/psp$1.txt 2>&1; grep -q "ran ~0 s" $O/psp$1.txt && grep -q "PPSSPP quit" $O/psp$1.txt || break; echo "run $1: the emulator itself crashed at its start, before the program ran"; done; ln -s "$HOME/.config/$E/PSP/GAME/HMBENCH$W$1" $O/psp$1; }
export -f one; seq 0 $((N-1)) | xargs -P ${1:-${JOBS:-5}} -I{} bash -c 'one {}'
F=0; for k in $(seq 0 $((N-1))); do grep -q " 0 of [1-9][0-9]* checksums differ" $O/psp$k.txt && grep -q 'sound closed' $O/psp$k.txt && ! grep -qE 'dropped [1-9]|no room [1-9]' $O/psp$k.txt || { echo "FAILED: run $k did not finish or went another way, see $O/psp$k.txt"; F=1; }; done
"$PY" tools/cmp_pictures.py compare $O && [ $F = 0 ]
