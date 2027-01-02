# Tasks

Goal: the whole game, native on a stock 2 MiB Saturn, for one or two players.

**Size:** the objects of all stages take at least 9,200 instructions of 68000 code, the bosses 2,500.

**Now:** all stages of zones 0 to 5 play in the emulators through the game's own translated code. On a real Saturn only the earlier solo stage was tried. **Next:** docs/engine.md, steps E5, E6f and E7, which cover T1 to T6 and O1 to O8. The rest of P4 goes along with it.

How to read this list:

- Work goes from top to bottom unless a row names something it needs. Each task ends with a check against the original, a frame time, a line in research_log.md and a commit.
- "Exact" means equal to the original in recorded play, with pads as the only input, in Chevoz and Mednafen, NTSC. PAL is in the backlog.
- Rows marked **?** rest on general knowledge of the game and not on evidence here yet. They are settled when the row is started.
- Rows marked **Owner** need a decision or a console first.

## P. Plan with facts

- [x] P1. Inventory of the whole game from the ROM: docs/contents.md. The few **?** marks left are small and belong to their own rows.
- [x] P2. How the remaining game code is moved over. **The owner chose the mix, 2026-12-30:** machine-made code as the base, hand-written code for movement, drawing, sound and slow parts. See docs/porting.md.
- [x] P3. Full memory and disc budget: worst stage for work RAM, sprite memory, background memory and sound RAM, with the biggest pair of characters and a boss. Needs P1. Include the item that enlarges a player to fill the screen. Done on paper: docs/budget.md. It fits if character art is loaded picture by picture, and enlarged sprites must be cropped.
- [ ] P4. Recorded inputs for the rest of the game. `make tours` records the first 30 seconds of 29 acts and eight boss scenes and compares the translated code with them, all exact. The same recordings in MAME are exact too. Still needed: longer routes to the end of an act, bosses beaten by play, the special stage and menus.

## T. Two players and the tether, the heart of the game

- [x] T1. Partner on screen in the opening stage: his entry scene, animation, sprites. The partner's movement and the tether's pull are already exact, see docs/motion.md.
- [x] T2. Draw the tether and its rings, with its stretch. The original scales it, see docs/composition.md.
- [ ] T3. Partner played by the computer, with chasing and catching up.
- [ ] T4. Partner on pad 2, for two players, with joining and leaving.
- [ ] T5. Hold, throw and call back the partner, and what it costs.
- [ ] T6. Camera, map edges and pausing for two players.
- [ ] T7. Movement lines that no recording has reached yet: 41 of 582, listed in docs/motion.md.
- [ ] T8. Console test: the opening stage with two pads, start to end. **Owner**

## O. Objects and rules of play

- [x] O1. Object system: loading from the stage's list as the camera moves, updating, drawing, removing.
- [x] O2. The 5 object kinds of the opening stage besides rings. It has 13 of them.
- [ ] O3. Item boxes and their effects, among them shrinking, growing, shield, speed, invincibility and swapping partners. **?**
- [ ] O4. Being hit, losing rings, combining rings, falling out, running out of time. **?**
- [x] O5. Score, bonuses, stage end and its results screen.
- [ ] O6. Springs, platforms, conveyors, switches, doors and other shared objects.
- [ ] O7. The 11 object kinds used in three zones or more, of 96 in all, and enemies shared by several stages, with their animation and effects.
- [ ] O8. Opening stage complete: from title card to results, with one or two players, exact.

## C. Characters

- [x] C1. Animation and art for every playable character. All of them load and draw in `saturn/play`.
- [ ] C2. Their special moves. Knuckles' glide and climb are done. Then wall running, ceiling walking, air dash and flight. **?**
- [ ] C3. Changing characters at run time, with art loaded from disc without a visible wait.
- [ ] C4. Every pair of characters checked for memory, drawing time and tether behaviour.

## S. Stages

