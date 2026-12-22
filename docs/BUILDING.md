# Building the port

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

    ./release.sh v1.2

It builds the game, packs the zip and publishes it. It refuses if the repository isn't private.

## Work on the port

| What | Where |
|---|---|
| The engine | `runtime/` |
| Translator and converters | `tools/`; our changes to the game's code are in `tools/project.py` |
| Tests | `./check_all.sh` (quick) and `./check_all.sh full`. They need PPSSPP in Applications |
| Plan, history and measurements | [PLAN.md](../PLAN.md), [RESULTS.md](../RESULTS.md), [PSP1000.md](../PSP1000.md) |
