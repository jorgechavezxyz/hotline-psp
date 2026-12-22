#!/bin/bash
# check_all.sh [quick|full]: build everything, run the checks side by side, one line each. Logs: build/run/all/NAME.log (the run before: all.prev). Exit code 0 = all passed.
cd "$(dirname "$0")"; T=${1:-quick}; L=build/check_all.lock; mkdir $L 2>/dev/null || { echo "check_all is already running (pid $(cat $L/pid)); if not, delete $L"; exit 2; }; echo $$ > $L/pid; trap 'rm -rf $L' EXIT; export IN_ALL=1
A=build/run/all; rm -rf $A.prev; [ -d $A ] && mv $A $A.prev; mkdir -p $A; t0=$(date +%s); BAD='FAILED|Traceback|differ: [1-9]|ERROR: Addr|runtime error|Assertion|error:'
step() { local n=$1 ok=$2 b=$(date +%s) s=FAIL; shift 2; if "$@" > $A/$n.log 2>&1 && grep -qE "$ok" $A/$n.log && ! grep -qE "$BAD" $A/$n.log; then s=PASS; fi; printf '%s %-12s %4d s  %s\n' $s $n $(($(date +%s)-b)) "$(grep -E "$ok|$BAD" $A/$n.log | tail -1 | cut -c1-120)" | tee $A/$n.res; [ $s = PASS ]; }
replay() { build/hm data/pack --fast --replay data/replays/metro.hmr; }
bench() { REPLAY=data/replays/metro.hmr ./run_ppsspp.sh HMBENCH 60; }; small() { SMALL=1 "$@"; }      # small: with the memory of a PSP-1000
step build 'built build/hm' ./build_mac.sh || exit 1
step psp 'EBOOT.PBP' ./build_psp.sh & P=$!
step rooms '159 rooms, 0 failed' ./check_rooms.sh &
step data 'data right' ../class09-psp/.venv/bin/python tests/data.py &
step lifts '4 lifts, 0 failed' python3 tests/lifts.py &
step metro ' 0 of [0-9]* checksums differ' replay &
step translation ', 0 differ' ./check_translation.sh data/gmx $([ $T = full ] && echo 8 || echo 2) & R=$!
if [ $T = quick ]; then OUT=$A/chapters step chapters ', 0 failed' ./check_chapters.sh 12000 0 19 & wait $P; step metro_psp ' 0 of [0-9]* checksums differ' bench & step metro_1000 ' 0 of [0-9]* checksums differ' small bench & wait
else
  step collisions 'rooms: .* differ: 0 ' ./check_collisions.sh &
  (step memory_build 'built build/hm_check' ./build_check.sh && step monkey '159 rooms, 0 stopped badly' ./check_monkey.sh) &
  OUT=$A/chapters step chapters ', 0 failed' ./check_chapters.sh 12000 & C1=$!; CLEAR=300 OUT=$A/clear step clear ', 0 failed' ./check_chapters.sh 20000 & C2=$!
  wait $P $C1 $C2; IN=$A/chapters OUT=$A/cb step psp_chapters ', 0 failed' ./check_psp.sh 0 19 6 & Q=$!; IN=$A/clear OUT=$A/cb2s step clear_1000 ', 0 failed' small ./check_psp.sh 0 19 6 & wait $Q $!; IN=$A/clear OUT=$A/cb2 step psp_clear ', 0 failed' ./check_psp.sh 0 19 6 & Q=$!; IN=$A/chapters OUT=$A/cbs step chap_1000 ', 0 failed' small ./check_psp.sh 0 19 6 & wait $Q $!
  step metro_psp ' 0 of [0-9]* checksums differ' bench & Q=$!; step metro_1000 ' 0 of [0-9]* checksums differ' small bench & wait $Q $!; step pictures 'rooms compared, 0 failed' ./check_pictures.sh 5 & Q=$!; USUAL=1 step pics_usual 'rooms compared, 0 failed' ./check_pictures.sh 4 & wait $Q $!; step pads ', 0 failed' ./check_pads.sh 5 & Q=$!; step pads_1000 ', 0 failed' small ./check_pads.sh 5 & wait
fi
for n in rooms monkey chapters clear; do [ -f $A/$n.log ] && [ -f $A.prev/$n.log ] && diff <(grep warn $A.prev/$n.log) <(grep warn $A/$n.log) | sed "s/^/warnings changed, $n: /"; done | cut -c1-200
echo "---- $T: $(cat $A/*.res | grep -c ^PASS) passed, $(cat $A/*.res | grep -c ^FAIL) failed, $(($(date +%s)-t0)) s"; cat $A/*.res | grep ^FAIL; ! grep -q ^FAIL $A/*.res
