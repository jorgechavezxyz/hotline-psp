#!/bin/bash
# check_monkey.sh [steps] [seed]: random buttons in every room with the memory checker on. Run build_mac.sh and build_check.sh first.
cd "$(dirname "$0")"; O=build/run/monkey; mkdir -p $O; rm -f $O/*.log $O/*.txt; export N=${1:-350} S=${2:-1} O
one() { printf '3 goto %s\n6 monkey %s %s\n' $1 $N $S > $O/$1.txt; perl -e 'alarm 100; exec @ARGV' build/hm_check data/pack --fast --script $O/$1.txt > $O/$1.log 2>&1; echo "$? $1"; }
export -f one; ls build/run/rooms/*.txt | xargs -n 1 basename | grep -v result | sed 's/.txt//' | xargs -P ${JOBS:-6} -n 1 bash -c 'one "$0"' > $O/result
echo "$(wc -l < $O/result) rooms, $(grep -vc '^0 ' $O/result) stopped badly"; grep -v '^0 ' $O/result
grep -hE "ERROR: Addr|runtime error" $O/*.log | grep -v gfx_soft | sed 's/==[0-9]*==//;s/0x[0-9a-f]*//g' | sort | uniq -c | sort -rn | head -20
echo "warnings:"; grep -h "\[warn\]" $O/*.log | sort | uniq -c | sort -rn | head -60
