# Hotline Miami 1 on PSP-3000: full port plan

Updated 2026-12-21. **Phase 0 (speed) passed on the real console.** Phase 2 (the Metro on the PSP) has started, see section 11. Phase 1 step 1 (translator) is done: all scripts and events
compile for the Mac and the PSP. The game is not playable yet.
Test details: [RESULTS.md](RESULTS.md).

Source: the Studio 1.4 project in github.com/Pi0h1/HotlineMiami.gmx (commit d7dc510), a community conversion. It is
non-commercial and not open source. Its code, its assets and the C++ we generate from it are never published.

## 1. Goal and scope

- The main game, start to finish, on a PSP-3000 (and other 64 MB models) with custom firmware.
- 60 game steps a second, 60 fps drawing. 30 fps drawing is the fallback, never slower game logic.
- Same rules, timing and enemy behaviour as the source project.
- In: every room in the project's story order (rmTutorial to rmBikeEnding), masks, weapons, scoring, biker chapters, puzzle ending.
- On hold until the port is fully done, as an optional bonus: rmHighballer and the community rooms (rmNew*, Cocaine Cowboy).
- PSP-1000 (32 MB): built in, the same program; not yet tried on a real one, see PSP1000.md.
- Out: Vita, Steam, leaderboards, video capture.

## 2. What we know

| Measured on the PSP-3000 | Result |
|---|---|
| Full floor, 18 enemies (game test code + drawing, one after the other) | about 6 ms of 16.7 |
| 30 alert enemies, a kill every 10 steps | about 8.4 ms average, 10 ms at the 99th percentile |
| Enemy AI, 30 enemies | 0.17 ms average (original method: 6.4 ms, worst 86 ms) |
| Preparing the draw list | 0.7-1.3 ms |
| Graphics: background / floor / blood layer / sprites (worst case) | 0.6 / 0.8 / 2.8 / 2.1 ms |
| Media Engine vs main CPU, same job | same speed |
| Media Engine hand-off | 0.04 ms |
| Media Engine results after the cache fix | 8 of 8 runs correct |

| Measured in the source | Result |
|---|---|
| Code | 4,895 pieces, all parse; 184 engine functions; no shaders, no runtime-generated code |
| Content | 861 objects, 425 scripts, 159 rooms, 1,504 sprites, 75 sounds, 29 songs |
| Objects running step code | 22 of 147 in The Metro's entrance, 75 of 340 in rmHighballer |
| Objects with draw code | 139 of 147, 292 of 340. Mostly "sprite plus shadow" |
| Sound effects | 15.7 MB of 44.1 kHz WAV; 577 play calls, 3 looping |
| Music | 29 songs, 203 MB of OGG |

The last test was hand-written code. **How fast the translated scripts run is now the biggest unknown.**

## 3. Time budget per step (targets, 16.7 ms)

The main CPU and the graphics chip will work at the same time (graphics one frame behind), so each has its own budget.

| Main CPU | Target | | Graphics chip | Target |
|---|---|---|---|---|
| Translated scripts and collision | 8 ms | | Floor, blood, sprites | 7 ms (measured 5-6.5) |
| Draw preparation | 1.5 ms | | HUD, text, lights, fades | 4 ms |
| Sound, music, input, files | 1.5 ms | | Spare | 5.7 ms |
| Spare | 5.7 ms | | | |

## 4. Decisions already made

- C++, generated from the GML by our Python translator. The same C++ builds on the Mac for debugging.
- Position maps for sight and walls, area labels for unreachable goals. Enemy AI stays on the main CPU.
- 32-bit colour, 32 px floor and blood cells, one shared palette per room, one blend state for sprites, shadows and glows.
- Settled blood and bodies are stamped once into a 16-bit room layer.
- 480x272 view, one room pixel per screen pixel.
- Every speed claim comes from the PSP. PPSSPP is for correctness only.

## 5. The four processors

| Processor | Good at | Limits |
|---|---|---|
| Main CPU, 333 MHz, with vector unit | Everything | The only one that can make system calls |
| Graphics chip (GE) | Sprites, blending, subtract and add effects | Small texture cache; large quads are slow |
| Media Engine (ME), second CPU | Self-contained C jobs of 0.2 ms or more | No vector unit, no system calls, separate cache. **Sony's MP3 decoder also runs here** |
| Virtual Mobile Engine (VME), the "third core" | Long runs of multiply and add on 24-bit integers | Driven by the ME, 8 KB buffers, no branching. Tools are months old |

