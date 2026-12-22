#!/bin/bash
# check_chapters.sh [steps=30000] [first=0] [last=19]: the test player starts each chapter from chapter select (all unlocked, no intro) and plays.
# Results in build/run/chapters: rooms reached, deaths, warnings. CLEAR=N removes the enemies N steps into each room so the later floors, shops and stories are reached (recorded too), OUT=folder. Uses build/hm (run build_mac.sh first); BIN=build/hm_check for the memory checker.
cd "$(dirname "$0")"; O=${OUT:-build/run/chapters}; mkdir -p $O; N=${1:-30000}; BIN=${BIN:-build/hm}
one() { k=$1; s=$O/c$k.txt; { echo "90 tap S"; echo "115 tap 13"; t=300; for ((i=0;i<k;i++)); do echo "$t tap D"; t=$((t+10)); done; echo "$((t+20)) tap 13"; echo "$((t+40)) tap 13"; echo "$((t+41)) bot 400"; echo "0 shot c${k}_a"; for p in b c d e f; do echo "0 bot $((N/5))"; echo "0 shot c${k}_$p"; done; } > $s
  timeout 600 $BIN data/pack --fast --out $O --record $O/c$k.hmr --unlock --trace ${CLEAR:+--clear $CLEAR} --script $s > $O/c$k.log 2>&1; echo "exit $?" >> $O/c$k.log; }
export -f one; export O N BIN; seq ${2:-0} ${3:-19} | xargs -P ${JOBS:-6} -I{} bash -c 'one {}'
for k in $(seq ${2:-0} ${3:-19}); do L=$O/c$k.log; printf "%2d %-58s deaths %-4s %s | %s\n" $k "$(grep -o 'enters [A-Za-z0-9]*' $L | cut -c8- | awk '!s[$0]++' | tr '\n' ' ' | cut -c1-58)" "$(grep -o 'done at step [0-9]*, [0-9]* deaths' $L | grep -o '[0-9]* deaths' | tail -1 | cut -d' ' -f1)" "$(tail -1 $L)" "$(grep '^\[warn\]' $L | grep -v 'leaving\|now in\|no such save' | sed 's/.*: //' | sort | uniq -c | sort -rn | head -3 | tr -s ' ' | tr '\n' ';')"; done
F=$(for k in $(seq ${2:-0} ${3:-19}); do tail -1 $O/c$k.log; done | grep -vc '^exit 0$'); echo "$(seq ${2:-0} ${3:-19} | wc -l | tr -d ' ') chapters, $F failed"; [ $F = 0 ]
