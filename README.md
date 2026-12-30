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
- **Made for the PSP's buttons**: three built-in layouts — **Classic** (the original bindings), **Modern** (the PSP demo preset: the analog stick walks and the D-pad aims) and **D-Pad** (the same bindings with the D-pad walking and the analog stick aiming) — plus saved custom presets, an in-game binding editor, PSP system-keyboard renaming, aiming with buttons or the stick, lock-on, optional aim assist, PSP button prompts throughout the game, and custom bindings in a text file
- **Nine languages**: English, French, Portuguese (Brazil), Spanish, Russian, German, Polish, Italian and Japanese, with the game's own text and fonts. Switch them in **Options → Language** with Left / Right or **L / R**; the choice is kept with your progress
- **Achievements**: all 35 Steam achievements triggered and stored locally with their progress stats, a localized **Achievements** page in the title menu with unlocked and locked icons, hidden entries and progress bars, and a slide-in pop-up with sound
- **Saves and sleep mode**: put the PSP to sleep in the middle of a level, and the game pauses when it wakes
- **Small**: 113 MB in total, nearly all of it music. The program and all other data take about 10 MB

## Controls and languages

From the title menu, **Options** opens **Controls**, **Volume** and **Language**. On the **Controls** page, Left / Right cycle presets, Up / Down chooses what aims (buttons or stick), Cross toggles aim assist, Square opens the in-game binding editor, Triangle copies the current bindings into a new custom preset and opens the PSP system keyboard to name it, R renames the current custom preset through the system keyboard, Select deletes the selected custom preset (press it twice to confirm), and Circle goes back. On the **Language** page, Left / Right or L / R switch the language, and Circle or Cross returns to Options. In the editor, Up / Down pick an action, Left / Right pick a button, Cross toggles that button on the action, Square clears the action, Triangle creates a new custom preset and opens the keyboard, R renames the current custom preset, Select resets the preset to its base layout defaults, and Circle returns. Custom presets, their names and edited bindings are kept with your progress.

- **Presets**:
  - **Modern** (the default on a new PSP, the main preset of the PSP demo): the **analog stick** walks in any direction and the **D-pad** aims; **R** attacks; **L** picks up and throws; **Cross** executes and interacts; **Circle** skips dialogue; **Square** holds the aim while moving (and looks ahead while standing); **Triangle** toggles the original gamepad-style lock-on (the enemy nearest the cursor); **Start** opens the pause menu. Optional aim assist can be switched on or off on the Controls page.
  - **Classic**: the original scheme — the **face buttons** aim, the **analog stick** walks, **R** attacks, **L** picks up and throws, **D-pad up** locks on (held), **down** finishes, **left** looks ahead. With aim set to the stick, the **analog stick** aims at any angle and the face buttons walk.
  - **D-Pad**: the same Modern bindings, with the **D-pad** walking in any direction and the **analog stick** aiming, for players who prefer the D-pad or have a drifting stick. Up / Down on Controls swaps the stick and D-pad roles for Modern and D-Pad too.

- **`controls.txt`** (or **`controls.ini`**) next to `EBOOT.PBP` remaps buttons, one setting per line; `#` starts a note. Several buttons can share an action with `+` or `,`. Example for lock-on on Triangle in any layout:

  ```
  layout dpad
  lock triangle
  # lock up+triangle
  # fire r
  # pick l
  # finish down
  # aim_up triangle
  # aim_down cross
  # aim_left square
  # aim_right circle
  ```

  Actions: `lock`, `fire` (`attack`, `shoot`), `pick` (`throw`, `grab`, `use`), `finish` (`execute`), `look`, `skip`, `aim_up`, `aim_down`, `aim_left`, `aim_right`. Buttons: `up`, `down`, `left`, `right`, `l`, `r`, `triangle`, `circle`, `cross` (`x`), `square`, `select`, `start`, `none`. The numeric tuning settings of `runtime/controls.h` (`assist`, `nub`, `wait`, `snap`, `keep`, `finish`, `hold`, `lock`, `full`, `swap`, `aimstick`, `dead`, `rest`) work too, `layout` accepts `classic`, `modern` or `dpad`, and `language` accepts a code or name (`ru`, `russian`, …).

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