### Definitely use

| What | Where | Why |
|---|---|---|
| All drawing, one frame behind the game logic | GE | Largest gain available: about 5-6.5 ms of waiting becomes usable CPU time. Costs one frame (16.7 ms) of display delay, so check the feel |
| Music as MP3 through Sony's decoder | ME | Proven firmware path. The ME does the decoding; the main CPU only feeds it |
| MIST as the only way to run our own ME jobs | ME | Works on the user's PSP-3000 and is designed to keep Sony's decoder and sleep mode working |

### Experiments, in order

Each one has a main CPU version that ships first. The ME or VME version replaces it only if it passes on the real PSP.

| # | Experiment | Where | Possible gain | Passes if |
|---|---|---|---|---|
| E1 | Music + our ME jobs + sleep/wake together | ME | None by itself; unlocks E2-E5 | 30 minutes without a click, hang or wrong result, including 5 sleep/wake cycles |
| E2 | Draw preparation: culling, rotation, batching, writing the GE list | ME | 0.7-1.3 ms today, more once HUD and real draw code exist | Main CPU saves 1 ms or more, picture identical |
| E3 | Sound effects: unpack ADPCM and mix | ME | Under 1 ms (estimate) | No clicks with 16 voices and music; main CPU saves 0.3 ms or more |
| E4 | Path overflow: only when many enemies ask at once | ME | Removes rare spikes (up to 17.6 ms seen in the stress test) | No step over 16.7 ms in the all-alert test; results at a fixed one-step delay |
| E5 | Unpacking the next floor during play | ME | Shorter loading, not frame rate | Floor change under 1 second |
| E6 | Sound mixing | VME | Under 0.5 ms of ME time (estimate) | Beats E3 by 2x and sounds identical |
| E7 | Batches of sprite rotation | VME | Small; the main CPU's vector unit may do better | Beats the vector unit, transfers included |
| E8 | Low-resolution light or noise layer | VME | Only useful if the GE runs out of time | GE total drops by 1 ms or more |

E1 goes first because Sony's decoder and our jobs share one processor: a long job of ours can starve the music.
Keep each job under about 2 ms to start with, and never run one while a decode call is waiting.

Honest expectation: E2 is the one most likely to matter. The VME is worth trying for sound, but **the port must not depend on it**.

### Do not offload
- Enemy decisions, collision, scoring, or anything that uses random numbers: order matters, and it branches too much.
- Sight checks: already 0.17 ms. The hand-off would eat most of the gain.
- Blood stamping: the GE does it without the CPU.

### Rules for ME and VME jobs
- Results are used at a fixed step, never "when ready", so a replay is identical with the ME on or off.
- Shared data is aligned to and sized in whole 64-byte lines, with a compile-time check. This caused our one ME bug.
- Every wait has a timeout. On failure the game switches to the main CPU version and logs it.
- Load Sony's audio modules after MIST has started (its readme requires this).

### Tools to add
- PPSSPP 2.0.1 (16 December 2026) includes Media Engine emulation for homebrew. We have 1.20.4. It is off by default and
  needs the PSP's own firmware files for mcidclan's libraries. Our MIST code is untested in it.
- vme2-next-level (MIT, active): writes VME programs in a readable form and has an emulator, tested on Linux only.
- psp-virtual-mobile-engine-ext (MIT): working VME samples for Slim models. Credit mcidclan wherever we use this work.

## 6. How the port is built

    .gmx project -> gml2cpp (Python) -> C++ + per-room asset packs -> runtime -> EBOOT.PBP
                                              same C++             -> Mac build for debugging and replays

**Translator.** Objects become structs with plain fields. `with`, `other` and inheritance become typed loops over
per-object lists. Variables that hold both text and numbers (24 names) get a slower tagged type.

**Runtime.** Instances, GameMaker event order, collision, paths, alarms, sprites, text, views, random numbers, files.

**Hand-written replacements** for slow or PC-only scripts: sight, solid switching, blood surfaces, the lighting and
disco surfaces, fades, mask menu, score screens, and objPlayerShieldController (missing from the source).

**Draw shortcuts.** The translator recognises "sprite plus shadow" draw code and sends it to the fast list with no script call.
Subtract effects (fades, disco lights, vignette) use the GE's own subtract mode as separate batches.

