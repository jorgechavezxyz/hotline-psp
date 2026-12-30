#!/bin/bash
# build_psp.sh [-O2|-Os]: build build/psp/HOTLINE (the game) and build/psp/HMBENCH (speed test). Run build_mac.sh first.
set -e; cd "$(dirname "$0")"; export PSPDEV=${PSPDEV:-$HOME/pspdev}; export PATH=$PSPDEV/bin:$PATH OPT=${1:--O2}; export OUT=build/obj_psp$OPT$COUNT; mkdir -p "$OUT"; SDK=$PSPDEV/psp/sdk; case $PSPDEV in *" "*) ln -sfn "$PSPDEV" build/pspdev; SDK=build/pspdev/psp/sdk;; esac      # the options below are split at spaces
if [ -z "$PY" ] && [ -x ../class09-psp/.venv/bin/python ]; then PY=../class09-psp/.venv/bin/python; else PY=${PY:-python3}; fi
new() { for f in "${@:2}"; do [ "$1" -nt "$f" ] || return 1; done; }      # is $1 newer than all it is made from?
mkdir -p data/psp
# EBOOT resources in data/psp: ICON0/PIC0/PIC1 (own copy; missing slots stay empty); fallback icon/background from tools/psp_icons.py
if [ ! -f data/psp/ICON0.PNG ] || [ ! -f data/psp/PIC1.PNG ]; then "$PY" tools/psp_icons.py data/psp; fi
[ -f data/lang/loc.bin ] || "$PY" tools/extract_languages.py >/dev/null 2>&1 || true
needx=0; new data/psp/tex.z tools/export_psp.py tools/art_hints.txt data/pack/meta.bin || needx=1
if [ -f data/pack/lang.bin ]; then [ -f data/psp/lang.z ] && [ data/psp/lang.z -nt data/pack/lang.bin ] || needx=1; elif [ -f data/psp/lang.z ]; then needx=1; fi
if [ -f data/pack/ach.bin ]; then [ -f data/psp/ach.z ] && [ data/psp/ach.z -nt data/pack/ach.bin ] || needx=1; elif [ -f data/psp/ach.z ]; then needx=1; fi
[ $needx = 0 ] || "$PY" tools/export_psp.py data/pack data/psp
new data/psp/sound.z tools/sounds.py || "$PY" tools/sounds.py data/gmx data/psp/sound.z
export F="-std=gnu++17 $OPT -G0 -fno-pic -fno-exceptions -fno-rtti -fno-threadsafe-statics -ffp-contract=off -fsingle-precision-constant -ffunction-sections -fdata-sections -w -Iruntime -Ibuild/gen -I$SDK/include ${COUNT:+-DGECOUNT}"
export CC=psp-g++; . ./one.sh
ls build/gen/*.cpp runtime/*.cpp | grep -v gfx_soft | xargs -P ${JOBS:-6} -n 1 bash -c 'case $0 in build/gen/*) F="$F -Os";; esac; cc1 "$0" $OUT/$(basename "$0" .cpp).o'      # the game's own code small: same speed, 1.1 MB less memory
O=$(ls build/gen/*.cpp runtime/*.cpp | grep -v gfx_soft | sed "s|.*/|$OUT/|;s/cpp\$/o/"); E=$OUT/hotline
awk -f tools/link.awk tools/hot.txt $SDK/lib/linkfile.prx > $E.ld
      # -u: the clock of the C library asks for this one last, after the tables of its library are closed; the table then held a wrong name, which only a real PSP minds
psp-g++ -G0 -o $E.elf $O -specs=$SDK/lib/prxspecs -Wl,-q,-T$E.ld,-Map,$E.map -Wl,-zmax-page-size=128 -Wl,--gc-sections -Wl,-u,sceUtilityGetSystemParamInt -L$SDK/lib -lpspdebug -lpspgu -lpspge -lpspdisplay -lpspctrl -lpspaudio -lpsprtc -lpspmp3 -lpsputility -lpsppower -lz -lm
psp-size $E.elf; psp-fixup-imports $E.elf 2>&1 | tee $E.imports; [ -s $E.imports ] && { echo "FAILED: import tables damaged (above): name the system function that comes too late with -Wl,-u, as sceUtilityGetSystemParamInt"; exit 1; }; psp-prxgen $E.elf $E.prx; "$PY" tools/pack_prx.py $E.prx $E.packed.prx; [ -z "$COUNT" ] || exit 0      # COUNT=1: a test build that counts what the chip paints, only in $OUT
app() {      # name, title, [assets]: ICON0, PIC0 and PIC1 from data/psp when present (other slots stay empty)
  mkdir -p "build/psp/$1"; mksfoex -d MEMSIZE=1 "$2" "$E.SFO"
  if [ "${3:-}" = assets ]; then
    local a=(); for f in ICON0.PNG; do if [ -f "data/psp/$f" ]; then a+=("data/psp/$f"); else a+=(NULL); fi; done; a+=(NULL)
    for f in PIC0.PNG PIC1.PNG; do if [ -f "data/psp/$f" ]; then a+=("data/psp/$f"); else a+=(NULL); fi; done; a+=(NULL)
    pack-pbp "build/psp/$1/EBOOT.PBP" "$E.SFO" "${a[@]}" "${PRX:-$E.prx}" NULL > /dev/null
  else
    pack-pbp "build/psp/$1/EBOOT.PBP" "$E.SFO" NULL NULL NULL NULL NULL "${PRX:-$E.prx}" NULL > /dev/null
  fi; }
app HOTLINE "Hotline Miami" assets; PRX=$E.packed.prx app HMPACKED "Hotline Miami (packed)" assets; app HMBENCH "Hotline speed test"; cp data/replays/metro.hmr build/psp/HMBENCH/; if [ -f build/run/chapters/c6.hmr ]; then app HMBENCH6 "Hotline speed test 6"; cp build/run/chapters/c6.hmr build/psp/HMBENCH6/metro.hmr; touch build/psp/HMBENCH6/{unlock,slowlog}; fi
mkdir -p build/psp/HOTLINE/data; rm -f build/psp/HOTLINE/data/{meta,rooms,tex,sound}.bin; cp data/psp/*.z build/psp/HOTLINE/data/; if [ -f data/music/songs.txt ]; then mkdir -p build/psp/HOTLINE/data/music; rsync -a --delete data/music/ build/psp/HOTLINE/data/music/; fi; ls -la build/psp/HOTLINE/EBOOT.PBP