- [ ] S1. General stage converter: any stage from the ROM into a pack, checked by picture. Today's converter handles one stage.
- [ ] S2. Background effects: line and column scroll, water, colour cycling, and each stage's time of day.
- [ ] S3. Introduction, 5 acts, whose first is the opening stage. Then Training, 4 acts.
- [ ] S4. Botanic Base: 5 levels at 4 times of day, own objects and enemies. Boss with an introduction scene.
- [ ] S5. Speed Slider: 5 levels at 4 times of day, own objects and enemies. Boss with an introduction scene.
- [ ] S6. Amazing Arena: 5 levels at 4 times of day, own objects and enemies. Boss with an introduction scene.
- [ ] S7. Techno Tower: 5 levels at 4 times of day, own objects and enemies. Boss with an introduction scene.
- [ ] S8. Marina Madness: 5 levels at 4 times of day, own objects and enemies. Boss with an introduction scene.
- [ ] S9. Final boss: zone 7 act 2, with its introduction. Larger than the screen, so its drawing needs a test first.
- [ ] S10. Wrapping levels and levels larger than background memory.
- [ ] S11. Speed: every stage at full speed at its busiest moment, with two characters and all enemies. Use the second SH-2 only if this needs it.

## X. Special and bonus stages

- [x] X1. Drawing test for the 3D special stage on Saturn. `tools/special.py` draws the original's own polygons with VDP1: at most 18.2 ms of the 33 ms that a picture has, in three pictures of course 0 and two emulators. Not in it: the 3D arithmetic, players, spheres, score, the planes behind and the line walls. See docs/composition.md.
- [ ] X2. Special stage rules, controls, objects and rewards. Steps in docs/special.md, all 8 done in the emulators: the original's own program runs on the Saturn with the same memory and polygons as on the host, with sprites and background, 8 ms of 33 for a picture. Shown at 60 pictures a second in the emulators, the game still at 30 steps. Live pads, song, effects and both ends of a course work in Chevoz. The ring at an act's end leads in, and the game goes on after it with the result. Open: a console, a partner with their own pad, a won course by play.
- [ ] X3. Six special stage courses, and the same with line walls, for one and two players.
- [ ] X4. Bonus stage. docs/bonus.md. On the disc, from a big ring inside an act and back, in two emulators with memory equal to the host's. Open: a console, and a shorter way back (two to three seconds).

## G. Around the stages

- [ ] G1. Boot, SEGA screen, title and attract demos. Steps in docs/front.md. All run on the host, and the SEGA screen and all five demos are exact there. SEGA screen and title run on the Saturn in both emulators, equal to the host and looked at beside the original. The discs start there now, and the menus lead into a new game (docs/front.md). The demos are also a free test: they must play out the same.
- [ ] G2. Menus: title menu, options, save slots, training stage choice, sound test. All on the disc and looked at beside the original. Open: colour test, deleting a slot, two pads, and the sound test's keys and effects while a song plays.
- [ ] G3. Player select, mode 0x48. On the disc with Play Style and Combi Select, one path checked. How a partner is picked **?**
- [ ] G4. World Entrance, zone 7, with 2 object kinds. How it picks the next stage and time of day **?**
- [ ] G5. Title cards, results, pause menu, continue and game over. Title cards, results and pause work in acts.
- [ ] G6. Two endings, chosen by FFE27A, and the credits.
- [ ] G7. Saving to the Saturn's memory, with several slots, and a full or damaged memory handled safely.
- [ ] G8. Two player modes outside the main game, if there are any. **?**

## A. Sound

- [ ] A1. Every song in its place, with its changes, fades, jingles and how it resumes afterwards. All 41 songs already play.
- [ ] A2. Every effect in its place. All 68 already play. Decide on effects that mute a music channel in the original.
- [ ] A3. The six effects that measure least like the original, listed in docs/audio.md.
- [ ] A4. Sound memory per stage: song, effects and samples together. Needs P3.
- [ ] A5. Optional: real recordings streamed from disc in place of the sampled instruments. The audio disc of `make audio` is ready to test this on a console. **Owner**

## V. Versions

- [ ] V3. Saturn extras such as button layout or widescreen are out unless the **Owner** asks.

## D. Disc and shipping