**Memory.** One floor's art at a time: about 1.5 MB in the test rooms plus up to 2 MB of blood layer. Sound effects become
ADPCM, about 4 MB, and stay loaded.

**Restart.** `game_save`/`game_load` checkpoints become an in-memory copy of live objects and the blood layer.
Target: under 0.3 seconds, because instant retry is central to the game.

**Controls.** Start from the project's Xbox scheme with lock-on. Stick moves; face buttons aim in 8 directions; R attacks;
L picks up or throws; D-pad up locks on; D-pad down executes. (Since 2026-12-22 the first of three layouts, see RESULTS.md.) This is the main design risk, so it is tested as soon as combat works.

## 7. Phases

Each phase ends with something to run. Do not start the next one until the gate passes.

**0. Speed gate. DONE.**

**1. Translator, on the Mac**
1. Translate every script and object; everything compiles. **DONE 2026-12-20**, see RESULTS.md.
2. Runtime core: load a room, walls, player movement, camera, drawing.
3. Combat: weapons, enemies, doors, blood, death, restart.
4. Replays: record input, play it back, compare a checksum every step.
- Gate: The Metro plays from start to finish on the Mac.

**2. The Metro on the PSP**
1. Same code on the console, drawing one frame behind. Replays must match the Mac step for step.
2. Speed of the real scripts, logged by event and by object.
3. Controls test with 2-3 layouts.
4. Music and sound on the main CPU, then **E1**.
- Gate: 99% of steps under 16.7 ms, no replay differences, and the user is happy with the controls.
- If scripts are too slow: rewrite the worst few by hand, then E2, then 30 fps drawing.

**3. Offloading**
1. E2, E3, E4 in that order, each as its own small PSP test first. Keep what passes.
2. E6 if E3 passed and time is left. E7 and E8 only if a measurement asks for them.
- This phase can be skipped if phase 2 has time to spare.

**4. The first four chapters**
- Menus, tutorial, dream scenes, home scenes, mask choice, score screens, unlocks, saving.
- Gate: a new game plays through chapter 4 without leaving the console.

**5. The whole game**
- Remaining levels, dogs and bodyguards, bosses, hospital, van and biker scenes, biker chapters, puzzle ending.
- Gate: a complete playthrough; every room visited by an automatic test; no room over the time or memory budget.

**6. Polish**
- Loading times (E5), sleep/wake, Memory Stick removal, long sessions, battery, brightness of dark scenes.
- An installer that builds the game from the player's own copy of the source project. We ship tools only.

## 8. Testing

| Check | Where | When |
|---|---|---|
| Scripts and rules | Mac: replays, all-room load test | Every change |
| Picture | PPSSPP against the Mac reference | Every drawing change |
| Mac and PSP agree | Replay checksums on the PSP | Every phase |
| Speed | PSP only, log and screenshots from the card | Every phase and experiment |
| Feel | User plays it; compared with the PC game | From phase 2 on |

## 9. Main risks

| Risk | Plan |
|---|---|
| Translated scripts too slow | Measured early in phase 2; hand-write the worst, then E2 |
| GameMaker details differ (event order, rounding, random numbers) | Replays, plus side-by-side checks against the PC game |
| Twin-stick aiming on one stick | Several layouts, tested as soon as combat works |
| Music and our ME jobs collide | E1 before any other ME work; everything has a main CPU version |
| Effects cost too much graphics time | 5.7 ms spare; simplify the light surfaces first; swizzle the blood layer (its cost is 2.8 ms) |
| Conversion differs from the original game | Compare with the user's PC copy or the .gmk/.gm81 files |
| VME tools change or break | Nothing depends on them |

## 10. Answers from the user (2026-12-20)

1. The user owns the game on a Windows PC, so side-by-side checks are possible there.
2. Bonus and community rooms are on hold until the port is fully done. They are an optional extra.
3. Still open: is one extra frame of display delay acceptable? Decided by playing both versions in phase 2.

## 11. Next step

Everything that can be tested in PPSSPP is built (state in RESULTS.md, third audit). What is missing is the real PSP: the last run there (run 5) is older than sound, saves and most speedups. Its CPU took 2.7-3x PPSSPP's time.

