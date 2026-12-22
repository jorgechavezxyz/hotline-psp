#!/bin/bash
# check_long.sh [seconds=900]: hours of play in one run, with the memory of a PSP-1000: all 40 recordings one after the other, without starting the program again (about 187 minutes of play). ONLY="file ..." plays those instead
cd "$(dirname "$0")"; O=build/run/long.txt; L=${ONLY:-$(for d in chapters clear; do for k in $(seq 0 19); do echo build/run/$d/c$k.hmr; done; done)}
SMALL=${SMALL-1} UNLOCK=1 CHAIN=$(echo $L) ./run_ppsspp.sh HMBENCHlong ${1:-900} > $O 2>&1; grep -E "^played|memory is short|OUT OF|minutes in one" $O | cut -c1-200
# c4 differs once and c7 4 times unless they come first: the game asks "0 < path_index", so the first path of a run (number 0) counts as none. The Mac program with path 0 used up shows the same 1 and 4
[ $(grep "^played" $O | grep -vE "chapters_c7.hmr.* 4 of 213 |chapters_c4.hmr.* 1 of 213 " | grep -vc ", 0 of ") = 0 ] && grep -q FINISHED $O && ! grep -qE "OUT OF|no room [1-9]|dropped [1-9]" $O && echo "long session: 0 failed" || { echo "FAILED: long session"; exit 1; }
