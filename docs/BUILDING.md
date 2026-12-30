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
| Languages and their fonts | `HotlineMiami_GL.wad` from your own copy of the game, read by `tools/extract_languages.py` into `data/lang/` (`HOTLINE_WAD=folder-or-wad` to point at it; without it the port is English only) |
| Achievements | `tools/achievements.py` holds the 35 Steam achievement definitions, all nine localizations and their icon hashes; icons are read from the local Steam cache or downloaded once from Steam's public image CDN into the ignored `data/ach/` folder |
| PSP tools | pspdev, release v20261203. If that download is gone, the builder takes the copy in our release `toolchain` (needs `gh`, logged in) |
| Python packages, ffmpeg | downloaded if missing |

Language text comes from `GL/hotline_localization.bin` and the extended glyphs from the `_INT`/`_JP` fonts in the same WAD; the extracted `data/lang/` folder is ignored by git. To refresh it by hand:

    python3 tools/extract_languages.py "/path/to/hotline_miami" data/lang

`data/pack/lang.bin` and `data/psp/lang.z` hold the table and the font map. Button layouts and custom bindings are in `runtime/controls.h`, `runtime/layout.cpp` and `runtime/psp_main.cpp` (`controls.txt`/`controls.ini` next to the EBOOT). Achievements add `data/pack/ach.bin` / `data/psp/ach.z` and 36 extra pictures in the pack's font table (35 unlocked icons plus the shared locked icon); `runtime/ach.cpp` draws the page and pop-up, and unlocked bits and progress stats are kept in `achv.dat` inside `save.dat`.

## Make a new release

Commit and push, then:

    ./release.sh v1.2

It builds the game, packs the zip and publishes it. It refuses if the repository isn't private.

## Work on the port

| What | Where |
|---|---|
| The engine | `runtime/` |
| Translator and converters | `tools/`; our changes to the game's code are in `tools/project.py` |
| Tests | `./check_all.sh` (quick) and `./check_all.sh full`. They use `PPSSPPHeadless` when installed (no window, no sound), otherwise `PPSSPP_BIN` or PPSSPP in Applications |
| Plan, history and measurements | [PLAN.md](../PLAN.md), [RESULTS.md](../RESULTS.md), [PSP1000.md](../PSP1000.md) |