- [ ] D1. One disc with all stages: file order, load times, loading without silence, and no dead end when a read fails.
- [ ] D2. Builder that makes the disc from the player's own ROM with one command. No game data is ever shared.
- [ ] D3. Move the test discs that still use the library's reader (song, scene, audio, bench) to saturn/common/disc.c, or drop them.
- [ ] D4. Soft reset, return to the console menu, pads pulled out during play, 3D and six button pads.
- [ ] D5. License and credits for this repository. It has none yet. **Owner** picks.
- [ ] D6. Documentation for players and builders, and a release.

## H. On a real Saturn

- [ ] H1. Numbers from the report screen of KC1-STAGE (L, R and Start): LATE, WORST and disc faults. Also console model and region, drive emulator, and whether a cartridge was in. Any next kit will do. **Owner**
- [ ] H2. A kit after each of T8, O8, each stage, X1 and G7. Later kits should keep both pads' buttons on screen, so that one photo shows them.
- [ ] H4. A pressed or burned disc in a real drive. A drive emulator hides seek times. **Owner**
- [ ] H5. The whole game played through by one player and by two. **Owner**

## Q. Testing and upkeep

- [ ] Q6. Sessions of several hours without a stop, in an emulator and on a console, to find slow failures.
- [ ] Q7. Delay from button to picture on a console, next to the original's.
- [ ] Q1. One command that runs every check without a window and prints one summary. It takes several commands today.
- [ ] Q2. Run `make test` on every push.
- [ ] Q3. Random pads over each new stage, as was done for the first one.
- [ ] Q4. MAME check for the special stage, the European edition and pictures, see docs/state.md.
- [ ] Q5. Compare emulator timing with a console where the two emulators disagree, see docs/composition.md.

## Backlog: PAL

Set aside by the owner on 2027-01-01: the release is for NTSC consoles, and there is no PAL console to test on. Programs still detect PAL, and the checks that ran there before stay available with `--pal`. New work is checked on NTSC only.

- [ ] V1. Japan/USA and Europe: list all differences and decide which to ship.
- [ ] V2. PAL speed: keep the original's slower speed, or correct it.
- [ ] H3. A PAL console or a console set to 50 Hz.

## Done: feasibility, first playable stage and console test

1. [x] Establish private edition fingerprints, reproducible host route, linked SH-2 diagnostic and two no-cart emulator checks.
2. [x] Cross-check the decoded state with a second 32X source. MAME agrees on all five recordings, solo and partner play, see docs/state.md. Its BIOS files came from the owner.
3. [x] Capture partner play and the special stage, separate the layers, benchmark composition and measure PAL and NTSC apart. See docs/composition.md. Partner play is also reached from power-on. The special stage was entered by a private patch.
4. [x] Master-SH-2 movement slice, exact against decoded checkpoints, profiled. No slave work needed. See docs/motion.md for states outside the slice.
5. [x] Host pack writer and bounds-checked C reader, with corruption, transition and cold read tests and the two-bank gate. See docs/pack.md.
6. [x] Verify cold boot, two pads, pacing and sound on a physical Saturn. On 2026-12-30 the owner ran the kit KC1: both discs work, both pads respond, the stage runs and sounds right. The owner dropped the streamed audio disc. The numbers and console details moved to H1.
7. [x] Choose the music source. On 2026-12-28 the owner rejected FM imitation on the SCSP, then heard version C and chose it: the SCSP plays samples of the game's own instruments. See docs/audio.md.
8. [x] Measure VDP2 bandwidth and VDP1 texture memory on real stage frames. `make scene` draws five captured frames, see docs/composition.md. The special stage was not drawn, and an unpatched route to it is optional.
9. [x] Record every song privately without effects and find its loop point (`make music`). See docs/audio.md.
10. [x] Build sampled playback for all songs, with looped samples so that they fit sound RAM beside the effects. All 41 pass in Chevoz and Mednafen, and the owner approved the sound. See docs/audio.md.
11. [x] Play the recorded sound effects on the SCSP, in the sound RAM that task 10 leaves. Passes in Chevoz, and in Mednafen NTSC and PAL. See docs/audio.md.
12. [x] One playable solo stage without enemies, chosen by the owner on 2026-12-28. Built, with rings, score display, song and effects, and exact in five recordings in both emulators, see docs/stage.md. The owner played it on their Saturn on 2026-12-30: "Everything seems to be fine."

