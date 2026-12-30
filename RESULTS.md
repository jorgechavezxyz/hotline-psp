# Phase 0 results: speed tests on the PSP-3000

Moved out of PLAN.md on 2026-12-20. Raw logs and screenshots are in spike/results/.

## Phase 0 in detail: enemy AI first

Build order:
1. Mac: export rmHighballer's walls, doors, glass, furniture and enemies. Write the original sight check and the
   grid version, then compare them on thousands of positions in every room. Mismatches must be explained or fixed.
2. PSP benchmark, AI only: 5, 10, 18 and 30 enemies. Modes: original method, grid on main CPU, grid on ME.
   Include the worst case: a bullet hit making every enemy check sight in one step.
3. Add tiles, walls, sprites and blood to the same program for the full speed gate.

AI fixes: grid sight with early stop; wall-type tags instead of switching `solid`; nearby-object lookup;
dropped-weapon list; capped path requests per step. Shared distance map only if paths are still too slow.

Where to test: PPSSPP for crashes, visuals and matching results. PSP-3000 for every speed number, at 333 MHz,
logged to a file on the memory stick (average, worst and 99th-percentile step time).

### AI test (spike/)

- Sight now uses a precomputed map of every position where the 16x16 enemy box touches something, not a coarse grid.
  Compared with the script logic at 9.54 million random positions in all 159 rooms: 0 mismatches. 67 room simulations
  match step for step (`spike/check.sh`). "Original" means our reading of the scripts with whole-pixel positions; it has
  not been compared with the real PC game.
- PPSSPP (not valid for speed): 16 of 16 main-CPU runs give the same results as the Mac. Its Media Engine part cannot run
  there, so that code is untested until it runs on the PSP.
- Paths: each room's connected open areas are labelled in advance, so an unreachable goal is refused at once instead of
  searching the whole floor (rmPoliceHQFloor3 did this every step). 477,000 random paths in 159 rooms: identical to before.
  Labels must be rebuilt when a door, wall or window changes the path grid.
- Media Engine mode answers "can this enemy reach the player" on the main CPU at once, so only the path itself arrives a
  step late. Repeat sight checks within one step reuse the first answer.
- The 12 ms peak at step 0 of the all-alert runs is the test waking everyone together, not normal play.
- Left out of the test: sprites, bullets, sound, swinging doors, unarmed enemies, dogs. A* replaces GameMaker's path search.
- Build: `spike/build_psp.sh` -> spike/build/psp/PSP/GAME/HMAITEST

### PSP-3000 results, run 1 (spike/results/psp3000_ai_test_1.log)

- Main CPU, 30 enemies in rmHighballer: original 6.36 ms average, 57.8 ms 99%, 85.7 ms worst; new 0.17 / 1.02 / 2.06 ms.
  All 32 main-CPU runs match the Mac.
- All 30 forced alert: 21.9 -> 0.67 ms average. Worst new step 17.6 ms is step 0, where the test wakes everyone at once.
- Real PSP is about 1.6x slower than PPSSPP reported for this code.
- Media Engine works on the PSP-3000 through MIST: same speed as the main CPU for this work, about 40 us per hand-off.
- Decision: enemy AI stays on the main CPU. Keep the Media Engine for bigger jobs (sound, large batches).
- 8 rmHighballer Media Engine runs differed: path results were 772 bytes, and the PSP ignores cache invalidates that are not
  whole 64-byte lines. Fixed with alignas(64) plus a compile-time check and confirmed on the PSP in floor run 1.

### Full-floor drawing test (spike/, HMFLOOR)

- `tools/export_scene.py` exports a room's art; `spike/src/draw.cpp` draws it; `tools/check_shots.py` compares pictures with a
  Mac reference made straight from the project files. Static rooms: 0 visibly different pixels in PPSSPP (4 views, 2 rooms).
- Floor tiles are merged into 256x256 blocks. Sprites share one 256-colour palette (no colour loss), and shadows and glows use
  the same blend state, so a frame needs about 10-80 draw calls instead of 2,400-3,500.
- Settled blood and bodies are stamped once into a room-sized layer, as the original does with surfaces (1x here, 2x there).
- Shows 480x272 room pixels. rmHighballer's own view is 453x255, most rooms use 480x270.
- Left out: real combat, HUD and text, screen fades, sound, dogs, swinging doors. Three effects in rmHouse3Basement are
  not drawn (objShadowV, objSpotlight, objToken).
- `spike/run_ppsspp.sh HMFLOOR floor_test.log 60 pictures` captures the comparison pictures.

### PSP-3000 floor results, run 1 (spike/results/floor1/)

- Total per step (CPU and graphics one after the other), 18 enemies: 13.5 ms rmHouse3Basement, 13.0 ms rmHighballer.
  30 enemies, a kill every 10 steps: 15.6 / 14.9 ms average, 19.3 / 18.1 ms 99%, 108 / 88 of 600 steps late.
- Game code plus draw preparation is only 0.8-1.8 ms on average. The rest is the graphics chip.
- WRONG ASSUMPTION: 256x256 floor blocks are slow. One draw per 16x16 tile, with blood as separate sprites, took 6.6 / 8.1 ms
  against 12.6 / 12.1 ms. Suspected cause: texture cache misses on large quads and on the unswizzled blood layer.
- 16-bit colour saves only about 1 ms: stay with 32-bit.
- Live demo (18 enemies, 60 fps lock): 2 missed of 1,200. PSP pictures: 0 visibly different pixels against the reference.
- Media Engine hand-off fix confirmed on hardware: 0 of 8 runs wrong.
- Run 2 (on the card) draws floor and blood in 16/32/64 px cells, skips empty ones, and times each part separately.

### PSP-3000 floor results, run 2 (spike/results/floor2/): speed gate PASSED

- 32 px cells: 18 enemies 6.1 / 5.8 ms average, 7.1 / 6.5 ms 99%, 0 late. 30 enemies with constant kills 8.4 / 8.3 ms average,
  9.8 / 10.1 ms 99%, 0 / 1 late of 600. (rmHouse3Basement / rmHighballer; CPU and graphics one after the other.)
- 256 px blocks repeated run 1 (13.6 / 13.0 ms), so the gain comes from the cells. 32 and 64 px are about equal, 16 px is slower.
- Decision: 32 px cells, 32-bit colour.
- Graphics cost, rmHighballer massacre: background 0.6, floor +0.8, blood layer +2.8, sprites +2.1 ms. The blood layer is the
  largest and is unswizzled, so it is the first place to look if time gets short.
- One step per rmHighballer massacre run reaches ~22 ms. Likely step 0 (all enemies path at once, 1,000 marks settle);
  the log does not record which step.
- Live massacre demo at 60 fps: 1 missed frame of 1,200.
- NOT covered: translated game scripts, HUD, text, fades, sound, streaming.

# Phase 1 results

## Step 1: translator (2026-12-20)

| Check | Result |
|---|---|
| Pieces translated | 4,805 of 4,805 (events with several code actions now count as one; phase 0 counted 4,895) |
| Compiles | Mac about 10 s, PSP about 10 s, no errors |
| Code size on the PSP (-Os) | 2.03 MB |
| C++ against a separate GML interpreter, 24 random states each | 115,320 runs, 0 differences |
| Statements reached by those runs | 36,482 of 41,759 (87%) |
| Our own sine/cosine/angle functions | within 1e-7 / 0.00002 degrees of exact |