(On the card since 2026-12-22, full5.log, old tests removed. Waiting for the user to play.) Copy HOTLINE, HMBENCH and HMPACKED: EBOOTs, `data/*.z`, `data/music`; remove the old `data/{meta,rooms,tex,sound}.bin`. Also HMBENCH6 (chapter 6, slow steps logged). Then, about 30 minutes:

| # | Do this | It answers |
|---|---|---|
| 1 | Start the game, time it to the title | loading, music decoder |
| 2 | Listen, change the volume, leave with Exit Game, start again | menu speed, save on exit |
| 3 | Play The Metro to the score screen: crackles? music ducking? aiming? | sound, room times, controls |
| 3b | Controls page: play a floor each with MODERN, CLASSIC, D-PAD; assist on and off | which layout stays the default; does R ever finish when a swing was meant; does the stick drift |
| 4 | Pause and go on, twice | screen copy, blood stays |
| 5 | Sleep in the middle of a floor, wake, walk straight to the next floor | card and music after sleep |
| 6 | Leave with HOME while music plays, start again | clean exit |
| 7 | HMBENCH, then HMBENCH6, no input | speed with sound on, same as the Mac |
| 7b | Start "Hotline Miami (packed)" and reach the title; compare its start time with the normal one | may the packed program (1.4 instead of 4.4 MB) replace the normal one |
| 8 | Put an empty file `direct` next to the EBOOT, play a floor; remove it, play it again | is one refresh less delay worth making standard |

What to look at in the first log: "letters: exact" (expected; "plain" = the chip cannot do the exact letters), the `decoder` line, `stack left N, music M`, `music late/gaps/slowest read`, and the GE time of rmMenu, rmScoreDetails and rmCredits (credits: rebuilt, by estimate fine now; a line "plain text from now on" means the exact letters were too slow in that room).

Every start deletes the old log.txt: copy it off the card after 2, 5 and 6. If it hangs at the start, an empty file `nosound` tells whether sound is the cause.

After that: E1 (Media Engine next to the music decoder) only if the busiest floors go over 16.7 ms.

Carry forward:
- Three lines mix `and`/`or` without brackets (objBoss4, objGirlfriend, objPlayerMouseHouse). We read them left to right.
  Check against the PC game.
- Comparisons use Studio's 0.00001 tolerance, and random numbers use our own generator, so exact rolls differ from the PC game.
- Whole-pixel collision, event order and same-depth order follow our knowledge of Studio 1.4. Check by eye against the PC game.
- `game_save`/`game_load` checkpoints live in memory only: leaving in the middle of a chapter loses that chapter. Unlocks, scores and volume are in `save.dat`.
- `gfx_soft.cpp` is the Mac reference picture; `gfx_ge.cpp` is the PSP version. Compare them with `tools/near.py`.
- Our own edits to the game's code are listed in `CHANGES` in `tools/project.py`.

## 12. Building from someone's own copy (checked 2026-12-21, on the user's GOG copy)

- `HotlineMiami_Original.exe` is GameMaker 7.0 and can be read completely (experiments in `tools/gm7`, not a finished tool): magic 1234321 + 700 at 1980000, then settings, a loading picture, D3DX8.dll, and one zlib block. In it: two counts (1716, 826), filler, a seed (26154), filler, data. Byte = table[byte] - position, the table made from the seed (GameMaker 7 project scheme). Scripts are zlib + one fixed letter swap; object code is plain; pictures are zlib BGRA with width, height, length in front.
- Against our source project: pictures 8,942 of 9,662 identical (most of the rest is the pig character of the bonus content), rooms 144 of 159, objects 839 of 861, sounds 67 of 75, scripts 371 of 425 there, 283 word for word, object code pieces 1,691 of 2,111 word for word. What is missing is mostly Steam code and the later Studio/menu patches.
- `HotlineMiami_GL.wad` (header size, count, then name/size/offset) holds the music plus PhyreEngine files of the later rewrite: only useful for music and sounds.
- Not known: whether the Steam copy includes the original program.
- Verdict: a tool that needs only the owner's copy looks realistic for the original program (first thought: possible but risky). Work left: turn the experiments into an exporter that writes the same data as `export_pack.py`, translate GameMaker 7 code (no Studio functions), and redo our changes on the older menus.

**Decision (user, 2026-12-21):** the builder uses only the public GameMaker source, for personal use, not distributed: `make_port.command`. Reading the 2012 program stays an unused option.
