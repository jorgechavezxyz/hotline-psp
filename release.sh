#!/bin/bash
# release.sh VERSION [work folder]: builds the game with make_port.command, packs it for the memory card and puts it into the releases of this repository, e.g. ./release.sh v1.0
# Only into a private repository: the zip is the whole game. Needs the gh program, logged in. NOTES=file: text of the release. ZIP=only stops after packing
set -e; cd "$(dirname "$0")"; V="${1:?version missing, e.g. v1.0}"; W="${2:-$HOME/HotlineMiamiPSP}"; ONLY="$ZIP"; unset ZIP; Z="$W/HotlineMiami-PSP-$V.zip"
[ -z "$(git status --porcelain)" ] || { echo "There are changes that are not committed."; exit 1; }
CARD=no ./make_port.command "$W"
P="$W/pack"; rm -rf "$P"; mkdir -p "$P/PSP/GAME"; rsync -a --exclude '._*' --exclude .DS_Store "$W/PSP/GAME/HOTLINE" "$P/PSP/GAME/"; cp INSTALL.txt "$P/"
rm -f "$Z"; (cd "$P" && COPYFILE_DISABLE=1 zip -qrX "$Z" INSTALL.txt PSP); rm -rf "$P"; unzip -tq "$Z"; (cd "$W" && shasum -a 256 "$(basename "$Z")" | tee "$Z.sha256")
[ "$ONLY" = only ] && exit 0      # not $ZIP: the zip program takes that for its own options
private() { [ "$(gh repo view --json visibility --jq .visibility)" = PRIVATE ]; }
private || { echo "STOPPED: this repository is not private."; exit 1; }
[ "$(git rev-parse HEAD)" = "$(git rev-parse '@{u}')" ] || { echo "Push first: the release belongs to a commit on GitHub."; exit 1; }
N=(--generate-notes); [ -z "$NOTES" ] || N=(--notes-file "$NOTES"); gh release create "$V" "$Z" "$Z.sha256" --title "Hotline Miami for the PSP $V" --target "$(git rev-parse HEAD)" "${N[@]}"