- `check_translation.sh <gmx> [seeds]` repeats the comparison (30 s at 8 seeds). It compares every changed variable and every
  engine call with its arguments. Odd seeds flip half the `if` results to reach more code.
- It proves the translation matches our reading of GML. It cannot prove that reading matches GameMaker itself: that needs the PC game.
- 13% of statements were not reached, mostly deep in objPlayerController, objPigButcher, objDeadBody and scrPlayerShoot.
- Bugs it found: comparing two mixed-type variables that both held text; sine results that depended on the maths library.
- The project has 20 drag-and-drop actions the old survey skipped. Weapon pickup and firing depend on them; they are now translated.

### Step 2: rooms, events, collision, input, camera, drawing (2026-12-21)

| Check | Result |
|---|---|
| The Metro, played by a test bot in 4 runs | all 4 clear both floors, take the briefcase, beat the train ambush, finish the alley and reach the score screen |
| Bot deaths on the way (die, R, checkpoint restart) | 2 or more in the runs checked; restarts work |
| Same input 3 times, one of them with full painting | identical, whole chapter |
| Every room, about 300 steps each | 159 of 159 run, 0 crashes |
| Translation comparison after the runtime changes | 38,440 runs (8 seeds), 0 differences |
| PSP build with the runtime included | compiles, 2.15 MB code; not run on a PSP |
| Mac cost of game logic plus drawing calls, without filling pixels | about 0.2 ms a step (says nothing about PSP speed) |

- Play it: `build/hm data/pack --play` (WASD, mouse, space, R). No sound yet.
- `check_rooms.sh` repeats the room sweep (about 85 s). `tests/scripts/chapter1.txt` replays the chapter with the bot (`--fast` skips filling pixels).
- The chapter runs jump to rmSequence1 and then the first floor. Starting from the menu as a new player was not tested to the end.
- Remaining warnings (objects reading a missing player in 5 rooms, arrays in rmScore/rmUnlock) appear when a test jumps straight
  into a room without the setup before it. The rmScore one was traced to that; the others were not traced.
- The bag from the briefcase is itself the weapon and cannot be swapped: that is the game's own rule, not a bug.
- Not compared with the PC game yet. Not tested: dogs, bosses, most guns, other chapters, sound.

## Phase 2: the Metro on the PSP (2026-12-21)

All numbers are from PPSSPP. **Its times are not real PSP times, and it does not time the graphics chip at all.**

| Check | Result |
|---|---|
| Recorded Metro run (3,930 steps) replayed by the PSP program | 65 of 65 checksums equal to the Mac |
| 13 pictures against the Mac, one-pixel edge shifts allowed | 0.01% to 1.4% of pixels differ, brightness equal within 0.4 of 255 |
| Memory in use | about 30 MB, needs the PSP-2000/3000 large memory |
| CPU per step, both station floors | 8 to 10 ms average; 1% to 6% of steps over 16.7 ms, almost all from game logic |
| Menu, tutorial talk and first steps with PSP buttons only (scripted) | works |
| All 159 rooms on the Mac after the drawing rewrite | run, no crashes; the PSP drawing was checked in the Metro, menu and tutorial only |

- Object size went from 3.2 KB to 752 bytes. Textures: 23.6 MB, 4- and 8-bit; 10 of 9,681 pictures are not exact (worst 16x16 block off by 6 of 255).
- `build_psp.sh` builds both programs, `run_ppsspp.sh HMBENCH 100 pictures` runs the check, `PAD=tests/scripts/pad_start.txt ./run_ppsspp.sh HOTLINE` plays scripted buttons.
- Mistakes the picture comparison caught: score text drawn outside a frame was lost; one palette for a whole tile sheet turned floors grey
  (hidden by an average error of 2 of 255, so the checker now reports the worst block); gradients took the wrong corner colour.
- The enemy step is the most expensive event: about 1.3 ms per enemy in the tutorial.
- Translation check: 87% of statements reached is for 24 random states per piece; the quick run with 8 reaches 76%.
- Not done: sound, save files, PSP names in the tutorial and hint texts.

### Real PSP, run 1 (2026-12-21)

- 65 of 65 checksums equal; the console's pictures are closer to the Mac's than PPSSPP's (0.001% to 0.27% of pixels differ).
- CPU per step, average (99%): entrance 18.7 (33), downstairs 23.2 (54), alley 13.5 (17), tutorial 17.1 (36) ms. GE 4 to 6 ms on the floors, 10 in the tutorial, 19 in the menu.
- Real CPU times were about 2.3 times PPSSPP's. The user found it sluggish: a step over 16.7 ms waited for the next refresh, which halved the game's speed.
- Lines across the speed test were tearing: it ran without screen sync. The test now syncs.

Changes since (PPSSPP, average CPU per step): entrance 8.1 -> 2.8, downstairs 10.0 -> 4.3, alley 5.5 -> 2.4 ms; worst step downstairs 30 -> 8 ms.
Tile layers are ready-made vertex chunks moved by the GE; event tables instead of tree searches; remembered bounding boxes;
instance fields ordered by use (64-byte lines); late steps leave out a picture instead of slowing the game (never two in a row).
Checks after it: Mac replay and 13 pictures identical, 38,440 translation runs with 0 differences, 159 rooms with 0 failures.

### Real PSP, run 2 (2026-12-21)

- 65 of 65 checksums equal, pictures as close to the Mac as in run 1. The user played menu, tutorial, The Metro, score, store and the start of chapter 2; no crash.
- CPU per step, average (99%): entrance 8.9 (12), downstairs 10.0 (18), alley 7.7 (10), tutorial 10.2 (13) ms. Run 1: 18.7, 23.2, 13.5, 17.1.
- Steps over 16.7 ms in the speed test: 10 of 783 downstairs, 1 of 713 and 0 of 890 on the entrance floor, 1 of 657 in the alley.
- Downstairs 383 pictures were skipped in the test, and 264 of 1,048 in one visit but 5 of 1,309 in another. Likely cause: after one late step,
  a skipped step plus a painted one just miss the refresh again, so skipping keeps itself going.
- GE too slow in the main menu: 33 to 35 ms (19 to 21 in run 1, before wide pictures were cut into 32 px slices). rmScoreDetails 22 ms.
- Memory grew from 27 to 32 MB over about 17,000 steps; not looked into.

### Fixes after run 2 (2026-12-21, not yet run on the real PSP)

- Menu: the 32 px slices were not the cause (single pictures took 14.8 ms against 15.2 in run 1). Skipped pictures still had their off-screen text drawn.
  Surfaces now wait until something shows them, and a clear throws the waiting work away. Their used areas are marked in 32x16 cells per letter.
- Skipping: simulation with the lower floor's timings, 2,000 steps: one late step skipped 975 pictures before, 2 now.
- Memory: the game makes new surfaces without freeing old ones (menu). The engine now frees surfaces nothing refers to at each room change.
  Mac test, 8 rounds of 5 rooms: 50 -> 213 MB before, flat at 60.7 MB after the second round now.
- Pictures identical to before in PPSSPP (33 of 33 at 0.001% or less), 65 of 65 checksums, 159 rooms, 38,440 translation runs with 0 differences.

### Real PSP, run 3 (2026-12-21): crash at start, both programs

