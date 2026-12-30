#!/bin/bash
# The emulator stays silent; LOUD=1 plays its sound on the Mac's speakers
# REPLAY=file UNLOCK=1 ./run_ppsspp.sh HMBENCH2: replay another recording (several HMBENCHn folders can run at once); SLOW=1 logs steps over 12 ms with their costliest events
# EVERY=17: with "pictures": one every 17 steps instead of 300
# CHAIN="file file ...": recordings played one after the other in one run (check_long.sh)
# RECORD=1: keep the first 50 seconds of sound in sound.raw
# ACTS="step action\\n...": scripted runs: go to room N, clear, stand on thing number n (replay.h)
# LAYOUT=classic|modern|dpad|none: button layout of a scripted run (without it: classic; none: as on a new PSP)
# SAVING=new|keep: scripted runs also save; keep: start with the save file that is there
# DIRECT=1: picture shown one refresh earlier; HOTLINE_name: own copy of the game, so several scripts can run at once (check_pads.sh)
# The emulator runs as fast as it can; its own clock, and so every time in the log, stays the same. REAL=1: at real speed
# run_ppsspp.sh <HOTLINE|HMBENCH> [seconds] [pictures]: install into PPSSPP, run to the end, print the log
# LETTERS=1: with UNLOCK=1 also every puzzle letter. EXACT=1: the emulator's exact renderer, for pictures (its own emulator folder, ~/.config/ppsspp-exact); the usual one is off by a point here and there and gets a blood splat wrong
# SMALL=1: as on a PSP-1000 (24 MB for the program): its own emulator folder, ~/.config/ppsspp-psp1000
cd "$(dirname "$0")"; LOG=build/run/ppsspp_$1${SMALL:+_small}.log; . tools/small.sh; G=~/.config/ppsspp/PSP/GAME; mkdir -p $G/HOTLINE $G/HMBENCH; [ -n "$READY" ] || rsync -a build/psp/HOTLINE/ $G/HOTLINE/; rm -f $G/HOTLINE/data/{meta,rooms,tex,sound}.bin; case $1 in HMBENCH*) mkdir -p $G/$1; rsync -a ${BENCH:-build/psp/HMBENCH}/ $G/$1/;; esac; D=$G/$1; case $1 in HOTLINE_*) mkdir -p $D; cp $G/HOTLINE/EBOOT.PBP $D/; [ -d $D/data ] || cp -R $G/HOTLINE/data $D/data; rsync -a $G/HOTLINE/data/ $D/data/;; esac; [ -n "$SMALL" ] && python3 tools/no_extra_memory.py $D/EBOOT.PBP; rm -f $D/direct; [ -n "$DIRECT" ] && touch $D/direct; [ -n "$REPLAY" ] && cp "$REPLAY" $D/metro.hmr; if [ -n "$UNLOCK" ]; then touch $D/unlock; else rm -f $D/unlock; fi; if [ -n "$LETTERS" ]; then touch $D/letters; else rm -f $D/letters; fi; if [ -n "$PAD" ]; then cp "$PAD" $D/pad.txt; else rm -f $D/pad.txt; fi; rm -f $D/controls.txt; [ -n "$PAD" ] && [ "$LAYOUT" != none ] && echo "layout ${LAYOUT:-classic}" > $D/controls.txt; rm -f $D/acts.txt; [ -n "$ACTS" ] && printf "%b" "$ACTS" > $D/acts.txt; rm -f $D/songtest; [ -n "$SONGS" ] && touch $D/songtest; rm -f $D/log.txt $D/*.ppm $D/pictures $D/record $D/sound.raw; rm -f $D/slowlog $D/chain.txt; for f in $CHAIN; do n=$(echo $f | sed "s|.*/run/||;s|/|_|g"); cp $f $D/$n; echo $n >> $D/chain.txt; done; [ -n "$SLOW" ] && touch $D/slowlog; rm -f $D/nosound; [ -n "$NOSOUND" ] && touch $D/nosound; [ -n "$RECORD" ] && touch $D/record; N="sound closed"; if [ -z "$REAL$RECORD$SONGS$LOUD" ]; then touch $D/fast; else rm -f $D/fast; fi; if [ -n "$SAVING" ]; then touch $D/saving; else rm -f $D/saving; fi; [ "$SAVING" = keep ] || rm -f $D/save.dat $D/save.new; X=; [ "$3" = pictures ] && { echo $EVERY > $D/pictures; X=--graphics=software; }
[ -n "$LOUD" ] || export SDL_AUDIODRIVER=dummy
[ "$2" = 0 ] && exit 0      # 0 seconds: only install
# one start at a time, a second apart: an emulator that starts while another sets up its graphics takes that for a failed driver and switches to OpenGL, whose pictures differ slightly
L=build/run/starting; for i in $(seq 1 60); do mkdir $L 2>/dev/null && break; sleep .5; done; (sleep 1.2; rmdir $L 2>/dev/null) &
if [ -z "$PPSSPP_GUI" ] && H=$(command -v PPSSPPHeadless 2>/dev/null); then H="$H --memstick $HOME/.config/ppsspp/PSP"
else E=${PPSSPP_BIN:-/Applications/PPSSPPSDL.app/Contents/MacOS/PPSSPPSDL}; [ -x "$E" ] || E=$(command -v PPSSPPSDL 2>/dev/null); [ -n "$E" ] && [ -x "$E" ] || { echo "PPSSPP not found (set PPSSPP_BIN)"; exit 1; }; H="$E"; fi
$H $X $D/EBOOT.PBP > $LOG 2>&1 & P=$!; trap "kill $P 2>/dev/null" EXIT
for i in $(seq 1 $((${2:-60}*2))); do sleep .5; grep -q "$N\|cannot load" $D/log.txt 2>/dev/null && break; kill -0 $P 2>/dev/null || { echo "PPSSPP quit"; break; }; done; kill $P 2>/dev/null; for k in 1 2 3 4 5 6; do kill -0 $P 2>/dev/null || break; sleep .5; done; kill -9 $P 2>/dev/null; echo "ran ~$((i/2)) s"; cat $D/log.txt
