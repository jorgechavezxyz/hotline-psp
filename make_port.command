#!/bin/bash
# make_port.command [work folder]: builds Hotline Miami for the PSP from the public GameMaker source, on a Mac. For personal use only: never pass on the result, it is the whole game.
# Double-click it, or run it in Terminal. Default work folder: ~/HotlineMiamiPSP. The game's source is in this repository (data/gmx); the PSP tools are downloaded if they are missing. It converts, builds, tests, and leaves PSP/GAME/HOTLINE there.
# Running it again only does what is missing or has changed. Options (environment): PSPDEV=folder of the PSP tools, CARD="/Volumes/name" copies to that card without asking, CARD=no never asks.
set -o pipefail; HERE="$(cd "$(dirname "$0")" && pwd)"; W="${1:-$HOME/HotlineMiamiPSP}"; mkdir -p "$W" && W="$(cd "$W" && pwd)" || exit 1
SHA=d7dc51008f3cfe7e9dcf4def6b7b9e809a0a9362; REPO=https://github.com/Pi0h1/HotlineMiami.gmx; SUB='Source/GameMaker Studio 1.4'      # exactly the version the port was made and tested with
TOOLS=v20261203                                                                                                                       # release of github.com/pspdev/pspdev, with its checksums
case "$(uname -s) $(uname -m)" in 'Darwin arm64') TF=pspdev-macos-latest-arm64.tar.gz TS=30d5f148849959d7dfe5bb72846c3b3449fca2ee1cfd7a8af911dfec05fb5d0a;; 'Darwin x86_64') TF=pspdev-macos-15-intel-x86_64.tar.gz TS=f8fef383aecb7a15992964763dfd5ed039a580c34699860f2e5a3d440bb64182;; *) echo "This builder only runs on a Mac."; exit 1;; esac
D="$W/downloads"; B="$W/build"; L="$W/log.txt"; mkdir -p "$D" "$B" "$W/bin"; : > "$L"; T0=$(date +%s)
say() { printf '%s\n' "$*" | tee -a "$L"; }
die() { say ""; say "STOPPED: $*"; say "Details: $L. Run this again to go on from here."; exit 1; }
run() { local n="$1" t=$(date +%s); shift; printf '\n==== %s\n' "$n" >> "$L"; printf '  %-46s' "$n"; if "$@" >> "$L" 2>&1; then echo "done, $(($(date +%s)-t)) s"; else echo "FAILED"; tail -5 "$L" | sed 's/^/    /'; return 1; fi; }
mkdir "$W/lock" 2>/dev/null || { p=$(cat "$W/lock/pid" 2>/dev/null); [ -n "$p" ] && kill -0 "$p" 2>/dev/null && { echo "The builder is already running in $W."; exit 1; }; }; echo $$ > "$W/lock/pid"; trap 'rm -rf "$W/lock"' EXIT
say "Hotline Miami for the PSP, in $W"

# our own copy of a download, in the release "toolchain" of the repository this folder was cloned from: needs the gh program, logged in
own() { local r; r=$(git -C "$HERE" remote get-url origin 2> /dev/null) && command -v gh > /dev/null && gh release download toolchain -R "$r" -p "$1" -D "$D" --clobber; }

# ---- what the Mac needs
say "1. Tools"
xcode-select -p > /dev/null 2>&1 || { xcode-select --install; die "Apple's command line tools are missing. Install them in the window that just opened."; }
[ "$(df -g "$W" | awk 'NR==2{print $4}')" -ge 3 ] || die "Less than 3 GB free on this disk."
PATH="$W/bin:$PATH:/opt/homebrew/bin:/usr/local/bin"; export PSPDEV="${PSPDEV:-$HOME/pspdev}"
getpsp() { local f="$D/$TF" ok="shasum -a 256 -c -"; good() { echo "$TS  $f" | $ok; }
  good || { curl -fL --retry 3 -C - -o "$f" "https://github.com/pspdev/pspdev/releases/download/$TOOLS/$TF"; good; } || { rm -f "$f"; own "$TF"; good; } || { rm -f "$f"; return 1; }
  rm -rf "$D/unpack"; mkdir "$D/unpack" && tar -xzf "$f" -C "$D/unpack" && rm -rf "$W/pspdev" && mv "$D/unpack/pspdev" "$W/pspdev" && rm -rf "$D/unpack" "$f"; }
