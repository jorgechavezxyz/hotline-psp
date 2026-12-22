#!/bin/bash
# Build build/psp/PSP/GAME/HMAITEST. Needs ~/pspdev and data/rmHighballer.hai.
set -e; cd "$(dirname "$0")"; export PSPDEV=${PSPDEV:-$HOME/pspdev}; export PATH=$PSPDEV/bin:$PATH
B=build/obj; T=third_party; mkdir -p $B/kernel; SDK=$PSPDEV/psp/sdk
psp-build-exports -b $T/me-mist/kernel/exports.exp > $B/kernel/exports.c
psp-gcc -fsingle-precision-constant -Os -G0 -I$SDK/include -I$T -I$T/me-mist -o $B/kernel/kcall.elf $T/me-mist/kernel/kcall-prx.c $B/kernel/exports.c -nostartfiles -Wl,-q -Wl,-T$SDK/lib/linkfile.prx -Wl,-zmax-page-size=128 -Wl,--strip-all -L$SDK/lib -lpspkernel
psp-prxgen $B/kernel/kcall.elf $B/kernel/kcall.prx; psp-fixup-imports $B/kernel/kcall.prx || true
(cd $B/kernel && xxd -i kcall.prx | sed -e 's/kcall_prx/embedded_kcall/g' > embedded.c)
ROOT=$PWD; (cd $B && psp-build-exports -s "$ROOT/$T/me-mist/kernel/exports.exp")   # writes kcall.S
I="-I$SDK/include -I$T -I$T/me-core-mapper -D_PSP_FW_VERSION=661"; O=()
for f in $T/me-mist/me-mist.c $T/me-mist/me-mist-utils.c $T/me-mist/me-mist-kcall.c $T/me-core-mapper/me-core-mapping.c $B/kernel/embedded.c $B/kcall.S; do o=$B/$(basename "$f").o; psp-gcc -Os -G0 -fno-pic $I -c "$f" -o $o; O+=($o); done
for f in ai me_psp psp_main draw floor_main; do psp-g++ -std=gnu++17 -O2 -G0 -fno-pic -fno-exceptions -fno-rtti -ffp-contract=off -Wall -Wno-misleading-indentation $I -c src/$f.cpp -o $B/$f.o & P="$P $!"; done
for p in $P; do wait $p; done
app(){ # app <folder> <title> <objects...>
  N=$1; TT=$2; shift 2; D=build/psp/PSP/GAME/$N; mkdir -p $D
  psp-g++ -G0 -o $B/$N.elf "${O[@]}" "$@" -specs=$SDK/lib/prxspecs -Wl,-q,-T$SDK/lib/linkfile.prx -Wl,-zmax-page-size=128 -L$SDK/lib -lpspdebug -lpspgu -lpspdisplay -lpspge -lpspctrl -lpsppower -lm
  psp-fixup-imports $B/$N.elf; psp-prxgen $B/$N.elf $B/$N.prx; mksfoex -d MEMSIZE=1 "$TT" $B/$N.SFO; pack-pbp $D/EBOOT.PBP $B/$N.SFO NULL NULL NULL NULL NULL $B/$N.prx NULL > /dev/null; }
app HMAITEST "Hotline AI Speed Test" $B/ai.o $B/me_psp.o $B/psp_main.o; cp data/rmHighballer.hai $D/room0.hai; cp data/rmPoliceHQFloor3.hai $D/room1.hai
app HMFLOOR "Hotline Full Floor Test" $B/ai.o $B/me_psp.o $B/draw.o $B/floor_main.o; for r in rmHighballer rmHouse3Basement; do cp data/$r.hai data/$r.hds $D/; done
ls -la $D
