#!/bin/zsh
# Runs every room for about 300 steps on the Mac and lists crashes, warnings and room changes. Usage: ./check_rooms.sh
cd "${0:a:h}"; out=build/run/rooms; mkdir -p $out
run() { build/hm data/pack --fast --script $2/$1.txt --out $2 > $2/$1.log 2>&1; echo "$1 exit $?"; }
functions run > $out/run.zsh
sed 's/ .*//' build/run/roomlist.txt | sort -u | xargs -n 1 -P ${JOBS:-4} zsh -c 'source '$out'/run.zsh; run $1 '$out _ > $out/result.txt
echo "$(wc -l < $out/result.txt) rooms, $(grep -vc 'exit 0$' $out/result.txt) failed"; grep -v 'exit 0$' $out/result.txt
grep '\[warn\]' $out/*.log | sed 's/.*rooms\///' | sort | uniq -c
