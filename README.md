# Hotline Miami for the PSP

A native port of Hotline Miami for the PSP-3000. It is written to run on the PSP-1000 too, but that has only been tried in an emulator.

This repository holds the whole game: its source, pictures and music. Keep it private and don't pass on the builds.

## Just play

1. Download the zip from the latest [release](../../releases/latest).
2. Copy its `PSP` folder onto the memory card. Your saves stay.
3. Start Hotline Miami under Game > Memory Stick. The PSP needs custom firmware.

## Build it yourself (on a Mac)

Double-click `make_port.command`, or run it in Terminal:

    ./make_port.command

It takes the GameMaker source from `data/gmx`, downloads the tools that are missing, converts everything, tests it and builds the PSP version. The result is `~/HotlineMiamiPSP/PSP/GAME/HOTLINE`. The first run takes a minute or two on a fast connection; later runs take seconds.

If a memory card with a `PSP/GAME` folder is in the Mac, the builder offers to copy the game there and checks every file.

| Setting | Effect |
|---|---|
| `./make_port.command FOLDER` | work in another folder |
| `CARD="/Volumes/NAME"` | copy to that card without asking |
| `CARD=no` | never ask about a card |
| `PSPDEV=FOLDER` | use the PSP tools in that folder |

If it stops, the last line says why, and `~/HotlineMiamiPSP/log.txt` has the details. Run it again to go on from there. If macOS won't open the file with a double-click, run it in Terminal. Deleting `~/HotlineMiamiPSP` starts from scratch.

## Where things come from

| What | Where |
|---|---|
| Game source, pictures, music | `data/gmx`, from Pi0h1/HotlineMiami.gmx, commit d7dc510. If the folder is missing or changed, the builder downloads it from there |
| PSP tools | pspdev, release v20261203. If that download is gone, the builder takes the copy in our release `toolchain` (needs `gh`, logged in) |
| Python packages, ffmpeg | downloaded if missing |

## Make a new release

Commit and push, then:

    ./release.sh v1.1

It builds the game, packs the zip and publishes it. It refuses if the repository isn't private.

## Work on the port

| What | Where |
|---|---|
| The engine | `runtime/` |
| Translator and converters | `tools/`; our changes to the game's code are in `tools/project.py` |
| Tests | `./check_all.sh` (quick) and `./check_all.sh full`. They need PPSSPP in Applications |
| Plan, history and measurements | `PLAN.md`, `RESULTS.md`, `PSP1000.md` |