[ -x "$PSPDEV/bin/psp-g++" ] || { PSPDEV="$W/pspdev"; [ -x "$PSPDEV/bin/psp-g++" ] || run "Downloading the PSP tools (160 MB)" getpsp || die "The PSP tools could not be downloaded."; }
libs() { { otool -L "$PSPDEV/bin/psp-g++" "$PSPDEV/bin/psp-ld"; find -L "$PSPDEV/libexec" -name cc1plus -exec otool -L {} +; } | awk '/homebrew|\/usr\/local\/opt/{print $1}' | sort -u | while read -r f; do [ -f "$f" ] || echo "$f" | sed 's#.*/opt/\([^/]*\)/.*#\1#'; done | sort -u; }
M=$(libs); [ -z "$M" ] || { command -v brew > /dev/null || die "The PSP tools need Homebrew (https://brew.sh) for: $(echo $M). Install Homebrew first."; run "Installing $(echo $M)" brew install $M || die "Homebrew could not install $(echo $M)."; }
echo 'int main(){}' > "$W/bin/t.cpp"; "$PSPDEV/bin/psp-g++" -c "$W/bin/t.cpp" -o "$W/bin/t.o" >> "$L" 2>&1 || die "The PSP compiler in $PSPDEV does not start."; rm -f "$W/bin/t.cpp" "$W/bin/t.o"
export PY="$W/python/bin/python"
getpy() { rm -rf "$W/python"; python3 -m venv "$W/python" && { "$PY" -m pip install --disable-pip-version-check numpy==2.0.2 pillow==11.3.0 || "$PY" -m pip install --disable-pip-version-check numpy pillow; }; }
"$PY" -c 'import numpy,PIL' 2> /dev/null || run "Setting up Python" getpy || die "Python could not be set up."
mp3() { command -v ffmpeg > /dev/null && ffmpeg -hide_banner -encoders 2> /dev/null | grep -q libmp3lame; }
getff() { "$PY" -m pip install --disable-pip-version-check imageio-ffmpeg && ln -sf "$("$PY" -c 'import imageio_ffmpeg as f;print(f.get_ffmpeg_exe())')" "$W/bin/ffmpeg"; }
mp3 || { run "Downloading the music converter" getff && mp3; } || die "No ffmpeg that can write MP3."

# ---- the game's source
say "2. Game source"
G="$D/source"; S="$HERE/data/gmx"      # the copy in this repository; without it the same version from where it was published
here() { [ "$(ls "$S/objects" 2> /dev/null | wc -l)" -eq 861 ] && [ "$(cd "$S" && find . -type f ! -name .DS_Store ! -path './Configs/*' -print0 | LC_ALL=C sort -z | xargs -0 shasum -a 256 | shasum -a 256 | cut -c1-64)" = "$(cat "$HERE/tools/source.sha256")" ]; }
intact() { [ "$(git -C "$G" rev-parse HEAD 2> /dev/null)" = $SHA ] && [ -z "$(git -C "$G" status --porcelain 2>&1)" ] && [ "$(ls "$G/$SUB/objects" 2> /dev/null | wc -l)" -eq 861 ]; }
getsrc() { [ -d "$G/.git" ] || git init -q "$G"; git -C "$G" config core.autocrlf false; git -C "$G" config remote.origin.url $REPO; git -C "$G" config remote.origin.promisor true; git -C "$G" config remote.origin.partialclonefilter blob:none      # only the folders we need: 200 MB instead of 600
  printf '%s\n' "/$SUB/" "!/$SUB/datafiles/*" "/$SUB/datafiles/*.ogg" "!/$SUB/Configs/" | git -C "$G" sparse-checkout set --no-cone --stdin
  local k; for k in 1 2 3; do git -C "$G" fetch -q --depth 1 --filter=blob:none origin $SHA && git -C "$G" checkout -q -f --detach $SHA && intact && return 0; echo "try $k failed"; sleep 3; done; return 1; }
if run "Checking the copy in this folder" here; then :; else say "  It is missing or was changed, so the original is used."; intact || run "Downloading from GitHub (about 200 MB)" getsrc || die "The source could not be downloaded from $REPO, or it is not the version this port was made with."; S="$G/$SUB"; fi