- Black screen, then power off. Logs end at "started"; files on the card were intact.
- Most likely cause: `surfaceSweep` compared all game memory as floats, and that memory also holds pointers and whole numbers (10+ NaN patterns at step 1).
  PSP programs start with FPU stops for invalid/zero-divide/overflow switched on (control word e00). PPSSPP and the Mac ignore them, so no check caught it.
- Fix: the sweep compares whole numbers; `main` switches the stops off and logs the control word before and after; room changes are logged.
- All checks repeated and passed; run 4 on the real PSP pending.

### Real PSP, run 4 (2026-12-21): crash fixed, lower floor fixed, menu not

- No crash; bench 65 of 65 checksums; pictures 0.001-0.27% different from the Mac; user played menu to chapter 2, left normally.
- Pictures skipped, run 2 -> run 4: lower floor 264 of 1,048 -> 94 of 2,354 (bench 383 -> 60 of 868); rmScoreDetails 102 of 206 -> 29 of 330 (GE avg 21.5 -> 15.6 ms); tutorial 319 -> 1.
- Memory 27 -> about 32 MB by the lower floor, then level (31.3-32.5 MB) to the end, including the return to the menu.
- Menu still skipped 754 of 1,569 (GE avg 22.7, was 33.1 ms). Cause: the logo is 37 copies x up to 2 layers of a 400x78 picture, 1.2-2.3 Mpx per picture.

### Menu fix after run 4 (not yet run on the real PSP)

- `CHANGES` in tools/project.py: logo keeps every 4th copy of the big letters, every 2nd of the small text; score text every 2nd; last copies always. Same game state.
- Wide pictures are drawn without their empty rows (`rowsOf`), same picture. Logo now 0.22-0.29 Mpx.
- All checks repeated and passed. Before/after: build/run/cmp_menu2.png.

### Speedups after run 4 (2026-12-21, PPSSPP only, not yet on the real PSP)

- Slow lower-floor steps were not pathfinding (0 paths) but up to 341 collision checks per step, each over ~56 instances. Now a map of still things in 64 px cells (`near` in engine.cpp);
  every write to a position goes through a setter that takes the instance off the map. `check_collisions.sh` asks each question both ways: 1.41 million, 0 differ.
- Scanlines are one prepared mesh (`beTiled`). Runs of still walls and furniture are one mesh each (`runMesh`), rebuilt when something in them changes; walls outside the view are skipped; the draw order is reused when unchanged.
- Room changes: much of the pause was the log (about 10 ms per line for opening the file; 20 warnings when rmScore opens). A low-priority thread writes it now; rooms.bin stays open.
- CPU per step in PPSSPP, before -> after: lower floor avg 4.41 -> 2.62, 99% 7.19 -> 4.32 ms; upper floor 2.83 -> 1.71; alley 2.46 -> 1.41. Room changes 85-324 -> 22-46 ms.
- Checks: 65 of 65 checksums on both, 13 Mac pictures identical, PPSSPP pictures within 0.004%, 38,440 translation runs 0 differ, 159 rooms 0 failed.

### PSP prompts, English logo, direct exit (2026-12-21, PPSSPP only)

- `tools/psp_art.py`: button icons as extra characters (codes 1-8, 14) in fntScore, fntScoreUpdate and fntMenu, and the HOTLINE MIAMI logo. Text and code changes are in `CHANGES` in `tools/project.py` (now also for scripts).
- Exit Game (and Circle on the title) ends the program without rmBandCredits. The controls page lists the PSP controls plus Aim and Lock On; key setup removed. Hold L skips dialogue (in the tutorial: the whole tutorial, as on the PC).
- Checks: 65 of 65 checksums on both, 159 rooms 0 failed, 38,440 translation runs 0 differ; changed Mac pictures differ only in the prompt strip. New scripts: pad_controls, pad_quit, pad_skip.
- Next copy to the card needs EBOOTs AND data/meta.bin + tex.bin.

### Title menu (2026-12-21, PPSSPP only)

- Start Game, Continue, Controls, Volume, Exit Game. Options and Leaderboards are gone; the volume is kept when its page is left (in memory until real save files exist).
- Cross was sent as Enter AND a click, so menus acted twice: guarded in objTitleUpdated, no click in objLevelSelect (its high score / intro page was skipped before).
- Checks: 65 of 65 checksums on both, 159 rooms 0 failed, 38,440 translation runs 0 differ. New scripts: pad_menu, pad_chapters.

### Audit (2026-12-21, PPSSPP only)

- Pause: Resume, Restart and Quit did nothing, the game had to be closed. Pictures taken from the screen have numbers below -1 and `newSprite` refused them. Fixed; `pad_pause` pauses three times, resumes and quits.
- Buttons: a button still held when talking, a menu or dying begins or ends no longer counts until pressed again (START on the last line opened the pause menu).
- Tutorial: L also throws and picks up; holding it skipped the whole tutorial. The skip now has to begin while the man talks (`pad_skip`, `pad_noskip`).
- Progress: saves.dat, achievements.dat and volume.dat are kept in `save.dat` next to the EBOOT, with a checksum, written by the log thread as `save.new` first. A damaged file is kept as `save.bad`.
  Checkpoints inside a chapter are still in memory only. Scripted runs save only with `SAVING=new|keep`.
