#!/bin/bash
# run_ppsspp.sh <folder> <log file> [seconds] [pictures]: install, run until FINISHED, print the log
cd "$(dirname "$0")"; D=~/.config/ppsspp/PSP/GAME/$1; mkdir -p $D; rm -f $D/$2 $D/*.raw; cp build/psp/PSP/GAME/$1/* $D/; rm -f $D/quick; X=; [ "$4" = pictures ] && { touch $D/quick; X=--graphics=software; }
/Applications/PPSSPPSDL.app/Contents/MacOS/PPSSPPSDL $X $D/EBOOT.PBP >/dev/null 2>&1 & P=$!
for i in $(seq 1 $((${3:-90}*2))); do sleep .5; grep -q FINISHED $D/$2 2>/dev/null && break; kill -0 $P 2>/dev/null || { echo "PPSSPP quit"; break; }; done; kill $P 2>/dev/null; echo "ran ~$((i/2)) s"; cat $D/$2
