<div align="center">

<img src="docs/title.png" width="720" alt="The title screen of the PSP version">

# Hotline Miami on the PSP

**The whole first game, running natively on a handheld from 2008.**<br>
Not an emulator, not a stream: the original game code, translated to C++, on a new engine written for the PSP.

`333 MHz CPU` · `64 MB memory` · `480 × 272 screen` · `60 steps a second`

[Screenshots](#screenshots) · [How it was built](#how-it-was-built) · [Making it fast](#making-it-fast) · [Is it faithful?](#is-it-faithful) · [Play](#play)

<img src="docs/gameplay.gif" width="720" alt="Gameplay: a floor cleared in nine seconds, ending in a combo">

<sub>Real speed, 20 pictures a second. The player is the bot that plays the chapters in the tests.</sub>

</div>

## What works

- **All 20 chapters**, with masks, weapons, combos, grades, bosses, the biker's story and the puzzle ending
- **Music and sound**: 22 songs and all effects
- **Made for the PSP's buttons**: three layouts, aiming with the buttons or the stick, buttons you can change, lock-on, optional aim assist, and PSP button prompts throughout the game
- **Nine languages**: English, French, Portuguese (Brazil), Spanish, Russian, German, Polish, Italian and Japanese, with the game's own text and fonts. Switch them in **Options → Language** with Left / Right or **L / R**; the choice is kept with your progress
- **Achievements**: all 35 Steam achievements triggered and stored locally with their progress stats, a localized **Achievements** page in the title menu with unlocked and locked icons, hidden entries and progress bars, and a slide-in pop-up with sound
- **Saves and sleep mode**: put the PSP to sleep in the middle of a level, and the game pauses when it wakes
- **Small**: 113 MB in total, nearly all of it music. The program and all other data take about 10 MB

## Screenshots

<table>
<tr><td><img src="docs/apartment.png" alt="Apartment after a fight"></td><td><img src="docs/club.png" alt="Night club dance floor with moving lights"></td></tr>
<tr><td><img src="docs/pink.png" alt="Pink and turquoise house"></td><td><img src="docs/combo.png" alt="Eight times combo"></td></tr>
<tr><td><img src="docs/showroom.png" alt="Showroom with a monster truck"></td><td><img src="docs/police.png" alt="Police headquarters"></td></tr>
<tr><td><img src="docs/pause.png" alt="Pause menu over a level"></td><td><img src="docs/credits.png" alt="Credits with the lava lamp background"></td></tr>
</table>

<sub>Taken from the PSP program running in the PPSSPP emulator, doubled in size.</sub>

## How it was built

The starting point is a [community conversion](https://github.com/Pi0h1/HotlineMiami.gmx) of the game as a GameMaker project. GameMaker can't build for the PSP, so everything between that project and the console had to be made:

```mermaid
flowchart LR
    A["GameMaker project<br>861 objects, 425 scripts<br>159 rooms"] --> B["Translator<br>(Python)"]
    A --> C["Converters<br>(Python)"]
    B --> D["90,000 lines<br>of C++"]
    C --> E["Packed graphics,<br>rooms and sound"]
    D --> F["PSP program"]
    G["New engine<br>(C++)"] --> F
    E --> H["Memory card"]
    F --> H
```

1. **Translate the code.** A Python program reads every script and event of the game and writes C++ that does the same, quirks of GameMaker's language included.
2. **Write a new engine.** It does what GameMaker did: rooms, objects, collisions, path finding, drawing, sound and saves. It has two versions: one draws with the PSP's graphics chip, the other runs on a Mac and serves as the reference.
3. **Convert the data.** Graphics are cut into pieces, sorted into sheets with small palettes and packed, so a level's art fits into the PSP's memory.
4. **Test on the real thing.** Builds went onto a PSP-3000 by memory card, and its logs came back. That found what no emulator shows, such as a crash at the start and a title screen that was too much for the graphics chip.

One command does all of it, from the GameMaker project to a folder for the memory card, in about a minute.

## Making it fast

The game was made for PCs. At 60 steps a second, the PSP has **16.7 ms** for everything. The rule was that nothing may change how the game plays or looks: no slower enemies, no simpler collisions, no missing effects.

| What | Before | After | How |
|---|---:|---:|---|
| Thinking of 30 enemies ¹ | 6.4 ms | 0.17 ms | Work out in advance where an enemy fits, instead of testing every step of a line of sight |
| Draw calls for a full floor ¹ | 2,400+ | 10–80 | Sort the art so that neighbouring things share a texture |
| Dance floor level ² | 11.6 ms | 7.8 ms | Draw all tiles, then all lights, in the order that gives the same picture |
| Opening the pause menu ² | 17.6 ms | 6.9 ms | Let the graphics chip copy the screen while the game goes on |
| Credits, graphics chip ² | 19.7 ms | 14.3 ms | Draw only where letters and lights show something |

<sub>¹ From a test program, timed on a PSP-3000. ² Estimated with a model of the PSP that was compared with the real console.</sub>

The music is decoded by the PSP's second processor, the Media Engine, so it takes next to nothing from the game.

## Is it faithful?

That is checked by machine. `./check_all.sh full` runs 22 checks in about seven minutes:

- **Same game:** recordings of all 20 chapters are played on the Mac and in the PSP program. Every 60 steps the complete state of the game must be identical.
- **Same picture:** 164 pictures from 44 rooms are compared between the two, with a small tolerance for rounding.
- **Same code:** thousands of pieces of the translated code run side by side with a separate interpreter of the original scripts, and the results are compared.
- **Nothing breaks:** a bot presses buttons at random in all 159 rooms, and 21 button scripts go through menus, saving, sleep and quitting.

## Where it stands

| Console | State |
|---|---|
| **PSP-3000** | Earlier builds ran on the real console from the menu into chapter 2, smoothly but for a few dropped pictures. The newest version, and waking from sleep, have only been tested in the emulator so far |
| **PSP-1000** | Half the memory. Built in and passes the tests in the emulator, not yet tried on a real one |

Left out: online Steam features, leaderboards, and the project's bonus and community rooms.

## Play

1. Download the zip from the latest [release](../../releases/latest).
2. Copy its `PSP` folder onto the memory card. Your saves stay.
3. Start Hotline Miami under Game > Memory Stick. The PSP needs custom firmware.

To build it yourself, see [docs/BUILDING.md](docs/BUILDING.md). The whole story with every measurement is in [RESULTS.md](RESULTS.md), the plan in [PLAN.md](PLAN.md).

## Credits

Hotline Miami was made by Jonatan Söderström and Dennis Wedin (Dennaton Games) and published by Devolver Digital. This is an unofficial fan project, not connected to either of them. The game, its art and its music belong to their owners.

### Permissions & Legal Notice

The GameMaker version of this project was developed with informal permission from the original game's developer. This project builds exclusively upon that permitted version and is intended for non-commercial use only. No monetization, paid distribution, or commercial exploitation is involved. We respect the original developer's work and intellectual property, and this project is provided as a community-driven, non-commercial adaptation. If you like what you see, [buy the game](https://store.steampowered.com/app/219150/Hotline_Miami/).