- Power: using only the stick keeps the screen on; the clock is set again after sleep. Neither can be checked in PPSSPP.
- Long sessions: finished sounds and closed files are forgotten.
- Size: data 30.5 -> 2.8 MB (`meta.z`, `rooms.z`, `tex.z`, runtime/pack.cpp). Loading in PPSSPP 0.9 s; not measured on the real PSP.
- New checks: `build_check.sh` (memory checker), `check_monkey.sh STEPS SEED` (random buttons in all 159 rooms): 0 stopped badly, no memory errors.
- Left as it is: "array read out of range" and "division by zero" in rmScore / rmUnlock. Those tables are filled by the title menu (scrLoadUnlocked), which the replay and the monkey skip.
- Checks: 65 of 65 checksums on both, 159 rooms 0 failed, 38,440 translation runs 0 differ, 1.41 million collision questions 0 differ.
- Next copy to the card: both EBOOTs and data/*.z; remove the old data/{meta,rooms,tex}.bin there.

### Sound (2026-12-21, PPSSPP only)

- Effects: `tools/sounds.py` packs all 75 into `sound.bin` (3.8 MB, 44.1 kHz ADPCM). `runtime/mixer.cpp` mixes up to 24 at once and turns the mix down briefly when it would overload. Same code on the Mac.
- Music: `runtime/snd_psp.cpp`, Sony's MP3 decoder (runs on the Media Engine), 0.37 s decoded ahead. `tools/music.py FOLDER` turns the songs of the user's PC copy into `data/music`; `build_psp.sh` copies them along. 22 songs from the user's copy: 90 minutes, 108 MB at 160 kbit/s. Bridal, Lady, Lemuria and Song are not there (bonus chapter or missing in the source too).
- The source we have adds a hundredth of the asked music volume instead of multiplying, so its fades did nothing. Restored in `CHANGES` (sxeasy_setVolume).
- Memory kept free for the system: 0.7 -> 4.3 MB (PSP_HEAP_THRESHOLD_SIZE_KB), needed by Sony's decoder on a real PSP; PPSSPP does not show a shortage. About 16 MB left for the game.
- Measured in PPSSPP over the Metro replay: 0 gaps, music never late, 7 loops without a seam (difference about 1% of the tone), mixing about 0.16 ms per 11.6 ms. Reopening the song as after sleep: no silence, one small joint.
- Checks: 65 of 65 checksums on both, 159 rooms 0 failed, 38,440 translation runs 0 differ, collisions 0 differ, monkey 0 stopped badly, no memory errors, all pad scripts. `tests/check_music.py` reads a recording (`RECORD=1 ./run_ppsspp.sh HMBENCH 100`). Test runs are silent unless `LOUD=1`.
- Every song's end and loop compared with the original (`SONGS=1 RECORD=1`, `tests/check_songs.py`): no errors, joints exact to the sample.
- To do: real PSP run (decoder start, memory, gaps, sleep), then E1.

### Second audit and all chapters (2026-12-21, PPSSPP only)

- Sound code reviewed: thread handoffs, song changes, restarts after a checkpoint, missing files. No faults found; the random-button test now also runs the mixer under the memory checker in check_chapters.
- `check_chapters.sh [steps] [first] [last]`: the test player starts chapters 1-15 from chapter select (`hm --unlock`) and records each run (`build/run/chapters/cN.hmr`). No crash, no new warnings. The player itself is weak past The Metro (police, hospital, some routes), so it says little about difficulty.
- All 15 chapter recordings replayed in the PSP build (`REPLAY=... UNLOCK=1 ./run_ppsspp.sh HMBENCHn`, up to four at once): every checksum the same as the Mac.
- Chapter 6 (hotel) was too heavy: the fat men and Uzi waiters check sight every step, 4 px at a time. Two exact changes:
  scrLook stops testing for glass/furniture once seen (CHANGES), and `sweep_begin`/`sweep_end` let the line ask the collision map once. Logic in PPSSPP: avg 3.57 -> 2.07 ms, 99% 13.7 -> 9.0, worst 28.9 -> 11.8, steps over 16.7 ms 18 -> 0.
  `check_collisions.sh` and the chapter replays under CHECK_NEAR: 1.7 million answers, 0 differ.
- Left: one 22 ms step in chapter 13 (first attack in the level, once). Steps over budget while dead are hidden by the restart fade.
- `hm --slow MS` lists slow steps with the events that cost most; with ROOM=name it sums a room.
- Checks: Metro 65 of 65 on both, 13 Mac pictures identical, 159 rooms 0 failed, 38,440 translation runs 0 differ, monkey 0 stopped badly, memory checker clean, all pad scripts, saving.

### Third audit: later floors, reviewers, long sessions (2026-12-21, Mac and PPSSPP only)

Test player
- `--clear N` removes the enemies N steps into each room and, if the player cannot walk to an exit, puts them on it; both are part of the recording (replay.h: -2 and -10-n), so the PSP build replays them too.
- `CLEAR=300 OUT=build/run/clear ./check_chapters.sh 12000 0 19` reaches the later floors, score, shops, interludes and homes. Chapters 16-19 (biker) are included now; "chapter 0" is really The Metro (macOS `seq 1 0` counts down).
- `check_psp.sh [first] [last] [at once]` replays recordings in the PSP build; `IN=build/run/clear` picks the other set. `SLOW=1` logs steps over 12 ms with their events and number of collision questions. `NOSOUND=1` turns the sound threads off.
- PPSSPP keeps its own time: running eight at once gives the same numbers as one.

Speed, all exact (12 million collision answers and 2.4 million pixel tests compared old against new, 0 differ)
- The first version of sweep_begin made long sight lines slow (about 150 things looked at per point). It now keeps only what the line can touch, boxes side by side, solid things apart. Hotel worst 19.4 -> 6.1 ms, House4 20.5 -> 6.6.
- Pixel test: what is common to a row or column is worked out once (`Scan`). Police HQ worst 61 -> 16 ms.
- scrCollisionLine/Double/Ext stop at the first hit; scrDogLook stops once "blocked" (glass after furniture still counts, unlike scrLook).
- scrChase and scrDogChase walked a point out of the walls (up to 3,600 checks in one step) and never used it: removed. This changes the run of random numbers, so all recordings are new; the old Metro one is data/replays/metro_before_chase.hmr.
- With those: all 20 chapters, first floors and later floors, 0 checksums differ and 0 steps over 16.7 ms in the later-floor set.
- Then: list of places per colliding object, inline kind test, one-instruction rounding on the PSP, -fno-threadsafe-statics.

Bugs fixed
- Finished rooms stayed in memory for the whole session, copied again by every checkpoint: thousands of objects by chapter 10, probably out of memory on the PSP. Dropped on entering rmScore, rmChapter, rmMCChapter.
- Leaving the game during a save could replace save.dat with an empty file.
- Pause picture (0.5 MB) lost on every Restart or Quit from the pause menu; one list lost per shot.
- The road in the ending did not move (room background speeds).
- The first pause on a floor threw its blood and bodies away.
- The police siren could go on in the menu after Quit.
- After sleep: room loading retries for 5 s, music keeps its place for 5 s and gives up after 10. Failing music calls are logged with their code. Sound output errors can no longer hang the console. The decoder is closed before leaving.
- HOLD no longer keeps the PSP awake. Music buffer 0.37 -> 0.74 s.

PSP menu: name "Hotline Miami", icon and background from the port's own title screen (`tools/psp_icons.py`). Made from the owner's copy: private like the rest of data/psp.

Second round of reviewers (same day)
- PSP: progress made in the very last step could be lost on exit (saveCheck only tried the lock once): now waits, saves first, then closes the sound. Failed decodes, sound output errors, room entry time, battery and firmware are in log.txt.
- Lock-on also moves the pointer to objPanther and objMiscEnemy, as the game's own does.
- Face buttons aim at once (was 40% of the gap per step, about 100 ms); the stick stays smoothed. Letting go of a diagonal keeps it for 4 steps, because two buttons never lift together.
- `direct` file next to the EBOOT: the picture is shown one refresh (16.7 ms) earlier while step + drawing fit in 14.5 ms, else back to normal. Off by default until tried on a real PSP. PPSSPP: 32 pictures identical to normal.
- Not done: extra 2 MB of video memory. sceGeEdramSetSize is kernel only, and floors need just 4-6 ms of GE.
- `check_pads.sh`: all button scripts side by side in their own copies (71 s, was about 5 minutes).
- PPSSPP started several times in the same instant switches some copies to OpenGL, whose pictures differ slightly: run_ppsspp.sh now spaces the starts by 1.2 s.
- fmath.cpp must compile alone (check_translation.sh): rounding helpers are in runtime/round.h.

Faster development (third reviewer, 2026-12-21)
- **`./check_all.sh [quick|full]`** builds and runs every check side by side, one PASS/FAIL line each (logs in build/run/all, the run before in all.prev). Builds are refused while it runs; if it was killed hard, delete build/check_all.lock.
- PPSSPP runs as fast as it can when an empty file `fast` is next to the EBOOT (kemulator devctl 0x30; run_ppsspp.sh does it, REAL=1 for real speed). Its own clock is unchanged: 5,571 timings against the real-time run, averages within 0.10 ms, single worst steps within 0.84 ms. 20 chapters: 11 minutes -> 59 s.
- Mac drawing gathered a run of walls again for every wall in it: long replays 4-13 times faster.
- The translator puts each script in a fixed file (32), and one.sh rebuilds only what includes a changed file or when compiler options change: one script edit rebuilds 1 file instead of 15.
- check_psp.sh first replays each recording on the Mac, so an outdated recording is not mistaken for a PSP difference.

Finishing every chapter (bug hunter, second round, 2026-12-21)
- **Chapters 7 and 18 could not be finished.** Once a step had asked for another room, the remaining objects of that step still got their events in the old room; the lift (and stairs) then asked for the way back. Now nothing else runs in a step that leaves the room, and that step is not drawn. `tests/lifts.py` rides both lifts of both chapters up and down: passes now, fails 4 of 4 on the engine before. In chapter 18 the lifts stay shut until the desk upstairs is searched: that is the story.
- All recordings are new because of this (old: build/run/old, data/replays/metro_before_roomfix.hmr).
- Letter puzzle (pause menu): closing it left the player stuck; on the PSP it could not be solved. Stick or D-pad moves the pointer, CROSS or R held drags a letter, CIRCLE leaves. `tests/scripts/pad_puzzle.txt`.
- Last talk of chapter 19: the question could not be chosen with buttons. Up/down chooses, CROSS asks. `tests/scripts/pad_ending.txt`. Button scripts can now jump to rooms (`ACTS="step action"` for run_ppsspp.sh, a file acts.txt next to the EBOOT).
- The test player (hm.cpp) found no way to cars standing on the room's edge, missed the car's door and never listened to the answering machine, so no recording ever left the apartment. Fixed: the Metro recording now covers chapters 1 and 2 with home and shop between them (12,453 steps, 207 checksums), and the cleared runs see up to 23 rooms instead of 11.
- Not bugs: the car lets you in only at its door, and at home only after the message is heard. "array read out of range" on the Metro's score screen comes from starting the recording in rmSequence1; through Start game it is gone.
- Full check afterwards (281 s): 15 passed, 0 failed, with the cleared runs now 20,000 steps. PPSSPP over all recordings: 682,974 steps, none over 16.7 ms; worst CPU total 12.73 ms (rmPoliceHQFloor3), worst 99% logic 5.38 ms (rmBossClubFloor2). A real PSP needs 2.7-3x that, so single steps in the busiest rooms may still run late there.

Optimizer, second round (2026-12-21, evening)
- Six patches (build/opt4/patches4; code from before: build/opt4/before): the draw list is kept until something in it changes, fewer walks over all instances, freed instances reused, one surface scan per checkpoint, tile meshes kept across a restart, no colour mixing for quads of one colour. Plus -Os for the game's generated code only: EBOOT 5.7 -> 4.4 MB, same speed.
- In the reviewer's instruction-level PSP model (23 recordings; within about 10% of one real run): average step 5.47 -> 4.03 ms, heaviest 1% 22.2 -> 17.5, steps over 16.7 ms 3,546 -> 2,267 of 420,855, over 33.3 ms 549 -> 89.
- **Rule from now on:** engine code must change visible, depth and image_* of an instance through the setters (or bump rt_listVer/rt_lookVer), or an old picture stays on screen.
- Checked here: 4,522 pictures from 41 recordings, before against after: none different.
- Left: rmHouse3Basement has 1,687 of the 2,267 slow steps (objDanceFloor draws from 151 instances, about 3.9 ms). Best next step. Restarts after a death: up to 48 ms (67 before).
- Tried without gain: rejecting off-screen sprites early (7-G.diff), walls on the map at once after a restart, inlining boxOf, placing the drawing code together.

Builder (2026-12-21)
- `make_port.command [folder]` builds the whole port from the public GameMaker source, no game files needed. For the owner's personal use: not to be passed on, nor its result.
- Fixed version of the source (git checks every file), fixed release of the PSP tools (SHA-256). Works in its own folder (default ~/HotlineMiamiPSP), with a copy of runtime/, tools/, tests/. Nothing is written to this project.
- From an empty folder: 90 s, 8 s when nothing changed. Compared with the port built here: program, art, rooms, sounds and all 22 songs bit for bit the same; only the menu icon differs (new picture of the title screen). With the pip ffmpeg instead of Homebrew's the songs differ by rounding, same sizes.
- Tested: damaged and missing source files are fetched again, missing PSP tools and ffmpeg are downloaded, copy to a (disk image) card keeps save.dat and other games and removes the old .bin files.
- Full check with the speedups (252 s): 15 passed, 0 failed. PPSSPP over 682,974 steps: average CPU total 2.16 -> 1.86 ms, worst 12.73 -> 12.61. PPSSPP does not model the caches, so the real gain should be larger.
- Built with make_port.command into ~/HotlineMiamiPSP (56 s): program and data the same as the checked ones.

Dance floor, restarts, sizes (2026-12-21, night; code from before: build/opt5/before)
- Dance floor (danceFloor in gfx.cpp): all tiles, then all frames, then all lights, same random numbers in the same order. Some spots hold up to 8 tiles: those are drawn in layers. rmHouse3Basement 11.59 -> 7.78 ms on average, steps over 16.7 ms 1,690 -> 66 of 11,190 (PSP model).
- Objects that draw themselves no longer make the remembered walls invalid when their picture changes (rt_plain, rt_looks).
- Restart after a death: the copy of the checkpoint for the next restart is made ahead, 10 instances per step, stored floors included; the old instances are freed 40 per step (readyStep in engine.cpp). 88 restarts of rmPhoneHomUpstairs: average 36.5 -> 7.5 ms, worst 48.2 -> 19.2. Dying again before the copy is ready costs up to what it did before.
- Order of the code: tools/hot.txt + tools/link.awk, made by tools/pspmodel/order.py from the model's profile, so that busy functions do not push each other out of the 16 KB instruction cache. Sorting by heat alone was not enough; it searches for the fewest collisions.
- All together, 7 recordings, 113,399 steps: average 5.00 -> 4.40 ms, heaviest 1% 17.8 -> 12.4, steps over 16.7 ms 1,923 -> 155, over 33.3 ms 101 -> 12 (almost all room changes and loading).
- Sound effects: sound.z, 3.78 -> 2.58 MB, unpacks to the same bytes.
- Packed program: tools/pack_prx.py, 4.42 -> 1.42 MB, header the same as psp-packer's. The installed PPSSPP 1.20.4 cannot start it (its current source can), so it is **not tested**: HMPACKED is a menu entry of its own that uses HOTLINE's data. HOTLINE stays unpacked until HMPACKED has started on the real PSP. Its contents, unpacked, run in PPSSPP.
- The PSP model is now in tools/pspmodel (README there).
- Checks: 15 passed, 0 failed (230 s); 5,763 pictures from 41 recordings, before against after: none different. Built with make_port.command: program and data the same.

### PSP-1000 memory (2026-12-21)

Pictures, masks, checkpoints and sounds are kept packed; one program for all models. Numbers, tests and what is left to try on a real console: [PSP1000.md](PSP1000.md).

### Seven audits (2026-12-21, late; code from before: build/opt7/before)

Seven agents, each with its own copy: pictures, checkpoints, sound and threads, real hardware, speed, stress, tools and tests. Every finding below was checked again before it was changed.

Fixed
- **Rooms stayed in memory** (`here->inst = {}` keeps a vector's memory): up to 4.3 MB. A PSP-1000 ran out after 56 to 100 minutes; the bigger models leaked too, harmless for hours. Path grids also stayed. `check_long.sh`: 187 minutes in one run, never under 3.8 MB free.
- **PSP-1000: out of memory after the credits.** Two blur layers (5.4 MB) stayed until a later room. Now freed when the credits end (tools/project.py); same pictures.
- **Draw list full in the credits** (131-137 KB of 160, guard at 136): up to 14 drawings missing. The guard now draws what is there and goes on (`spill`); bigger lists on the bigger models.
- **Sleep, PSP-1000:** HOLD or the charger at the wrong moment froze the game for 10 s after waking; a system that needed over 10 s never got its memory. The speed test could not sleep.
- `direct` file: pictures were never unpacked ahead (steps up to 26 ms in PPSSPP).
- `rooms.z` missing or cut short: black screen or an empty room later; now a message at the start. A failed `new` ended the program without a word; now it frees, retries, and says so.
- Small: checkpoint restart with little memory needed two sets of objects; log buffer race; save.new could be written over while it was the only good copy; a locked 4 MB block at the start no longer waits for ever; sound table used after a failed load.

Faster (patch of the speed agent, measured again after merging; PSP model, 7 recordings, 113,399 steps)
- average 4.51 -> 4.46 ms, 99% 12.3 -> 11.7, **steps over 16.7 ms 154 -> 28, over 33.3 ms 12 -> 1, worst 61.6 -> 36.9**.
- How: what stands still goes on the collision map in the first step after a room change or restart; rooms we left are packed once and shared by all checkpoints; surface names are noted while packing; the date of a home (200 texts between two pictures, never visible) is skipped.
- `tools/hot.txt` made again (label p3).

Tests that passed with something broken: button scripts (no room or place was checked), sound data, short recordings, colours. Now: `tests/expect` (whole state every 60 steps; `NEW=1 ./check_pads.sh` after a wanted change), scripts "fight" and "credits", `tests/data.py`, stricter `check_psp.sh`, quoted paths. Tried with a dead attack button, swapped colours and garbage sound: all found.

Not a bug: a flat cyan square on the floor of chapters/c8 (steps 1904-2040) in PPSSPP. Same program, same commands: its fast renderer gets one blood splat wrong in most runs, its exact one (SoftwareRenderer = True) never.

Left
- Fragmentation on a PSP-1000: the largest free piece shrinks from 5.7 to about 1.3 MB in three hours, then stays.
- Worst step left: room change with a checkpoint, 36.9 ms (clear/c8 step 1993). Packing the left room a few objects per step could save about 5 ms.
- Card pulled out during a room change: freezes about 5 s, then an empty room.
- ARK's exit combination L+R+DOWN+START is made of game buttons.

### Button layouts and the one-page Controls screen (2026-12-22; code from before: build/opt9/before)

- **Controls** on the title menu is one page now (objShowControls rewritten in tools/project.py; the page before showed one move at a time). Left/right: layout, CROSS: aim assist, CIRCLE: back. Kept in save.dat (`layout.dat`: layout and assist, one digit each).
- Layouts (runtime/layout.h): **MODERN** (what a new player gets, with assist), **CLASSIC** (the first scheme; with the assist off exactly as before), **D-PAD** (MODERN with stick and D-pad changed over, for a stick that drifts).
- MODERN: L tapped picks up or throws, held it looks ahead and keeps the aim; R also finishes who lies underfoot (not with a loaded gun); UP is a tap; the stick walks at any angle.
- Aim assist: the aim bends to an enemy in sight, up to 24 degrees off (14 with the stick); the first shot waits up to 4 steps for the turn. Simulated gun duels (tests/thumbs.h, new seeds, two rooms): won 20-34% without, 50-54% with it. Fists and bats: no clear difference.
- One table (runtime/layout.cpp, `prompt("look")` in the game's code) names the buttons for the page, the tutorial and the hints, so they always agree. New button pictures: stick, D-pad, stick pushed; clearer arrows.
- controls.txt next to the EBOOT: `layout modern|classic|dpad` to start with, and single settings that always count, e.g. `assist 15` (runtime/controls.h).
- Tests: recordings go past the buttons and are unchanged. Button scripts play CLASSIC unless `LAYOUT=` says otherwise. New: "modern" and "dpad" (the same script with stick and D-pad changed over, tests/swap_pad.py: must play the same wherever a player is there), and the choice on the page must be there after a restart.
- build_mac.sh now also makes the pictures anew when tools/psp_art.py has changed.
- Not merged yet, ready in build/opt8/resume_volume_wake.patch: resume after switching off, effects volume, pause after sleep.

### Two audits in twelve parts (2026-12-22, Mac and PPSSPP only; code from before: build/opt10/before)

Two rounds, each with a look at fighting, controls, progress and saving, engine, picture and sound; round one also the story from start to end, round two the real PSP's limits and a review of round one. Every finding was checked again before it went in. Patches: build/opt10/*.patch.

Mistakes of the port
- Things made during an event also got that same event. In GameMaker they wait for the next one (YoYo's HTML5 runner and Butterscotch agree). Changes nearly every recording.
- Things on a path kept a speed of their own; slanted steps and end points of paths; same depth: the oldest is underneath.
- PSP picture: untouched parts of a cleared surface were left black (the disco house in chapter 9: up to 93% of the points wrong), the bike ending mixed two views, see-through text on surfaces kept the wrong strength.
- One system call was not linked (language and button order). build_psp.sh now stops when that happens.
- The new layouts: a quick shot flew where the player walked, L tapped with R held did nothing, a talk turned the player round.
- No restart with CROSS after burning, after dying while the stairs fade, or after vanishing in an execution. Lock-on held on to enemies far away. A worn stick (34-44 off the middle) walked on for ever: still for 20 steps now counts as let go. controls.txt: read line by line, notes, `=` and `:`, silly values limited.

Flaws of the original, fixed in `CHANGES` (tools/project.py)
- Restart in a shop or home forgot the chapter just finished and saved over it (`newer`, `again`).
- The solved letter puzzle was forgotten after a death on the same floor (`puzzled`).
- A bullet during an execution could make the player vanish without a body.
- The chapter list opened with the map of the first chapter.
- Music stayed quiet after a Restart from the pause menu and after R in the bomb's explosion.
- French letters the Phil mask's font does not have.
- The date that runs backwards is drawn at its own size: same picture (at most 0.2% of the points differ, while it shakes), a ninth of the surface.

Seen working with PSP buttons only
- Whole game by a test player with most enemies removed, all three layouts. Hotel with window, ledge and kill; police chief shot, keys, prisoner's two talks, files, chapter clear; the SWAT raid, also when the last three enemies die at once and it never comes.
- 16 letters, hidden masks 17, 19, 21, 22, 25, 16 weapons, both endings, second new game.

Left as in the original
- 7 of 21 patrol dogs jitter; a worn-out shield loses the gun; Willem ignores the M16; closing the last line of a talk also fires a loaded gun.
- No date screen before the homes: it is missing in the source.

Left
- Credits: fading names and light trails weaker on the PSP (16-bit surfaces), and by estimate too slow on a real one. build/opt10/hardware_credits.patch makes them fast but the streaks in the background change: the user decides.
- (Done 2026-12-22: slanted letters' dark lines; masks 23 and 24 tested.)
- New: `check_pictures.sh` (44 rooms, Mac against PSP, part of `check_all.sh full`); script commands in tests/hm.cpp and tests/thumbs.h (`pad`, `padbot`, `at`, `hold`, `spawn`, `kill`, `who`, ...).
- Checks: `check_all.sh full` 21 passed, 0 failed (525 s), PSP-3000 and PSP-1000 memory; all 41 recordings made again, 0 checksums differ between Mac and PPSSPP. `make_port.command` from the source: same program, only the menu icon differs. The agents' notes: build/opt10/notes.

## Credits and ten more audits (2026-12-22)
The credits' light is now worked out at the room's size on the PSP instead of three times that (`glow_*`, runtime/gfx.h), and the names' transparency is kept in a picture of its own. Against the original, at most 0.26% of a picture's points are off (up to 3.1% in the first two seconds; before: 11-18%). The Mac draws the original's version, smooth scaling included.
Ten agents looked at masks, weapons, enemies, levels, points, texts, homes, the biker, sound and odd moments. Fixed: the siren (and ringing phone) went on after Pause > Restart; Trauma's title card said "Eleventh chapter"; the last talk repeated a page and showed the PC's mouse pointer; an empty talk box in the secret sewer with Phil's mask. The masks from bodies (Carl, Jake) work.
What is open, and how to go on: `build/opt11/STATE.md`; the agents' notes: `build/opt11/notes/`.
The thin dark lines of the slanted letters (title, Controls, chapter list) are now drawn exactly: see `alphaTile()` in runtime/gfx_ge.cpp. If the chip has no time for it in a room, that room goes back to the old way.

## Four suspects (2026-12-22)
Three were real and are fixed: aim assist and lock-on ignored Jacket and the janitors when playing the biker; Pause > Restart from a shop, a home or a boss fight kept the wrong song for the chapter; after the bomb the music could stay at 10%. The fourth, a player stuck in a wall after finishing off an enemy, did not happen with really punched enemies (0 of 228).

## Three agents: fights, story and saves, levels (2026-12-22)
Notes, patches and test scripts: `build/opt12/notes`, `build/opt12/tests`. Merged:
- Turning straight back at a staircase could start the next room without a player, stuck for good (House4: 14 of 100 timings, now 0 of 100). `objPlayer` alarm 0.
- Switched off on the score or unlock screens, during the credits after SHOWDOWN, or during "THE END": the finished chapter, grade, mask or weapon was lost. Saved at once now (`objScoreStats`, `objCredits`, `objBikeEnding`).
- A card error while reading the save at the start: tried again for two seconds (`saveRead`, runtime/psp_main.cpp). Only simulated.
- Restart in a home or dream from the chapter list, in the tutorial and the first dream did nothing or went to another chapter. `tests/expect/sleep.txt` was written anew for this.
- Aim assist and lock-on also turn to SWAT, the prisoner and the fat men while they can be hit.
- A shot fired from inside a solid froze the game (`scrHearPlayer`): 1000 tries at most.
- The test program has the agents' commands: `where`, `solids`, `walk`, `via`, `hunt`, `talk`, `pano`, `dump`, `--save FILE` and others (tests/hm.cpp).
Open: blood and settled bodies of a failed try stay after a retry when the checkpoint was made in mid-level (metro train, office van; surfaces are not part of a checkpoint). A fix needs a copy of the blood layer per checkpoint.

### Green broken letters before a mission (2026-12-22)
The exact slanted letters need a chip that takes one memory for two picture formats. PPSSPP's usual renderer cannot and showed pieces of the logo in green. The program now tries it once and otherwise draws the old way (`tryKinds`, runtime/gfx_ge.cpp; "letters: exact/plain" in log.txt). New check: `USUAL=1 ./check_pictures.sh`, 164 pictures of 44 rooms in the usual renderer, in the full test too.

### Real PSP, run 5 (version of 2026-12-21 11:16, read 2026-12-22) and a quick audit
- Logs and pictures: build/run/card_2026-12-22. No crash; bench 65 of 65 checksums; menu to chapter 2, left normally; memory level at 31.2 MB over an hour.
- Menu fix works: 1 of about 530 pictures skipped (before 754 of 1,569), GE 12.2 ms. Lower floor 18 of 3,582 and 5 of 960. All other rooms 0-5 skipped.
- But the menu fell to every second picture for 54 minutes after one late visit (GE 12.8 -> 17.8 ms). Likely cause: a skipped picture left its layer work to the next one, which was then too slow again. Today's code drops the work of a cleared layer: with every second picture skipped the stamps halve exactly (107,407 -> 53,656). To confirm on the next run.
- The check for exact letters (`tryKinds`) now runs in `gfxInit`, not in the middle of a picture.
- Long session (187 minutes, PSP-1000 memory): 5 checksums differ, c4 1 and c7 4, all from `0 < path_index` (path 0 counts as none); the Mac program with path 0 used up shows the same. `check_long.sh` expects them now.
- Builder: program byte for byte the same as ours; only the menu icon and background picture differ.

### Sleep and wake (2026-12-22, PPSSPP only)
- Waking counts from the first sign of it. "Resume complete" may come only with the next power event, minutes later; the music and the clock waited for it, and a PSP-1000 could stand still that long. If every event is lost, the calendar clock tells, because it goes on during sleep.
- No sleep in the middle of writing progress (`sceKernelPowerLock`); what is still to be written goes to the card before the PSP sleeps; the card is told to finish writing (`sceIoSync`). Log lines wait for the card up to 3 s.
- After waking the game pauses if he is in a level (3 steps later, so the pause menu has a picture). Not in talks, menus or cutscenes.
- The clock is set again if it is ever found below 330 MHz; the sound output is opened anew after 50 errors in a row, the music decoder after 25 failed tries.
- New button script `wake`: files closed, video memory wiped, clock down, no "resume complete" or a late one; title, two levels, a home, the credits. PPSSPP cannot really sleep, so the real PSP has the last word.
- Full test: 22 of 22.

### Menus (2026-12-22, PSP model and PPSSPP; the chip's times are estimates from counted points, fitted to times of the real PSP)
The user found opening the pause menu laggy. The menu itself was cheap; the step that opens it was not: 17.6 ms of CPU, plus two waits for the GE.
- The picture behind the menu is now copied by the GE inside the normal drawing list, without waiting and without the CPU touching every point. The search for unused surfaces (5 ms) is left out on the way into the pause menu and back.
- Times are kept as counts instead of lists, so the report about a room no longer sorts thousands of numbers (9 ms), and it is written 45 steps after the room was left. New line in the log: `enter ROOM took N ms, ...; then the worst step ..., GE ..., pictures skipped`.
- Text layers are copied only where they hold something (blocks of 8 x 4 points), and their five copies share the corners. Neighbouring pieces must share corners on a tilted copy: without that, rounding leaves gaps (seen as bright and black lines in the credits' names; fixed by `cellsOf`/`around`).
- Scan lines are drawn as lines without a texture, in every room: 1.6 -> 0.3 ms. The credits' light spots are drawn within their outline instead of the whole square.

| ms | opening | back | pause | title | controls | levels | score | unlock | credits | band |
|---|---|---|---|---|---|---|---|---|---|---|
| CPU before | 17.6 | 9.9 | 6.6 | 10.8 | 10.1 | 7.8 | 8.9 | | 9.2 | 9.2 |
| CPU now | 6.9 | 10.0 | 5.9 | 8.5 | 8.8 | 7.4 | 10.3 | | 9.5 | 10.6 |
| GE before | | | 6.0 | 16.3 | 15.5 | 9.8 | 11.7 | 9.8 | 19.7 | 9.7 |
| GE now | | | 3.8 | 13.3 | 8.6 | 7.2 | 9.8 | 7.2 | 14.3 | 8.9 |

Pictures against v1.0 (285, exact renderer): pause, level select, chapter, unlock and most others identical to the point; tilted text differs by rounding in up to 0.8% of the points; distance to the Mac's pictures the same or smaller (0.397/0.491/0.411/1.954% of points off; v1.0: 0.397/0.495/0.412/1.954%). Two level pictures had the first scan lines one row off in v1.0 and are right now.
Tools: `COUNT=1 ./build_psp.sh` (counts points, runtime/gecount.h), `tools/menus.py` (recordings of menus), `tools/gefit.py` (points to time).

### Pause menu again (2026-12-22, model and PPSSPP; the user still saw it lag on the PSP)
The change above only made the calculations faster. The PSP model and PPSSPP do not time the memory card, and the logs of the real PSP show 37-113 ms for changing rooms. Pausing is a change of rooms.
- The pause menu's room (28 bytes) was read from the card at every pause. It now stays in memory from the start: pausing and going on read nothing (counted: 0 reads).
- For 1.5 s after pausing or going on, the log is not written to the card. Before, that came within 0.2 s, in the middle of the opening.
- Lateness is forgotten when the menu opens or closes, so no pictures are left out to catch up.
- The menu is there at once instead of sliding in for 20 steps (the user's wish; `CHANGES` of objPauseUpdated in tools/project.py). Closing is unchanged. It can also be closed at once now; before, only after the 20 steps.
- Expected results of the scripts `modern`, `dpad` and `fight` are new: shorter pauses, so other random numbers. Same rooms in the same order.

### Screen tearing (2026-12-22; somebody playing on the PSP thought there was a lot of it)
- Possible before, on a real PSP: the game waited for the refresh and then changed the picture itself. The sound threads go first; if they held it up for longer than about 0.8 ms, the change came while the screen was being drawn. How often is not known: mixing was only ever timed in PPSSPP (0.16 ms per 11.6 ms).
- Now the change is handed over before the wait and the system makes it at the refresh (`show` before `vblank` in gfx_ge.cpp). No picture comes later or earlier than before.
- Checked in PPSSPP with a throwaway build that held the game up for 3 ms after every refresh: 12300 of 12300 pictures changed at the refresh, none missed. 0 of 207 checksums differ.
- The log line "refresh noticed too late N times" counts the moments that would have torn before.
- Not tearing, and unchanged: the scan lines jump to a random place at every step (as in the original), and with the view tilted by a degree or so, straight lines get steps of one point that wander along.

### Pull requests of entitybtw (2026-12-29, PPSSPP only)
Merged: #4 (change the buttons, own layouts), #7 (score and ammo text with upright letters), #8 (title music), #11 (`trace` file, room for tall surfaces), #13 (every locked chapter says LOCKED), #14 (sound ends cleanly), #17 (tests with PPSSPPHeadless), #18 (memory of paths, grids, checkpoints and lists).
- Changed after merging: bindings of CLASSIC were saved but dropped at the next start; `PPSSPP_BIN` now goes before the PPSSPP in Applications; `data/gmx` is as published again (the branches had taken the full stops from the part titles, and make_port.command then no longer accepts the copy: `tools/source.sha256`).
- Path numbers begin with 1 now, so the first path of a run no longer counts as none: of the 40 recordings made with v1.3, only c4 (1) and c7 (4 checksums) differ, the two check_long.sh knew about.
- Checks: 20 chapters played and 20 cleared, on the Mac and in PPSSPP (chapters with 32 MB, clears with 24 MB), 159 rooms, random buttons with the memory checker, collisions, 164 pictures in both renderers, 20 button scripts with both memory sizes, 187 minutes in one run with 24 MB (least free 5253 KB): all passed. The system keyboard for layout names was opened, used and closed in PPSSPP. Nothing of this has run on a real PSP yet.

### Fades and night light, from pull request #9 (2026-12-29, PPSSPP only)
Taken from #9 and written anew: the end of the fades to black and the size of the darkness. Not taken: its pause menu (the menu stays there at once), score screen, room for the pause picture and the changes to how pictures reach the screen.
- 24 fades left their room without drawing themselves and the whole room flashed up for one picture. The black is drawn in the fade's own place, not over everything as in #9: on the stairs the player stays visible, as in the rest of the fade, and the marker `fadeEnd` is not needed. objEffector and objDevolver end in black by themselves; objEffectorHospital was missing in #9.
- Of 1582 room changes in the 40 recordings, 213 flashed before and 0 do now. No checksum differs.
- The darkness is 512 x 304 in the tutorial, the dreams and sequence 12. With the player at 25 places of the tutorial, 16 pictures had a lit strip at the edge before; none has now, compared with a darkness of 768 x 512.

### Open issues (2026-12-29, PPSSPP only)
- #2, "0 pts": points are multiplied by 1 + the armed enemies who have noticed the player. The published source kept the 1 only as a comment (objSurfacer) and its new script scrGetFactor began with 0. 9 of 571 point texts in the 40 recordings said +0pts, now none. Kills give more points than in v1.4, so grades and unlocks come sooner; the results page lists more and stays up longer (four older recordings go another way from there on).
- #3, own buttons and lock-on on TRIANGLE: in the game since v1.4. Checked: the pointer stays on the enemy while walking, a second press lets go.
- #15, aiming with the stick: UP or DOWN on the Controls page, for every layout (`aim.dat` in the save, `aimstick 1` in controls.txt). The stick aims at any angle, with the smaller assist of the stick; the buttons that aimed walk. D-PAD: the D-pad walks, and these buttons do what the pushed stick did (lock, look, finish). Only while he can walk: talks, menus and the mask choice keep their buttons. Test: "stick" in check_pads.sh; in tests/hm.cpp `layout modern 1 1`, also with own buttons: `layout modern 1 0 lock triangle`.
- #15 also tells of a PSP-1000 at 222 MHz: it runs, with drops. Nothing was changed for that.

### Fork optimizations and updated Modern / D-Pad presets (2026-12-30, PPSSPP only)

- Brought the remaining fork work into upstream: the display and pause-menu optimizations (filling the two spare scanlines at the top and bottom from the edge rows, full-resolution pause snapshot in video memory, pause font pinning/warming, presenting the last drawn picture when a step changes room, score-string and text fast paths, surface edge clipping), the memory-slot reuse for pause screenshots and pictures, the PSP icon/background generator with its fallback artwork, and the updated **Modern** and **D-Pad** presets (the PSP demo controls: analog stick walks and D-pad aims in Modern; D-pad walks and analog stick aims in D-Pad) while keeping **Classic** as a selectable built-in preset.
- Kept the fork's game-source titles without full stops (`PART ONE`, `PHONECALLS`, `PART TWO`, ...) and updated `tools/source.sha256` to that source tree; the affected `credits` and `skip` button expectations were refreshed.
- Aiming with the stick remains available on Up / Down and via `aimstick`: in Classic the stick aims and the face buttons walk; in Modern / D-Pad it swaps the stick and D-pad roles. Saves from both layout formats load (layout + optional language in `layout.dat`, or `layout.dat` + `lang.dat`), and `aim.dat` is kept.
- Checks on the updated tree: Mac and PSP builds pass; `tests/data.py data right`; 4 of 4 lifts; translation 9628 runs 0 differ; Metro replay 0 of 207 checksums differ on the Mac; 21 of 21 button scripts pass in PPSSPP (including Classic and stick-aim checks); 164 pictures in 44 rooms compare cleanly. No real-PSP test was run.