## Deferred enhancements

The [Original / Saturn / Extras design](docs/enhancements.md) is outside the ordered port tasks. Skip this section when choosing the next port task. No release or hardware check depends on it.

- [x] OPT-1a. [Prototype animation inventory](docs/prototype-audit.md), playback sample and effort assessment.
- [ ] OPT-1b. Deferred until Mighty is documented in C1 and enhancements resume. Compare both roles, timing and grip positions, then count missing frames. No runtime changes.
- [ ] OPT-2. Deferred [Saturn visual trials](docs/enhancements.md#saturn-visual-proposals). Start with one sunset and compare memory, timing and readability with effects off and on.
- [x] OPT-1c. Reviewed prototype palettes, body sequences and ring turns privately. Playback studies do not settle OPT-1b or prove unused states.

### Optional work queue

Use the [handoff](docs/optional-work.md) only when asked to resume enhancements. Resume with OPT-1b once Mighty is documented in C1. All dependencies below point one way from optional work to the port. Each idea can be declined independently.

#### Sonic and Tails

- [x] OPT-1d. [Two-pad playback and role checks](docs/prototype-audit.md#opt-1d-two-player-playback). Both players can charge, carry and throw. Ring turns resolved in OPT-1e.
- [x] OPT-1e. [Spike damage triggers both turns](docs/prototype-audit.md#opt-1e-ring-turns-after-spike-damage). Layer timing checked. Flight and overhead roll remain unconfirmed after targeted checks.
- [ ] OPT-3. After OPT-1b/e, estimate a fixed pair, Sonic using Mighty’s rules and full roster entries separately. **Owner** chooses scope, moves, unlocks and acceptable gaps before runtime work.
- [ ] OPT-4. After OPT-3, design an optional private asset pack. Test missing, mismatched and truncated input. Original must boot with no prototype files.
- [ ] OPT-5. After OPT-4, Mighty in C1/C2 and T1–T6, test Sonic using Mighty’s rules if chosen. Compare identical inputs in both slots, including wall contact, throw and recall.
- [ ] OPT-6. After OPT-4 and T1–T6, test Tails in both slots with independent tails and ring grip. If flight is approved, check lift, fatigue, release and route shortcuts separately.
- [ ] OPT-7. After both characters and O8, try Project Crackers as a fixed-pair Extras challenge. Finish and retry with CPU and pad 2, then return without changing Original.
- [ ] OPT-8. Only for approved roster additions, after C3/C4 and G3, cover selection, portraits, swaps, all legal pairs, World Entrance, special/bonus stages, results and endings. Check both player orders and disc loads.

#### Modes and extras

- [ ] OPT-9. After G2/G7, prototype Original, Saturn and Extras navigation. Test clean boot, missing extras, back, reset and separate persistence with full or damaged storage.
- [ ] OPT-10. After G3 and OPT-9, offer direct partner selection in Saturn mode. Test cancel, both pads and return to the original selection rules.
- [ ] OPT-11. After OPT-9, define approved unlocks. Consider all six Chaos Rings as a reward condition. Test new, partial and complete saves without rewriting Original progress.
- [ ] OPT-12. After O5 and OPT-9, Time Attack with records by stage, pair and rules. Verify retry, ties, timing across regions and persistence. Evaluate ghost size and replay drift separately.
- [ ] OPT-13. After S4–S9 and G5, Boss Rush. Check encounter resets, timer, retry, defeat and completion.
- [ ] OPT-14. Museum. Outline prototype history and port comparisons, source each claim and use only approved material. Test browsing and missing exhibits.
- [ ] OPT-15. After S1 and O8, try one Encore layout with remixed objects. Verify both players can finish and the original layout remains exact.
- [ ] OPT-16. After T4–T6 and G8, try a two-player competitive challenge. Define scoring, ties, rematch and disconnect behavior.
- [ ] OPT-17. After T4–T6, try Perfect Partner cooperative timing challenges. Check scoring with synchronized and deliberately mistimed inputs.

#### Visual trials and validation

- [ ] OPT-2a. OPT-2 sunset after S2 and S4. Test gradient, palette interpolation and silhouettes without changing game time.
- [ ] OPT-2b. After S2, test parallax, clouds, water distortion, haze and underwater tint. Check scroll conflicts at layer boundaries.
- [ ] OPT-2c. Test lighting, translucent scenery, weather and particles against crowded scenes and crumbling platforms.
- [ ] OPT-2d. After T2 and O3, test shadows, ring and tether highlights and capped trails with enlarged players.
- [ ] OPT-2e. After X1–X3, compare rotation backgrounds and enhanced special-stage geometry against the original courses and controls.
- [ ] OPT-2f. Track each [zone sketch](docs/enhancements.md#zone-sketches) independently as tried, kept or dropped with evidence.
- [ ] OPT-18. For each candidate, run the [comparison checks](docs/optional-work.md#comparison-checks) before enabling it. **Owner** decides what ships and verifies hardware.

#### Completed offline design studies

- [x] OPT-9a. [Three-mode menu mockup](docs/mode-study.html) with navigation and reset. OPT-9 remains the native menu and save trial.
- [x] OPT-14a. [Six sourced Museum pages](docs/mode-study.md#museum-editorial-notes--opt-14) with a missing-exhibit simulation. OPT-14 still needs native browsing and pack checks.
- [x] OPT-2g. [Sunset and flat-sky comparison](docs/mode-study.md) with 224-line storage calculations. OPT-2a still needs the Botanic Base visibility mask and Saturn measurements.
- [x] OPT-1f. [Five-layer sprite storage model](docs/prototype-audit.md#optional-character-texture-budget). Runtime fit remains part of OPT-4 through OPT-8.
- [x] OPT-9b. [Native menu study](docs/mode-study.md#standalone-sh-2-disc), separate disc, sky toggle and six exhibits. Stock console and pad two still need physical checks.
- [x] OPT-2h. [Six-environment backdrop and scrolling audit](docs/zone-study.md). One act 1 still each, plus four more Botanic Base acts. OPT-2f retains the per-effect trials.
- [x] OPT-2i. [Botanic Base native still comparison](docs/zone-study.md#botanic-base). Dusk and night via a separate distant palette. See OPT-9e for the live palette test.
- [x] OPT-9c. [Private Botanic Base comparison disc](docs/mode-study.md#private-botanic-base-comparison). Three stills, two-pad shortcut, palette swaps and return. Physical console check remains with the owner.
- [x] OPT-9d. [Timed Botanic Base lighting](docs/mode-study.md#timed-lighting) on the private disc. Compare stepping and timing on hardware. See OPT-9e for live play.
- [x] OPT-9e. [Playable Botanic Base lighting](optional/daylight/README.md) in a private stock-RAM disc. Automatic loop, R presets and L restart. Main port unchanged.
- [ ] OPT-9f. On stock hardware, check OPT-9e with both pads through scrolling and act changes. Review stepped fades, late frames and return to normal colors outside Botanic Base. OPT-2a gradient and silhouettes remain separate.
- [x] OPT-9g. [Playable foreground and background transitions](optional/daylight/README.md#foreground-and-background) in KC TWILIGHT. Compare with KC DAYLIGHT during OPT-9f, especially shadow detail near platform edges.
- [x] OPT-9h. [Player and enemy lighting](optional/daylight/README.md#characters-and-enemies) on the separate KC AFTERGLOW disc. Compare with KC TWILIGHT on hardware during OPT-9f. Check hit flashes, enemy contrast, HUD stability and RGB555 steps.
- [x] OPT-9i. [Combined playable lighting comparison](optional/daylight/README.md#all-three-versions-on-one-disc) on the separate KC LIGHTING disc. On console during OPT-9f, hold Night with R and switch X/Y/Z during movement, then repeat in the automatic loop.

## Repository maintenance

- [x] Establish recurring [storage reviews](AGENTS.md#storage-is-part-of-done), verify the private archive and clean initial replay and upstream screening scratch.