# ---- convert and build, in a copy of the port's own code
say "3. Converting and building"
rsync -a --delete "$HERE/runtime" "$HERE/tools" "$HERE/tests" "$B/" --exclude __pycache__ --exclude gm7 && rsync -a "$HERE"/{build_mac,build_psp,one}.sh "$B/" && mkdir -p "$B/data/replays" && rsync -a "$HERE/data/replays/metro.hmr" "$B/data/replays/" && ln -sfn "$S" "$B/data/gmx" || die "The port's code could not be copied."
cd "$B" || exit 1; export SDL_AUDIODRIVER=dummy JOBS="${JOBS:-$(sysctl -n hw.perflevel0.logicalcpu 2> /dev/null || sysctl -n hw.ncpu)}"
mkdir -p data/lang; if [ -f "$HERE/data/lang/loc.bin" ]; then rsync -a "$HERE/data/lang/" data/lang/; elif "$PY" tools/extract_languages.py data/lang >>"$L" 2>&1; then say "  Languages extracted from the game files"; else say "  Languages: HotlineMiami_GL.wad not found (English only; set HOTLINE_WAD to extract)"; fi
[ -d "$HERE/data/ach" ] && rsync -a "$HERE/data/ach/" data/ach/
key() { { echo $SHA; cat "$@"; } | shasum -a 256 | cut -c1-16; }; fresh() { [ "$(cat "$B/data/.$1" 2> /dev/null)" = "$2" ]; }; mark() { echo "$2" > "$B/data/.$1"; }      # done before with the same tools and source?
LK=""; [ -f data/lang/loc.bin ] && LK="data/lang/loc.bin data/lang/fonts.json"
KA=$(key tools/{project,gml,psp_art,export_pack,export_psp,extract_languages,achievements}.py tools/art_hints.txt $LK); KS=$(key tools/{sounds,project,gml}.py); KM=$(key tools/music.py)
music() { rm -rf data/music; "$PY" tools/music.py data/gmx/datafiles data/music && [ "$(wc -l < data/music/songs.txt)" -eq 22 ] && mark music $KM; }
sounds() { rm -f data/psp/sound.{bin,z}; "$PY" tools/sounds.py data/gmx data/psp/sound.z && mark sound $KS; }
art() { rm -rf data/pack; "$PY" tools/export_pack.py data/gmx data/pack && rm -f data/psp/{meta,rooms,tex}.z && "$PY" tools/export_psp.py data/pack data/psp && mark art $KA; }
mkdir -p data/psp; P=()
fresh music $KM || { run "Music" music > "$W/bin/o.music" & P+=($!); }
fresh sound $KS || { run "Sound effects" sounds > "$W/bin/o.sound" & P+=($!); }
fresh art $KA || { run "Pictures and rooms" art > "$W/bin/o.art" & P+=($!); }
F=0; for p in ${P[@]+"${P[@]}"}; do wait $p || F=1; done; cat "$W"/bin/o.* 2> /dev/null; rm -f "$W"/bin/o.*; [ $F = 0 ] || die "The game's files could not be converted."
run "Translating the game's code, test version" ./build_mac.sh data/gmx || die "The test version could not be built."
same() { local r; r=$(build/hm data/pack --fast --replay data/replays/metro.hmr | tail -1); echo "$r"; [[ "$r" == *" 0 of "*" checksums differ"* ]]; }
run "Test: replaying chapters 1 and 2" same || die "The game does not behave like the tested port."
icon() { mkdir -p build/icon && printf '260 shot title\n261 end\n' > build/icon/s.txt && build/hm data/pack --fast --out build/icon --script build/icon/s.txt && "$PY" tools/psp_icons.py build/icon/title.ppm data/psp; }
run "Menu icon" icon || die "The menu icon could not be made."
run "PSP version" ./build_psp.sh || die "The PSP version could not be built."
O="$W/PSP/GAME/HOTLINE"; mkdir -p "$O" && rsync -a --delete build/psp/HOTLINE/ "$O/" && rsync -a --delete build/psp/HMPACKED/ "$W/PSP/GAME/HMPACKED/" && [ -s "$O/EBOOT.PBP" ] && [ "$(ls "$O/data/music"/*.mp3 | wc -l)" -eq 22 ] && ls "$O"/data/{meta,rooms,tex,sound}.z >> "$L" || die "The finished folder is not complete."
say ""; say "Ready after $(($(date +%s)-T0)) s: $O ($(du -sh "$O" | cut -f1 | tr -d ' '))"

# ---- memory card
card() { local c="$1/PSP/GAME/HOTLINE"; mkdir -p "$c" "$1/PSP/GAME/HMPACKED" && rsync -rt --modify-window=2 "$O/" "$c/" && cp "$W/PSP/GAME/HMPACKED/EBOOT.PBP" "$1/PSP/GAME/HMPACKED/" && cmp "$W/PSP/GAME/HMPACKED/EBOOT.PBP" "$1/PSP/GAME/HMPACKED/EBOOT.PBP" && rm -f "$c"/data/{meta,rooms,tex,sound}.bin && (cd "$O" && find . -type f -print0 | while IFS= read -r -d '' f; do cmp "$f" "$c/$f" || exit 1; done) && sync; }      # save.dat on the card stays; the .bin files are from old versions
if [ "$CARD" != no ]; then
  [ -n "$CARD" ] || for v in /Volumes/*; do [ -d "$v/PSP/GAME" ] && [ ! -L "$v" ] && { [ -t 0 ] && read -r -p "Copy it to the memory card \"${v##*/}\"? [y/N] " a && [[ "$a" == [yY]* ]] && CARD="$v"; break; }; done
  if [ -n "$CARD" ]; then [ -d "$CARD" ] || die "There is no card at $CARD."; run "Copying to ${CARD##*/} and checking" card "$CARD" || die "The copy on the card is not complete."; say "Eject the card in Finder before you take it out."
  else say "To play: copy the PSP folder in $W to the memory card, then start Hotline Miami under Game > Memory Stick."; fi
fi
