#!/bin/bash
# Compare fast and original sight in every room: 4 parallel batches, plus a memory-safety pass.
cd "$(dirname "$0")"; N=${1:-20000}; R=(data/*.hai); pids=()
for b in 0 1 2 3; do L=(); for ((i=b;i<${#R[@]};i+=4)); do L+=("${R[i]}"); done; ./build/host_test $N "${L[@]}" > build/check$b.txt 2>&1 & pids+=($!); done
./build/host_san 200 data/*.hai > build/checksan.txt 2>&1 & pids+=($!)
f=0; for p in "${pids[@]}"; do wait $p || f=1; done
grep -hE 'comparisons|simulations|LOOK|LINE|FREE|SIM|ERROR|runtime' build/check[0-3].txt build/checksan.txt; [ $f = 0 ] && echo ALL PASS || echo FAIL; exit $f
