# First feasibility run

**Recommendation** — proceed to stage objects and the partner. One solo stage plays on a real Saturn. Measured console timing and full game fit remain open.

## Compatibility matrix

| Target | Expected | Observed | Evidence |
|---|---|---|---|
| Synthetic host | Reject invalid files, divergent and truncated traces, overflow | Six tests passed | make test |
| Japan/USA, region 5 | Two identical cold runs | 2,520 frame rows matched, 735 stereo sample frames per call | build/ju-{a,b}/trace.csv |
| Europe, region A | Same events on the same frames | 2,520 rows matched within edition, 882 sample frames per call | build/eu-{a,b}/trace.csv |
| Chevoz NTSC, cart none | Boot, one Start edge, continuing VBlank | Frames 950/1100/1200 showed 107/257/357 ticks and 0/1/1 presses. Marker moved once. Three repeat PNG hashes matched. | make smoke, tests/screens.sha256 |
| Mednafen 1.32.1, cart none | Boot and advance counter | 712 then 715 ticks in separate 24-second runs with sound disabled | make mednafen, build/mednafen-*/run.log and mcs/ |
| Movement slice, master SH-2 | Match decoded checkpoints exactly | 2,048 of 2,048 passes in Chevoz NTSC and Mednafen NTSC and PAL | make slice, docs/motion.md |
| Two pads, Chevoz | Separate values | 48 and 24 as pressed. Mednafen pads untested | make slice |
| Streamed sound during loads | No gap | None in Chevoz NTSC and Mednafen NTSC and PAL | make audio, docs/audio.md |
| Physical Saturn | Works, one console, not measured | KC1 works (owner) | TASKS.md |

## Private inputs and replay

Run make inventory then make replay. Both uncompressed images were 3,145,728 bytes with SEGA 32X headers and product GM MK-84503-00. tools/catalog.py pins the first supplied hashes. They identify these files without independent dump certification. A mask of 0x2fffff aliases 0x100000 to zero. Avoid the uncorrected mdref bus. No explicit physical bank mapping validation yet.

tests/route.txt is the fixed input log. The first column is zero-based frame, the second is a held hexadecimal libretro mask. Start pulses begin at 360, 600, 840, 1080 and 1320. Right begins at 1560, C joins at 1780 and 2090 for 30 frames each, release at 2400. Contact sheets show title at 719, Scenario Quest at 959, new data selection at 1199, stage at 1559 and airborne movement at 1799. This covers initial solo play. Partner selection remains open.

A prior B trial (tests/hold.txt) did not clear the ledge. C was a distinct experiment at the same timestamps. Against the Japan/USA right-only control in build/control/trace.csv the first changed video CRC was frame 1782. Reproduce separately with `PREFIX=control- ROUTE=control.txt sh tools/replay.sh ju`.

The frontend hashes visible RGB565 rows and audio samples every frame. Every 30th frame it parses PicoSEXT chunks for 68000, main RAM, VRAM, Z80, master and slave SH-2, 32X system, SDRAM and framebuffer DRAM. All 84 checkpoints matched within each pair. See tests/replay.sha256 for whole CSV fingerprints. tools/compare.py reports the first mismatching frame, most recent input event and columns. Frame numbers are core calls. Matching CRCs cannot establish every intervening state, CPU ownership, isolated video layers, hardware audio timing or numeric player, partner, velocity, ring, camera and mode fields. Do not infer those from screenshots.

## Diagnostic notes

An early 800-frame pulse preceded readiness. The later test uses active-low Start 0xf7 at frame 1000 and release at 1020. Both timing and mask changed during bring-up. Only the final sequence is a regression baseline. The initial muted Mednafen run stalled during SDL audio initialization and required termination. Sound-off runs checked the linked tick symbol in High WRAM. No sound or pad claim for Mednafen. See [memory](docs/memory.md) for the link ledger and [dependencies](docs/dependencies.md) for version checks.

## Initial commit verification, 2026-12-28

Ran `make test` (6 passed), `shasum -a 256 -c tests/replay.sha256 tests/screens.sha256` (2 stored replay traces and 3 diagnostic screenshots matched), and `python3 tools/ledger.py` (both banks and stack ordering passed). These checks reused the first session's emulator outputs. Reviewed the staged file list and confirmed that the private ROMs, trace CSVs, screenshots and Saturn disc image remain excluded.

## Setup generalization, 2026-12-28

`tools/saturn.sh` no longer assumes a Janus or tool directory. `JANUS_ROOT` is required, and CMake and Ninja come from `PATH`. `SATURN_TOOLS` is gone. On a second Mac, `make test` passed (6 tests) under Python 3.15.3 before and after the change, and `make inventory` matched both pinned editions. Replay, diagnostic, smoke and Mednafen were not rerun there. No Janus package was found on it.

Janus source identified: `cheviman/saturn-fullset`, release v0.1.0. GitHub reports the tag at d3f51c13cfe2ce6c35e57ac0b7e4f862d1e4cb05 and the macOS universal archive digest as b7b660d6653fb291ed34ff8658450a8df6fbadb5a0c16b853660a5573e3dbfe6. Both equal the pins in docs/dependencies.md. The archive has not been downloaded or run on the second Mac.

## Second Mac Saturn checks, 2026-12-28

Followed the README install steps. The Janus archive passed its checksum. Versions were CMake 4.3.2, Ninja 1.13.2 and Mednafen 1.32.1 on an Apple M4 Pro.

- `make diagnostic` built the disc. Ledger reported 906,892 bytes static headroom in High WRAM and 1,048,576 in Low.
- `make smoke` passed. The 950, 1100 and 1200 frame PNGs matched tests/screens.sha256 from the first machine.
- `make mednafen` passed with 683 ticks in 24 seconds, sound off. The first machine recorded 712 and 715. The count depends on host speed.
- `make replay` passed. Both editions matched 2,520 frames and 84 sampled checkpoints across two cold runs, and both traces matched tests/replay.sha256 from the first machine.

Mednafen sound and pads, PAL, a second pad and physical hardware remain untested.

## Tasks 2 to 6, 2026-12-28

Commands were `make test` (11 passed), `make captures`, `make smoke`, `make mednafen` (715 ticks), `make slice`, `make audio` and `make bench`. All passed on the second Mac after the last code change. Results are in docs/state.md, composition.md, motion.md, pack.md and audio.md.

| Private artifact | SHA-256 |
|---|---|
| build/m-route/trace.csv, same as the untraced replay | 2379850bc7fd2ac917d2c7920226e17c61d1a3e182da1db430c6b4bb2b48e9c9 |
| build/m-route-eu/trace.csv, same as the untraced replay | ef1d65f16f4c44b6ef584a126c36355321da68e144992aa3c2c93089949feafc |
| build/m-duo/trace.csv | 0869c8ab98a788a0f4e937a47157d0d30cc09a50ed5d6e90dfe7cd0e1cb79e86 |
| build/m-swap/trace.csv | 23ef692ba32d19e7e2176abf777e39101e83137ef412de2d61dccf2d6d790e81 |
| build/m-encounter/trace.csv | 26816b2364b6d5bc77ed0a90e95c08c9daa4b5793a046e7856538ba30eeb8d8d |
| build/m-special/trace.csv | 8df79d50e5b66281a873e03aa54467630b6ceb69a428a9fa09ec85dcc4a6b15b |
| build/tables-ju.bin | 2704f3dee457a904e63d534c020b31c2a1c2d20178a45868daac7c81c1818b0e |
| build/slice/SLICE.PAK | 5854bd44b53b7d9625355aeeb00ddfb0cb3f09032d535f1310076244c94e26b9 |
| build/slice-ntsc/slice.iso | 54ce0c6f9a5e35a6edee24dd5c86ec3f61173dc9216dcefc90d5c1d8a10f7565 |
| build/slice-pal/slice.iso | 0e2d887e294d0ec3d0efa3aecb8a1682d4d2983e096e786834c68a05336b0879 |
| build/audio-ntsc/audio.iso | 653cd4f9dde8bf018c46d9124b4063d64fed97eea8090e06ffbb81651c0218ec |
| build/audio-pal/audio.iso | 8c788c1a6ec7a4e26def9a7b98687370a9f2087185c6407baf75129adbc79269 |

Failures met on the way:

- The solo replay first failed at pass 0 on the SH-2. The digest included the hidden object in slot 1. It is now zero in solo play, on both sides.
- The first power-on partner route disagreed in 389 passes, all in one flag. The pause check clears it and the port did not. Fixed, now 2,524 of 2,524.
- The first pack test damaged a padding byte, which the checksum rightly ignores.
- Mednafen writes an empty recording with sound off. The audio check uses SDL's dummy output instead.
- The first phase check counted windows that straddled two tones. It now drops the edge window at both ends, and was tested against cut and silenced recordings.

Uncertain: hardware timing, real drive seeks, Mednafen pads, the uncovered movement lines, and every state decoded from one emulator only.

## Task 8, 2026-12-28

`make scene` passed in Chevoz NTSC and in Mednafen NTSC and PAL. Mednafen gave drawing times only. Its picture was not compared. Results are in docs/composition.md.

| Private artifact | SHA-256 |
|---|---|
| build/s-route-2000/scene.state | 765d95c9df1965f5ad4dfa3ea2ace37c0d9e28cd4ad90703b7758f3c163e82df |
| build/s-encounter-3300/scene.state | a9b6be294b3b50d7c6a6a5e4ec8570990e576b3a2841e35172091d5650442e32 |
| build/s-encounter-7000/scene.state | 369ed8b8a9b7f795f258c1c27416e8f089cdcf234d0b9b9234dc25b1e2bd9261 |
| build/s-demo-3200/scene.state | b5532935bc033cad139568aa0e20f60e9894a73fa9bf4e883874b4458641b66b |
| build/s-demo-7200/scene.state | 42ffb9668ed0b8f1e9e0fbe3636cdedfa74b0f0d555e384816bc7c962944ca8d |

Failures met on the way:

- Sprite colors were first offset wrongly. Groups 0 to 15 get the palette offset, not the decompressed ones.
- The first Saturn picture had the right layout but too linear Genesis colors. The table in tools/scene.py now holds the host emulator's eight levels, and the comparison is exact in five-bit color.
- Dropping one cell read from the VDP2 pattern gave 99 missing reads in 99 frames and 27,338 wrong pixels, so the bandwidth check can fail.
- tools/capture.c briefly wrote scene.rgb at frame 0 when no scene was asked for. Fixed.

Uncertain: hardware VDP2 and VDP1 timing, the special stage, stages outside the captures, and Genesis color levels, which come from one emulator.

## Task 7 comparison, 2026-12-28

The owner asked for one song both ways before choosing, and found the SCSP version terrible, very electronic. This section records that rejected version B, whose code is gone. `make song` passed in Chevoz and Mednafen, NTSC only, with no stream underrun. Results are in docs/audio.md. The separate parts came from `PARTS=1`, `2` and `200000` with `SOUND=1322,4022 sh tools/trace.sh ju tests/idle.txt a-part-N 4022`, and were compared with a scratch script that is not in the repository.

| Private artifact | SHA-256 |
|---|---|
| build/a-song/sound.pcm | 3104ddc1b19dfcbbba15d8488de5ee801b5973a7490538bb1768c1e0c9b4cb16 |
| build/a-song/sound.csv | 9fa297b497a56b76e3e6c48d047b3586a4ba4e1f9d9acbde8a8cf5bd35e6dfbe |

Failures met on the way:

- The first chip log started with the song and missed the instruments set earlier. It now starts at power-on.
- The PSG was 10 dB too loud and the drums 5 dB too quiet until the part levels were measured.
- The notes seemed to drift by 60 ms in 40 seconds. The host recording was the fast one.

Uncertain: how close it sounds, real SCSP behavior, PAL, songs other than this one, and sound effects over music.

## Sampled instruments and all songs, 2026-12-28

The owner would accept Saturn-generated music if sequenced differently. Version C samples the instruments. `make song` passed in Chevoz and Mednafen, NTSC only. `python3 tools/music.py` recorded all 41 songs. Results are in docs/audio.md.

| Private artifact | SHA-256 |
|---|---|
| build/song/SONG.PAK | 57c4a5af53d6892a92b94e50e32ec03e382fb59be829f3a900bca6f1e40bf4c0 |
| build/song-ntsc/song.iso | e33a26ad800420213a894cb088a8fcf169b71f1242c5e21a26ef6aa1b810238b |
| build/music/songs.csv | a24dfd3aafaec5e0b3745d9392f89eab34bc49ff22569ae3d13bb73103795548 |

Four loops were compared with the game playing on, by band spectrum for 20 seconds after the jump. The game's own next pass is the yardstick.

| Song | Loop against game | Game against its own next pass |
|---|---:|---:|
| 01 | 0.820 | 0.809 |
| 02 | 0.849 | 0.841 |
| 1c | 0.769 | 0.725 |
| 22 | 0.586 | 0.633 |

Failures met on the way:

- Version B was 12 dB too loud above 10 kHz. Its first comparison listed bands above 10 kHz as too bright, but it was still sent for listening without a fix.
- The first loop search wanted exact repeats and found none. The tempo makes notes land one frame early or late.
- The second counted a status byte written every frame (Z80 1BF7) as a drum, and ignored pitch, so a repeated rhythm could pass as a loop.

Uncertain: how C and the loops sound, songs whose instruments do not fit sound RAM, PAL and real hardware.

## Sound effects, 2026-12-28

`python3 tools/music.py effects` recorded 68 effects. build/effects/effects.csv is 8774224b0fba65f80a2661232a3f86fc161f92514cb2650cbd0b9e2f1fcf878b. The first run failed because six jobs rebuilt the capture tool at once. The script now builds it with one job first.

## All songs with looped samples, 2026-12-28

The owner chose version C. tools/bank.py now fits all 41 songs, and `bank.py --chevoz` passed on all of them. `bank.py --pal 07 13 21` passed in Mednafen before the treble correction. The full Mednafen NTSC run was still going when this was written. Results are in docs/audio.md.

| Private artifact | SHA-256 |
|---|---|
| build/song/SONG.PAK | b2d3a11073a0c936bfb2494ecc9194e101f98c3b533f342d0270a77c8ea53fb1 |
| build/music/songs.csv | ca781190a232c0a41dcb866d3c49d70c4d2d946b8a453c07c5e340fe4713a902 |

SCSP decay rates were measured with a test tone at rates 1 to 26. Both emulators agree within 5% from rate 7 up. They fall 7% slower than the published table, which tools/bank.py corrects.

Failures met on the way:

- 64 KB of samples at 0x30000 were overwritten in Chevoz. The boot sound leaves a program in the SCSP's DSP that writes an echo buffer. The player now clears the DSP. Mednafen and hardware were not checked for this separately.
- Drum sample 0 was taken for "no drum", so some songs had no kick. The song logs, loop points and effects list were made again. Six songs were cut differently, no effect changed.
- PSG tones were 5 dB too quiet and PSG noise 7 dB too loud, also in the version C the owner heard.
- The owner found the first looped version less bright than the original. It measured -1.3 dB at 4 to 10 kHz and -2.7 dB above. The SCSP's interpolation was the cause. Compensating brought this to +0.4 and -0.8 dB. The recording of original song 01 sent with it was also 2.3 dB louder, which exaggerated the difference.

Uncertain: how the corrected version sounds, and real hardware.

## Sound effects on Saturn, 2026-12-28

The owner approved the brighter songs. `bank.py --effects --chevoz` and `bank.py --chevoz` passed. Results are in docs/audio.md.

Comparing single effects showed faults in the instrument sampler that also changed the songs the owner had approved:

- Instruments with the fastest attacks were silent, because the emulated chip had not run since the pitch was set. This hit 47% of FM note time in song 0e, 61% in 10, 14% in 0f and 3% in 28.
- Instruments with several carriers were sampled at full volume, where the chip clips. They were distorted and too quiet.
- The brightest instruments got the lowest sample rate, 4 kHz, not the highest.
- A long attack with a fast decay needed more volume than the SCSP has, and was cut.
- A quick restart of a slow-attack note began from silence. The original goes on from its present loudness.

After these fixes the FM level was set again. Over all songs the lowest correlation rose from 0.886 to 0.914. Part of that comes from aligning recordings to 10 ms and not 50.

Uncertain: how the corrected songs and the effects sound, and real hardware.

## All songs in Mednafen, 2026-12-28

`tools/bank.py` played all 41 songs in Mednafen NTSC in one run of about 40 minutes. All passed. The lowest correlation is 0.889. Worst player time is 347 us, 336 in Chevoz. `bank.py --pal 07 13 21` passed as well.

## Playable stage, 2026-12-28

`uv run --no-project --with numpy --python 3.12 python tools/stage.py` passed in Chevoz NTSC and Mednafen NTSC and PAL on five recordings. A second run with `--chevoz` added the sound checks. Results and limits are in docs/stage.md. `make test` ran 21 tests.

| Artifact | SHA-256 |
|---|---|
| build/Playable stage 2/stage.iso, private | 56755156368c0507496858a29666d21d875a9ece689d6c09fb5e89aa9b6b20ed |
| build/stage/media/STAGE.PAK, private | 325997e1dfdf3742fa5a52329d18ddf77450bf845964365ef7542a21aa471c1c |
| tests/moves.txt | f9a6bc0340e209eb927310733721280ab5a3b29c764e77885cce850b788f935f |
| tests/climb.txt | 2463d678ce07e58ba425daf743599217b2d9b702aa33519259b5a8419ed30605 |
| tests/wall.txt | 2a95d5a4e9156a911c6c8f8c46cb1435c5067a66b967d07481eea4f9b900bc3c |

Failures met on the way:

- In the first version sent to the owner, a second press of jump in the air did nothing, and Knuckles was drawn with the wrong frame's planes while scrolling. Still pictures could not show the second fault. A picture taken in motion now checks it.
- Sprite lists started late in vertical blank were cut off by the buffer swap at its end. They now start after it.
- Hundredths of a second are not frames times 100 / 60 rounded down. The original uses a table.
- The disc stopped while loading when the picture table outgrew its buffer. Load failures now reach the result that the checks read.
- The recorder now also logs the 68000's sound requests. The five recordings were made again with identical work RAM.

Uncertain: how it plays and sounds to the owner, and real hardware.

## Second 32X source and effects in Mednafen, 2026-12-28

The owner supplied the 32X BIOS files. Their SHA-1 values equal the ones MAME lists. They are copied to local/mame/32x and stay private. `python3 tools/mame.py` passed on five recordings with MAME 0.289, see docs/state.md.

`bank.py --effects` and `bank.py --effects --pal` both passed. Mednafen plays 1.6 dB quieter than the recordings overall, so effects are judged against the middle one.

Failures met on the way:

- MAME crashed three times out of three on tests/moves.txt, in its own resampler (audio_resampler_lofi). Its other resampler works. tools/mame.py sets it in a private configuration.
- One pass differed at frame 3788. The cause was the recorder, which took the wide clear of RAM at a scene change for the marker byte.
- tools/motion.c differs in one pass of tests/climb.txt in both emulators, because it does not know pausing. The stage checker does, and is exact there.

Uncertain: the parts listed as not checked in docs/state.md, and real hardware.

## First console test kit, 2026-12-30

`build/hardware-kc1` holds the playable stage (KC1-STAGE) and the movement slice (KC1-CHECK), built by tools/disc.py for region `any` and converted to MODE1/2352 with tools/disc/iso_to_bin.py of sor_collection_saturn, which was only read. SHA-256: stage.bin df75fbe7…, slice.bin 679aa1c1….

Lessons taken from that project's console runs:

- Its first kit failed on the library's read of several sectors. saturn/common/disc.c is a reduced copy of the reader that then worked. It replaces the library's in the stage and the slice, not in the song, audio, scene and bench discs.
- A character read in a slot that the VDP2 manual forbids moved a layer by 8 dots. This stage reads names at T0 and T1 and characters at T4 and T5, which is allowed.
- Its leftover sprite line came from erasing in vertical blank. This stage erases during display.

A failed load now shows a report instead of a black screen. L, R and Start show the same report during play. Both were seen in Chevoz, the first with a directory entry past the end of the disc.

tools/mednafen.py now runs without a window. With one it stalls while the Mac's screen is locked, which failed the first run of these checks. The older disc failed the same way.

Uncertain: everything on a console. The new reader has only run in emulators here.

**Owner's report, 2026-12-30:** KC1-CHECK works on their Saturn, and both pads respond. So the disc boots and loads there. Not reported: the numbers on the screen, console model, region and drive emulator.

**Owner's report on KC1-STAGE, 2026-12-30:** it works from start to end. Sound, pause screen, clock and rings are as expected, and it runs well. The return to the start at x 3152 is by design. Not reported: LATE, WORST and the disc fault counts from the report screen, so console timing is judged by eye only.

**Audio disc, 2026-12-30:** it now shows its step and readings on screen, for a console run some day. The owner chose not to run it now, unless leaving it could cause a big problem later. It should not: the music player is a separate module, streaming during loads works in the emulators, and the owner's other collection streams music on the same console.

**Contents of the game, 2026-12-30 (P1, first part):** `make contents` reads all object lists of the Japan/USA ROM: 8 zones, 7 act slots, 4 times of day, 96 object kinds besides rings, 7 characters, 16 game modes. The opening stage reads as 26 entries, 13 of them rings, all four times. Zone names come from the ROM's own menu text and show that the playable stage is the Introduction, not Training as TASKS.md said. Five likely boss starts are found in the code, for act 5 only. Figures and gaps are in docs/contents.md.

**Visit to every zone, 2026-12-30 (P1):** `tools/visit.sh` starts any stage by a synthetic entry, 1,200 frames without pads. Acts 1 and 5 of all 8 zones ran without a crash, and pictures were read by eye. This gives a start point for recording each stage (P4). Forcing two flags in act 5 starts the boss introduction in zones 0, 1, 3 and 4, and a boss room in 1 and 3. Zone 2 ended with "No clear". Forced states, not normal play.

**Modes, objects and code size, 2026-12-30 (P1):** `POKE` in tools/trace.sh now takes frame ranges, checked by forcing stages and time of day (Botanic Base act 1 at times 0 and 3 gives two different color sets). 15 of 16 modes identified by picture. A private run held the players at one place of each of the 96 object kinds, 96 runs without a crash. In about half the object shows, in the others the players were elsewhere by then. `tools/codesize.py` counts 9,238 reachable instructions for all placed kinds and 2,459 for the bosses, both lower bounds.

**Bosses, special and bonus stages, 2026-12-30 (P1 closed):** all from forced entries in the traced emulator. The player objects sit at a different address per stage (FFE034 and FFE036 point to them), which had spoiled about half of the first object pictures, so the runs were repeated. All five zone bosses and the final boss in zone 7 act 2 were seen. Special stages 0 to 8 ran, six courses and then line walls. The bonus stage ran with 200 rings. Five object kinds could not be visited in the second run because of a clash between parallel runs. They were seen only in the first.

**Object code made by machine, correction, 2026-12-30 (P2):** commits 8e9fddc and 776b1df contained a translator error. Every counted loop (`dbra`) ran once instead of its full count, 175 places. The SH-2 matched the host only because both ran the same wrong C, so "equal to the host" says nothing about the original. The comparison with the original found it, in the remapped pad byte at FFC13F. Fixed in tools/m68c.py, and tests/test_m68c.py runs a counted loop through the translator (it fails on the old version). The test is skipped where capstone is not installed. All figures from before this entry are void.

The comparison now also covers the first half of a pass, pads to players (`PLAYERS=1`), with three-button pads that hold the recorded buttons. No recorded pass is equal in all 64 KiB yet. Part of the difference is state of the interrupt and of the SH-2, which the comparison does not run. Not every difference is explained.

**Machine-made code equal to the original, 2026-12-30 (P2):** comparing with the original found four more translator faults after the loop error, all fixed and each with a case in tests/test_m68c.py: `rts` to an address the same routine pushed with `pea` left the C function, the flags of a called routine were lost, moves to and from the status register were dropped, and capstone gives the address of a `movem` table in the code 2 bytes too low. The first of these cut the display loop at 0x880F40 short after one object, so the SH-2 times logged by earlier commits were also too low.

Result, all 64 KiB compared except 512 bytes of stack, over 9,034 recorded passes in three recordings:

| Half of the pass | route | encounter | duo |
|---|---|---|---|
| objects, second list, display list, loader | 1,036 of 1,047 | 5,877 of 5,888 | 1,974 of 2,099 |
| interrupt, pads, players, camera, background | 1,027 of 1,047 | 5,861 of 5,888 | 1,849 of 2,099 |

All differing passes of the object half lie in the first block of each recording (passes 0 to 19, 0 to 19 and 0 to 248), probably the stage introduction, which another loop may drive. Not checked. After that block the player half differs in 8 passes: 903 to 909 of encounter look like frames where the SH-2 was still busy, which the check treats as always idle, and one byte (FFE05C) in pass 259 of duo has no explanation. Passes with a new press of Start skip the pause routine. The recordings cover one stage only, so most of the 38,090 translated instructions have never run in a comparison.

**Item box by hand and by machine, 2026-12-30 (P2):** saturn/objects/box.c replaces the machine-made routine 0x894788 and three of its helpers. All 2,558 updates in `duo` are exact, on the host and in four timed states on the SH-2. It saves about 130 us in passes with two boxes. No recording opens a box, so that path is untested in both versions. The passes that differ at the start of each recording are the title card, as docs/motion.md already lists (20, 20 and 249). Figures and a recommendation are in docs/porting.md.

**Memory budget, 2026-12-30 (P3):** a state was saved in every zone, acts 1 to 5 and each time of day (zones 5 to 7 at one time), and in the boss scenes, all from forced entries. `tools/budget.py` sizes the art groups that the original unpacks per stage. Everything at once would be 826 KB of 512 KB sprite memory, so characters must be loaded picture by picture. Then the worst case is 465 KB. The enlarging items reach 18 times size, a sprite of 749 by 859 dots, which must be cropped. First counts were wrong twice before this: tables have empty entries that ended the count early, and two groups that share an address were counted twice. Figures in docs/budget.md. Nothing of this has run on Saturn.

**Tours of six zones, 2026-12-30 (P4, first part):** `make tours` records 30 seconds of two-player movement in act 1 of zones 0 to 5 with tests/tour.txt, from forced entries, with characters 4 and 2 (leader and partner). The first version of the route used Start in place of Right, so the players stood still and the game paused. That run was thrown out. The translated code equals the original in all 64 KiB (less 512 bytes of stack) in all 10,778 passes of the object half and in all but 11 of the player half. Those 11 are in zone 0 and lack one count at FFE007, as when the SH-2 is busy. 35 routine addresses were added, the translator was not changed. Not repeated in MAME yet.

The byte without an explanation in `duo` pass 259 (FFE05C) is a poke of our own capture recipe at frame 1160, not a fault.

**All acts and bosses, 2026-12-30 (P4, second part):** `make tours` now records 29 acts and eight boss scenes from forced entries with tests/tour.txt, and compares the translated code with every pass: 67,354 of 67,354 exact for objects, 67,359 of 67,359 for players, camera and interrupt, no routine missing. One zone uses at most 373 KB of translated code. The recordings were deleted and made again with the final tool for these figures. About 380 routine addresses had to be added, the translator was not changed. Four faults were in our check, not in the translation: it ran the stage's code after the game had changed to another mode, it entered the object routine at 891D30 and missed the step at 891D2A, it did not know when the SH-2 was busy, and it reads the title card, which has loops of its own. The busy SH-2 was a guess before. It is now shown: 8831AE tests A15120 and returns early, and with that one bit taken from the recording all those passes are exact. The earlier entry about 11 such passes in zone 0 is explained by this.

**Decision, 2026-12-30 (P2):** the owner chose the mixed method.

**Running alone, and MAME, 2026-12-30:** with FREE=pass, `build/m68c_check` loads memory once and then runs whole passes with only the pads and the busy bit of the interrupt from the recording. All 37 recordings of `make tours` stay exact to their end, 67,354 passes. `python3 tools/mame.py tour` makes the same recordings in MAME 0.289 with the 32X BIOS files: 67,288 of 67,288 object passes, 67,293 of 67,293 player passes, and all of them alone. Before that, two boss fights in MAME called four routines that PicoDrive's run never reached (8B31DE, 8B3804, 8B3818, 8B68D2). They were added. MAME showed nothing at first, because the patched private ROM copy failed the checksum that the real BIOS tests. The tool now corrects the checksum of the copy. The check also said "busy" for a whole pass at first, which hung in 882EE0.

All hardware accesses of the translated code in 40 recordings come from about 25 routines, and none reads the video chip. The list and the plan are in docs/engine.md.

**Video transfers, 2026-12-30 (E1):** `VIDEO=1` makes the capture save cells, maps, 64 colours and 64 scroll values with every pass. saturn/engine/video.c replaces 8F4000, 8F4084 and 8F41B4 and passes on single writes. Running alone, all video memory equals the original's in all 37 recordings, 67,354 passes. Two rules were found by differences: scroll values keep 11 bits, colours keep the bits in 0EEE. PicoDrive only, MAME's video memory was not compared. The 32X's own 256 colours and display list are not part of this.

**The game's code on the SH-2, 2026-12-30 (E2):** saturn/engine starts from pass 260 of `duo` and runs 1,839 passes with recorded pads and late bits. Work RAM (less the stack) and 64 KiB of tile memory equal the host's in every comparison, one in 16 passes and the last, in Chevoz NTSC and Mednafen NTSC and PAL. No routine was missing. Time per pass, mean and worst: Chevoz 11,367 and 14,116 us, Mednafen NTSC 9,417 and 12,162, PAL 9,481 and 12,229. That is slower than the 6 to 7 ms estimated before, which left out the video transfers. No console run. The hardware access and call order are now shared by the host check and the Saturn program (saturn/engine/game.c), and all 74 recordings were checked again after that change.

**First speed-up, 2026-12-30 (E5):** the interrupt's list of calls is now in saturn/engine/game.c, and each call is timed. Block copies in a direct loop and a quick path to work RAM bring a pass of `duo` from 11,367 to 9,796 us in Chevoz (worst 12,514), 9,417 to 8,222 in Mednafen NTSC (worst 10,830) and 9,481 to 8,281 in PAL (worst 10,914). The Chevoz figure before was without the timing of each call, which adds about 0.4 ms. All 1,839 passes stay equal on the Saturn side, and all 74 host recordings were checked again after each step.

**The first picture from the running game code, 2026-12-30 (E3, first part):** saturn/engine/picture.c shows both planes, the Genesis sprites and the plain sprites of the 32X display list. `python3 tools/engine.py m-duo 260 --still 600` runs 340 passes, one in each field, and compares the picture with the original's (frame 1500). 1,625 of 71,680 pixels differ: the score display, which is not drawn yet, and parts of the tether, whose art is a frame newer than its list. Planes and both characters are equal. The original shows the display list of two passes before the planes. The Saturn gets the same by building the sprite list at the end of a pass and letting VDP1 start it at the next swap. First attempts at the timing were 3 pixels off or waited 2 ms for the swap. In Chevoz NTSC the 340 passes took 340 fields, planes 0.15 ms and sprites 0.9 ms a pass, VDP1 always finished, worst pass 14.2 ms. In 25 passes the video transfers left vertical blank. All art of the recording is in sprite memory at once here (201 KB). Without the picture the program still equals the host in all 1,839 passes in Mednafen NTSC and PAL, mean 8.7 and 8.8 ms: the video part is dearer now, because tiles are written for both video chips. No console run.

**Score display and the rest of the display list, 2026-12-30 (E3, second part):** the three lines of the display are small scripts at SDRAM 0x6000680 (offset, then a picture of art group 19 or a number with its digits and style). picture.c has the same scripts. The still at pass 600 of `duo` now differs in 86 of 71,680 pixels, all in the tether. Commands 6, 10 and 14 (moving a stored sprite, filled shapes, storing a sprite) are written from the SH-2 code but no still has compared them. How a stored sprite ends (0x6002C0A) is not understood. Sprites take 1.5 ms a pass now, worst pass 14.8 ms, 340 passes in 340 fields, Chevoz NTSC only.

**Disk space, 2026-12-30:** build/ had grown to 43 GB. Deleted, all of it can be made again: the MAME recordings of acts and bosses (`python3 tools/mame.py tour`), the single frames `g-*` (tools/stage.py makes them), two attract mode captures and old Mednafen folders. build/ is 28 GB now. The PicoDrive recordings of `make tours` stay, they are needed after each change of the translated code.

**Art loaded while playing, and stills in five places, 2026-12-30 (E3, third part):** character pictures (art groups 0 to 15) wait unpacked in low work RAM and are copied to one of 24 slots in VDP1 memory at first use. `duo` needs 52 copies in 340 passes, act 1 of zone 1 needs 114 in 396, none was refused. Stills with `python3 tools/engine.py NAME FIRST --still FRAME`, recordings with `SCENE=FRAME python3 tools/tours.py NAME`:

| Recording | Frame | Pixels that differ, of 71,680 |
|---|---:|---:|
| m-duo | 1500 | 86 |
| act-11 | 1700 | 273 |
| act-31 | 1700 | 0 |
| act-51 | 1700 | 155 |
| boss-40 | 2000 | 314 |

The entries above say the tether's art is a frame newer than its list. That is wrong for these stills: the art (group 29) does not change, it is drawn at 80 percent and VDP1 picks other source pixels. In boss-40 most of the difference is "RINGS 0" blinking at another moment. Two faults were found by these stills: an empty Genesis dot shows colour 0 of the 32X, not the Genesis backdrop, and the hundredths of the clock come from a table that is not quite even.

With the picture, `duo` runs 340 passes in 340 fields and act-31 400 in 400, in Chevoz and Mednafen NTSC. Mednafen: game 8.9 and 8.0 ms, sprites 1.5 and 1.1, planes 0.15, worst pass 12.7 and 12.3 ms. The video transfers leave vertical blank in 5 and 20 passes. In act-11 one pass takes 79 ms (pass 538), the original also stalls there, for 4 frames. PAL with the picture and a console were not tried. Chevoz only for the stills.

**Free play on the host, 2026-12-30 (E4, first part):** `FREE=0 ROAM=seed,passes build/m68c_check ...` runs the game's code with made-up buttons for both players and compares nothing. It finds routines that no recording reached. In zone 0, acts 1 to 5 with 24 seeds each and 20,000 passes, 2.4 million passes: twelve routine addresses were missing and were added, then none, and no endless loop. A first run hung in most cases. That was the main loop of the game's modes at 883262, to which a stage jumps when it ends or starts again. It is now caught by hand (`game_left` in saturn/engine/game.c), and the program must load the next stage itself. All 37 PicoDrive recordings stay exact after the change (67,354 and 67,359 passes, and alone). The MAME ones were deleted before and not repeated. Sound requests now reach the program as a number, which nothing plays yet.

The art tables are ready for a whole stage: each picture is stored once for both halves of the colours, and all art that the original leaves in its cartridge is loaded when first shown. The five stills give the same counts of differing pixels as before (86, 273, 0, 155, 314), Chevoz only.

**Playable act with the original's code, 2026-12-30 (E4):** `saturn/play` and `tools/play.py` (`make play`). It starts act 1 of zone 0 after the title card. All art of the act's groups is on the disc, 626 pictures: 210 KB stay in sprite memory, 570 KB lie in low work RAM and are loaded when shown. Free memory at link time: 218 KB high (stacks and heap come out of it), 96 KB low.

| Run with made-up buttons, seed 0, 5,400 passes | Memory (CRC of every 64th pass) | Passes late | Worst pass but for the restart |
|---|---|---:|---|
| Chevoz NTSC | equal to the host | see below | 16.0 ms (seed 1, 1,200 passes) |
| Mednafen NTSC | equal | see below | 14.1 ms (seed 1) |
| Mednafen PAL | equal | see below | 14.2 ms (seed 1) |

The program counts fields from its start, some of them before the first pass and while the act starts again, so single late passes are not known from this. 5,573 fields for 5,400 passes in Mednafen, with a restart of about 0.1 s in it. Song 05 matches the original's at 0.93 (bands within 1.5 dB), measured while effects play over it. Live pads through Chevoz's controllers work for both players. Nobody has played it yet, and no console has run it.

Corrections and findings:
- The entry above says that no routine was missing after 24 seeds for each act of zone 0. More seeds found nine more: eight with 100, one with 300 (30 million passes in all). `tools/cover.py` now does this search. Rare ones may still be missing.
- Display list command 0 ends the list. Command 26 does not, it draws small pictures along the lower edge. Commands 13 and 14 make a picture crumble into dots (particle code at SDRAM 0x60029BC to 0x6002DE0). That answers how a stored sprite ends (0x6002C0A). Before this a broken item box would have stayed on the screen for good. Command 25 opens a round picture over the stage at its end. These effects are skipped for now.
- The first long run failed because an unknown command (25) ended the list, 255 passes before the act's end. The host check now walks the lists too and prints which commands occur.

**Crumbling pictures and the round opening, 2026-12-30 (E3):** `saturn/engine/layer.c` draws on a VDP2 layer in bank A1, which was free. The first version ran on the main processor and took a pass from 16 to 38 ms, because one platform falls into about 2,000 dots (the original's limit is 2,047 at once). The second SH-2 does it now. When it needs longer than a pass, the dots stand still for one pass and the game does not wait. Worst pass with dots: 17.0 ms in Chevoz. The dots' directions are random here as there, so they cannot be compared dot by dot. The opening is a true circle, the original's has 32 corners. Checked by eye in Chevoz: platform, opening at five sizes, fade to black. The art of the end picture agrees with a drawing of the original's data. The 5,400 passes above are still equal in memory in all three emulator runs. The second processor is not tried on a console.

**Speed of the playable act, 2026-12-30:** the program now counts late passes (shown on its report screen) and leaves out the time that the test's own memory check takes every 64 passes. That check caused nearly all late passes in the runs above. `tools/play.py 3000 3`: equal to the host in Chevoz and Mednafen, NTSC and PAL. Late passes: 2 of 3,000 in Chevoz (worst 17.2 ms), none in Mednafen (worst 13.8 ms). The disc for playing has no test in it.

**Optional modes, 2026-12-31:** Recorded the Original / Saturn / Extras proposal in [enhancements](docs/enhancements.md). Only Original belongs to the port schedule. X1 is a deferred inventory of Sonic Crackers animation coverage. No prototype or fingerprints reviewed, no coverage estimate yet. Documentation only. `make test` passed before and after (26 tests).

**X1a, 2026-12-31:** Two matching prototype inputs. Private commands and fingerprint in local/x1/notes. Corrected the private reader to advance past continuation words on multi-transfer frames. A second Start cleared the stage introduction. Two muted MAME runs and a static layout review support the [inventory](docs/prototype-audit.md). C1 and reversed roles remain open. Ran `make test` before and after.

**Ledger correction, 2026-12-31:** The earlier X1a entry refers to OPT-1a. The duplicate X1 label caused the audit edit to overwrite the special-stage test as well. Restored the main ledger and compared all text before Deferred enhancements with f2264ed. `make test` passed.

**OPT-1c, prototype animation review:** Same private fingerprint as OPT-1a. Ran the private motion.py reader and checked the archive with unzip -t. The two characters share a palette. All 15 opaque colors occur in the emulator captures. Both turns use a separate hand and ring list. The first export check found identical Tails field-roll body images, so that static result was omitted. Eleven private GIFs decoded back to their source pixels and delays. Table timing assumes 60 updates per second. Stretch roll speed and a flight-like body study are illustrative. No reachability claim. Ran `make test` before and after.

**OPT-2, 2026-12-31:** Recorded six zone sketches and stock-system checks. No effects implemented or budget reserved. `make test` before and after checks the unchanged port only.

**The game's own main loop, 2026-12-31 (E6a):** Loading, title card and start of a stage now run as translated code from empty memory. The original waits for a frame in 23 places, always with the same three instructions, plus one place in the title card where it draws tiles until the frame comes. `tools/m68c.py` puts a call (`game_wait`, `game_poll`) there, and `game_run` in `saturn/engine/game.c` enters the mode at FFDFDE as the original does. `tools/starts.py` recorded all 29 acts of zones 0 to 5 (frames 300 to 1,100) and compared them with `BOOT=18,zone,act build/m68c_check`: 14,541 of 14,541 passes equal in all work RAM, no routine missing. 45 routines were added to the private seed list for this.

Limits: the first part of the title card (about 118 frames) lasts as long as the original's loading, so it is not compared. At the first pass of the second part the original's memory is taken over once. Everything after that is compared. Video memory was not compared here. Failed on the way: copying the flag at FFFFD1 with the rest made one interrupt skip its work, which looked like a wrong step in every later pass. The 37 older recordings are still exact (67,354 and 67,359 passes, and 67,354 alone).

**End of a stage, 2026-12-31 (E6b):** A finished act does not start the next act. It starts zone 7 act 0, the World Entrance, with the same mode 0x18, and that one leads on. `tools/starts.py end` puts the memory of a made-up-button run (seed 0, pass 4,250 of act 1) into the original at frame 1,200 and records the rest: results, World Entrance without a shown title card, 1,900 passes in it. 2,108 of 2,108 compared passes are equal, with a second copy of the original's memory at the World Entrance's title card. 135 passes of the loading before that are not compared. All 30 checks together: 16,649 of 16,649, no routine missing. The first try showed 165 differing passes: the original's 32X picture was late there and its interrupt skipped a part. The check now takes that from the recording, as the older one does.

The playable disc still builds with the new hook. `tools/play.py 1200 1`: equal to the host in Chevoz NTSC and Mednafen NTSC, no late pass. It does not use the game's main loop yet.

**Deferred enhancement handoff, 2026-12-31:** Added the [optional queue](TASKS.md#optional-work-queue) and [resume instructions](docs/optional-work.md). Rechecked the existing private traces with `python3 verify.py` and the archive with `unzip -t Crackers-motion.zip` in local/x1. The five request counts agree with the audit and the archive passed. No new playback. Both old routes used pad one only. OPT-1d is the next optional investigation. `make test` passed before and after. Main port priorities unchanged.

**From stage to stage, 2026-12-31 (E6c):** Made-up buttons now play the translated game through its own main loop. Seeds 0 to 5 with 30,000 frames each: acts of zones 0 to 4 as the World Entrance picks them, results, and in two runs the way back to the logo, title and demos. No routine missing in the end, no endless loop. This shows that the code runs on, not that it is equal to the original. Only the comparisons of E6a and E6b show that.

Needed on the way: the title waits by comparing the frame counter at FFE004 (three places), so that gets the hook as well. The saved games are 256 bytes, twice, at odd cartridge addresses, moved by a small routine that the game copies to FF0200. `F_ff0200` in `saturn/engine/game.c` does that by hand, and they last until power off for now. The first runs left the World Entrance with a senseless mode number. Its goal post looks up the next act of each zone at FFDFFE, which was 0 because the test began from empty memory. A new game has 1 there. The original would read past the same table.

`cover.py`'s kind of search over 8 seeds of 6,000 passes for each act found 12 more missing routines in zones 1 to 5.

**OPT-1d, optional playback:** Matched the private prototype digest in local/x1/notes. Ran `python3 verify.py`, checked the existing archive, reproduced both old MAME traces and compared seven new repeat runs using `route=both bash repeat.sh` and the other [documented routes](docs/prototype-audit.md#opt-1d-two-player-playback). Early probes collapsed duplicate pad labels. Excluded those trials and drove all matching fields. A close pickup near the wall obscured the release, so repeated in open space. Independent charges and both throw directions confirmed. No verified damage-to-turn sequence. Private schedules and screenshots remain ignored. `make test` passed before and after.

**OPT-1e, optional playback:** Verified the same private fingerprint with `python3 verify.py`. Initial forced positioning did not trigger damage. Switched to the built-in pause movement and independent jumps with no memory writes. Both [damage turns](docs/prototype-audit.md#opt-1e-ring-turns-after-spike-damage) reproduced in muted MAME with matching sparse and dense traces. Short contact and no jump provided controls. Ran `python3 validate.py`, `sh clips.sh` and decoded both private GIFs with FFmpeg in local/x1/opt1e. Field roll and flight unconfirmed. No Saturn changes. `make test` before and after.

**Optional mode study (OPT-9a, OPT-14a, OPT-2g):** Added a single offline preview and [evidence notes](docs/mode-study.md). Reviewed Sega's Japanese game entry, Sega-16, the VDP2 manual and the local prototype audit. Ran `local/design/venv/bin/python local/design/check.py` in headless Chrome. Menu entry, return, reset, page wrap, missing page and recovery passed. All 101 sky phases fit 224 RGB555 words with 8–44 distinct entries. Inspected four native-size captures. No assets from the games. Visibility outside sky pixels, console timing, memory placement and saves remain untested. Ran `make test` before and after.

**Zone 0 on the Saturn from stage to stage, 2026-12-31 (E6d):** `saturn/play` now runs `game_run`, the original's own main loop. Before a mode starts, the 39 data pages (160 KB) that only loading reads go from the disc into the buffer of the unpacked pictures. When the title card's second part begins, song, picture list and pictures of the zone are loaded over them. The card stands still for about 5 seconds then in Chevoz, which the original does not do (H, V rows).

`uv run ... python tools/play.py 9000 1`: act 1, its results, World Entrance from frame 5,819, act 1 again from 7,364. CRC 5c4d2bac equal to the host in Chevoz NTSC, Mednafen NTSC and Mednafen PAL. Nothing unknown, no picture without a place, late fields 26, 3 and 2. The longest pass, 42 to 72 ms at frame 6,582 in the World Entrance, was not looked into. Planes were written outside of vertical blank in 437, 172 and 21 passes, also open. Song match 0.963, live pads seen. Reviewed by eye: title card stills against the original's frames 599 and 719 of `build/end-01`.

Title cards use two display list commands that no act uses. Command 12 (SDRAM 0x60042A0) turns one of twelve flat shapes in space: one VDP1 polygon. Command 16 (0x60023EC) stretches the act's name with a wave in both directions: each line is stretched in software, its height by one scaled sprite per line.

Failed on the way: the console emulator reported a stack overflow. Two unpackers (8F4992, 8F4D2A) jump through a register inside of a loop, and each jump had become a nested call, 1,300 deep. They are translated as loops now. Nothing was wrong on the host, whose stack is large.

Code size: `dispatch` was 89 KB of 523 and long routines with two entries were emitted twice. A sorted table and shared bodies (`merged` in `tools/m68c.py`) leave 397 KB. Free high memory rose from 28 to 121 KB. All 29 starts and the end (16,649 passes) and the 37 recordings are still exact, and Chevoz gives the same CRC at the same speed. The Mednafen runs above were made before this change.

Limits: other zones become zone 0 and other modes the World Entrance (`game_zone0`). Short songs within a stage are left out. The first, dark part of a title card shows no 32X pictures. Not tried on a console.

**OPT-1f:** Ran `python3 budget.py` in local/x1 against the matching OPT-1a input and the three OPT-1e control and hit traces. All 368 layer entries fit individually in small slots. [Results and assumptions](docs/prototype-audit.md#optional-character-texture-budget). No integrated memory claim. Ran `make test` before and after.

**OPT-9b:** Ran `python3 tools/showcase.py --test` and `make test` before and after the independent disc work. Chevoz rejected events after the capture end on the first attempt. Truncated each pad route to its capture. Reviewed menu, gradient, flat sky, Museum page four and Back. Mednafen no-cart NTSC and PAL booted at Original with 483 and 379 loop updates in separate 20-second checks. Static high RAM headroom 891,372 bytes, low 1,048,576. Checked the CUE/ISO ZIP with unzip. No physical test or Mednafen navigation claim.

**OPT-2h/i:** Ran the private [layer and scene comparisons](docs/zone-study.md) in local/studies with zones.py, palette.py, visibility.py, results.py and correct.py. Reviewed the three Botanic Base act 1 renders and checked the slider and both variants in headless Chrome. Changing only the back color affected no pixels in five Botanic Base stills. The distant palette did. The initial backdrop was wrong in three other environments. Retested with the engine's 32X color in the isolated packs. Baseline differences and open live checks are in the report. Ran `make test` before and after. No port changes.

**All zones on the Saturn, 2026-12-31 (E6e):** The disc now holds a block of code, data pages, pictures and song for each of zones 0 to 5, and pictures for each character. The split is described in [engine](docs/engine.md). `tools/cover.py` finds what a zone needs: `boot-ZA` runs with made-up buttons from the start of an act through the World Entrance, 24 seeds of 12,000 frames for each act, with eight pairs of characters in turn. It also lists the picture groups a zone draws and which routines only run while loading. Afterwards 36 runs of 40,000 frames with new seeds, three pairs and all zones found no missing routine.

Compared with the host in Chevoz NTSC, memory equal in all: 19,500 passes with seed 2 (zone 0, World Entrance, zone 0, World Entrance, `CRC a1103bc9`), 9,000 with seed 1 (zone 0, World Entrance, zone 1, `2288c189`), and 1,500 from the start of 0-2, 1-2, 2-1, 3-1, 4-1 and 5-1, each with another pair. No unknown list command, no missing picture. The six last pictures were looked at, not compared with the original's.

New display list commands: 9 is a line (zone 2), 15 colours behind everything by line (zone 4, 224 lines in 23 steps), 21 tells which character has which 18 colours. What looked like commands 2 to 5 and 7 is the request to load a stage, whose first byte is the zone.

Failed on the way: blocks linked without the 0x06000000 of the program, zone 1's pictures for VDP1 memory (244 KB) did not fit beside the characters while passing through, three zones had up to 27 KB more of them than VDP1 memory holds (the largest that fit a small slot are loaded one by one now), and the round opening's pictures were missing because its command does not name them.

Open: 13 KB of high work RAM are free. A few passes take 86 to 91 ms (frames 6,582 and 8,469 with seed 1, 757 in act 1-2). Neither the cause nor the original's time there is known. The colours of line pairs in zone 4's sky are averaged. Bosses were not looked at.

**The slow passes, 2026-12-31:** Counted the translated instructions per pass on the host. Frames 6,582 and 8,469 with seed 1 and 757 of act 1-2 (seed 3) each run 30,000 to 34,000, nearly all in 8F4E98 to 8F51CA, 512 times: the game draws both planes anew in one go. At a guess of 12 clocks each that is 40 ms or more on the original's 68000, so it should drop frames there as well. Not measured on the original. Left as it is.

The samples of songs 01, 02, 03, 04, 05, 07 and 09 end below the effects in sound RAM (largest 342,878 of 344,064 bytes). For E6f: within a stage the game also asks for 13 at the end of an act, 06 in some zones, and 1B, 29 and then 09 on the way through the World Entrance. Sound RAM holds one song beside the effects, so each of these needs a load from the disc while the game goes on.

**Both emulators over a change of zone, 2026-12-31 (E6e):** `tools/play.py 9000 1`, from zone 0 through the World Entrance into zone 1: CRC 2288c189 equal to the host in Chevoz NTSC, Mednafen NTSC and Mednafen PAL, late fields 43, 5 and 5, longest pass 89, 47 and 47 ms. The run ended with exit 1 because the song check still expected song 05, while zone 1 plays song 03. Against song 03 the same recording matches with 0.953. The check now takes the last song the program reports. A short run (`1200 1`) with the changed script passed in all three.

**All 29 acts, 2026-12-31:** The entry on E6e above claimed all stages, but only seven acts had run in a Saturn emulator. Now each of the 29 ran for its first 1,500 frames in Chevoz NTSC with made-up buttons (seed 5) and seven pairs of characters in turn: memory equal to the host in all, no unknown command, no missing picture. "Equal to the host" means the same translated code on the Mac, not a recording of the original. The last pictures were looked at, not compared. Late fields: 0 to 6 in most, 8 to 39 in zone 1 (the 90 ms passes), 16 to 24 in zone 4, and 171 in act 4-3, whose longest pass is 23.5 ms. That act needs work under E5. Mednafen not run for these.

**Short songs within a stage, 2026-12-31 (E6f):** Songs 06, 13, 1B, 1D, 20 and 29 are on the disc now. A song asked for while a stage runs is read from the disc one sector per pass (2.7 ms: 1.35 reading, 0.74 copying to sound RAM, the rest the checksum), more only if the pass began less than 12 ms ago. The first version waited for the whole song: up to 118 to 192 fields, while the game leaves 255 passes for song 13 and 89 for 1B before the next request. So `tools/bank.py` now lays the samples in the order in which they are first heard and works out how much must be there at the start (51 KB of 334 for song 13). 1B and 20 are limited to 192 KB, since at full size they need more than 220 KB at the start.

`tools/play.py`'s run of 9,000 passes with seed 1 in Chevoz NTSC: memory equal (`2288c189`), late fields 47 against 43 without, all four songs asked for in a stage started, longest wait 56 fields. In the recording song 13 matches the original's with 0.815 (the results' sounds play over it), 29 with 0.86, 09 with 0.977, 05 with 0.972, 03 with 0.969. 1B sounds for less than a second before 29 replaces it, too short to compare. 06, 1D and 20 did not occur in this run. Two earlier comparisons were not usable: song 06, which was not played, scored 0.74. The place of a song is now taken from the request's pass. `tools/slice.py`, which shares the disc and pack code, passed in both regions, damaged disc included. Mednafen for this change: see the next entry.

**Short songs in both emulators, 2026-12-31:** `tools/play.py 9000 1`, exit 0. Memory equal in Chevoz NTSC, Mednafen NTSC and PAL (`2288c189`), late fields 47, 12 and 5 (43, 5 and 5 before the short songs), all four songs asked for in a stage started, longest wait 56, 49 and 47 fields. Song 03 matches with 0.952, live pads pass.

**Memory access of the translated code, 2026-12-31 (E5):** Measured with Chevoz NTSC. Most accesses go through six helpers. Three faults cost time in all routines:
- `work_ram` was declared without its alignment, so the program read words at fixed addresses as two bytes.
- The game's stack pointer started as 00FF.... instead of FFFF...., so every push, pop and return missed the helpers' quick path.
- The C helpers may change eight registers, so values around an access had to be saved. They are now assembly for the SH-2 (`tools/m68c.h`) and change r0, r1, MACH and MACL only. The first version was slower (11,935 us), because it had no quick path for data in ROM and for the stack.

`tools/engine.py act-01 1200`: mean pass 10,459 to 9,268 us, worst 13,991 to 12,247. Late fields in the first 1,500 passes: act 4-3 from 171 to 46, 1-3 from 39 to 20, 0-1 from 5 to 1. Longest pass of 1-3 from 90.8 to 82.6 ms. Memory equal to the host in all of them. Free high work RAM 10,868 to 37,492 bytes. Tried and dropped: accesses made in place in the 30 busiest routines (the sort routine alone grew to 15 KB and the program no longer fitted), `-Os` for the translated code (22 KB smaller, speed not measured), helpers of its own for each file (no gain).

In act 4-3 the game's code takes 12.4 ms on average with the old helpers, drawing 1.7 and the planes 0.3. It was not the drawing, as first assumed.

**Signed branches, 2026-12-31 (E5):** A signed branch that is only reached from the compare or subtraction before it now uses that comparison itself, in 237 of 291 places, not the N and V flags. Mean pass of `act-01` 9,268 to 9,177 us, 2 KB smaller. Checked against the original: all 37 recordings exact as before (67,354, 67,359 and 67,354 passes in the three ways of running them) and `tools/starts.py` with all acts and the end of an act.

**Songs after the picture, and the full test, 2026-12-31 (E6f, E5):** A stage's own song is now read after its picture appears, like the short ones, not before. Three starts in 9,000 passes took 441 fields less than before, about 2.4 seconds each, a part of it from the faster code. A song asked for again starts anew.

`tools/play.py 9000 1`: memory equal in Chevoz NTSC, Mednafen NTSC and PAL (`2288c189`), late fields 33, 5 and 4, longest pass 81.7, 41.6 and 41.8 ms, seven songs started, longest wait 56, 57 and 53 fields, live pads pass. It ended with exit 1, because the song check expected the song to begin with the first sound. It now looks up to two seconds later. On the same recording song 03 matches with 0.952, and eight other songs fail with 0.72 at most. The corrected script then passed whole with 1,200 passes. Also equal: 19,500 passes with seed 2 in Chevoz (`a1103bc9`), 12 songs started, none dropped.

`tools/bank.py --chevoz` for the short songs alone: 06 0.952, 13 0.951, 1B 0.938, 1D 0.970, 20 0.946, 29 0.982. Songs 20 and 29 are 1 to 6 dB louder than the original's, cause not looked for.

Mednafen NTSC, 1,500 passes with seed 5: act 4-3 no late field, longest pass 15.6 ms (171 and 23.5 in Chevoz before the faster code), 4-1 none, 1-3 six, all from planes drawn anew.

The stop when a new partner is caught in the World Entrance stays for now. The game draws the partner in motion two to three passes after it chooses it, too late to read 80 to 240 KB, and there is no room to hold all candidates. It happened once in 180,000 passes with made-up buttons.

**Bosses on the disc, 2026-12-31 (E8 begun):** Until now the disc lacked the code for bosses: the made-up routes that find what a zone needs never reach one, so touching the goal of act 5 would have ended in routines that are not there. `tools/cover.py` on the eight boss recordings adds 4 to 142 routines and 1 to 8 data pages to a zone. First they did not fit: all 34 parts of all bosses hang on one jump table (8ACBFC) and became one routine of 60 KB, kept in memory for every zone. That jump now goes through the lookup, and routines are merged apart for the program and for each zone. Program 360 KB, blocks 81, 93, 79, 104, 48 and 20 KB (81,684 to 20,108 bytes), 25,204 bytes of high work RAM free with four more pages.

Checked: all 37 recordings exact on the host with the new split, eight boss scenes among them (67,354, 67,359, 67,354). On the Saturn side (Chevoz NTSC, 1,500 passes) acts 0-5, 1-5, 2-5 and 3-5 equal to the host. **No boss scene has run on the Saturn side yet**, and whether their pictures are all there is not checked. Mednafen not run since this change.

**First boss scenes on the Saturn side, 2026-12-31 (E8):** A test log can now hold both players at a boss's goal, as `tools/tours.py` does (`game_goal`), for host and Saturn alike. Correction to the entry before: the boss code on the disc was not complete. It followed the recorded fights only. With made-up buttons from the goals, 24 seeds of 6,000 passes each, nine more routines turned up (`tools/cover.py` takes `boot-ZA@x,y`). Now none is missing. All 37 recordings are still exact on the host.

Zones 1 and 3 need 81 and 76 pages of game data, more than there was room for, and did not load. Up to 72 pages stay in high work RAM, the rest goes to low work RAM. Left free: 12,916 and 8,656 bytes.

Chevoz NTSC, 3,000 passes with seed 3: all seven scenes of zones 0 to 4 end with the same memory as on the host, no routine missing. **The test still counts them as failed, rightly:** the pictures are not complete. `no_art` up to 77,464 in zones 0, 1, 3 and 4, unknown drawing commands in all, up to 4,400 (zone 3). Late fields 7 to 92, longest pass 21 to 251 ms, and one song dropped in each scene of zone 2. Mednafen not run.

Ordinary acts, 1,500 passes with seed 5: 0-1, 1-3, 2-4, 3-2, 4-3 and 5-1 equal to the host, nothing missing, late fields 1, 19, 1, 0, 45 and 0. **Correction:** the first version of this entry, commit b28cca4, said five acts had passed when only 0-1 had run. The host had stopped at 1-3 because the pair given, 5, is not a character. The others ran after that commit.

**Boss pictures, 2026-12-31 (E8):** The game unpacks a boss's pictures into 32X memory when the boss begins (groups 18, 31 and 6A in zone 0, 45 and 56 in zone 1, 37 and 3F in zone 3, 33 in zone 4). `tools/play.py` took all pictures from a moment before that. It now takes these from boss recordings made with `SCENE=3600 python3 tools/tours.py boss-00 boss-10 boss-20 boss-21 boss-30`. They are 40 to 102 KB, so the pictures of a zone reach 261 KB. The two characters are now packed by their real size, the largest pair 436 of the 480 KB kept for them, and it fits.

Two display list commands were unknown. 7 is a window that later drawing stays inside: left, right, top, bottom (the monitor of zone 2's boss, and the closing title card). It uses the user clipping of VDP1. 19 asks to unpack picture groups, group and place each, and draws nothing.

Chevoz NTSC, 1,700 passes with seed 3: six scenes of zones 0 to 4 equal to the host, no unknown command. Pictures looked for and not found: 332, 1,669, 0, 0, 0 and 340. One reason is known: groups 31 and 6A use the same place one after the other, and one recorded moment holds only the later one. Longest passes 251 ms (zone 1) and 167 ms (zone 3), late fields 5 to 67. The stills show the bosses of zones 0, 1 and 3, by eye like the original's, not compared dot by dot. No boss was beaten. Ordinary acts 0-2, 1-1 and 3-3 with the largest pair, 2-1 and 4-2: equal, nothing missing.

**The last boss pictures, 2026-12-31 (E8):** Groups 31 and 45 are gone again at frame 3,600 of the boss recordings, because the next group is unpacked over them. A second recording of the same scenes with `SCENE=1640` (early-00, -10, -30, -40) has them, and `tools/play.py` uses it first. Pictures 31.2 and 33.0 are 23,808 bytes, more than any loading place in VDP1 memory. The last of the five large places now holds that much, and smaller pictures use it only when the other four are busy.

Chevoz NTSC, 1,700 passes with seed 3: zones 0, 3 and 4 no picture missing, zone 1 one (56.34, 189 times). Memory equal in all. Room for the pictures of a zone went from 224 to 231 KB plus what the characters leave. The worst sum, zone 1 with the largest pair, is within it by calculation (276,736 of 279,552 bytes), not run in a boss scene. Free: 10,868 bytes high, 1,488 low.

Regression: `tools/play.py 9000 1` on the version before this step passed whole: Chevoz NTSC, Mednafen NTSC and PAL equal, late fields 33, 5 and 4, song 03 0.955, pads pass. On this version `tools/play.py 1200 1` passed whole, and acts 1-1 and 3-3 with the largest pair, 2-4 and 4-3 are equal with nothing missing. No boss scene has run in Mednafen or on a console.

**A picture in two halves, 2026-12-31 (E8):** Picture 34 of group 56 (32,000 bytes) is now cut in two by `tools/engine.py`, the lower half under number + 128, and drawn as two. Chevoz NTSC, 1,700 passes with seed 3: the scenes of zones 0, 1 and 3 equal, no picture missing. `make test` passes. Ordinary acts and Mednafen not run again after this change.

**Fault found by looking, not by the memory check:** stills of zone 1's boss introduction (passes 1,010 to 1,400) against the original's recording. The cannon and the chequered ground match. Around the window the original is black and has no score display, here the planes show large garbled dots and the score is on top. Cause not looked for yet. So the introductions of the other bosses need the same comparison.

**Zone 1's boss introduction, 2026-12-31 (E8):** Fixed. Command 15 colours whole rows, and a colour with the front bit (128 here) lies before the planes. It was always put behind them. Such rows are now drawn as VDP1 shapes in front. The window of command 7 also holds for the lists that follow, until another one, so the score is cut off as in the original. Six stills of passes 1,010 to 1,400 now show the original's black frame, by eye. Not settled: the ground beside the cannon near the end is white here at pass 1,400, and purple in the original's still at frame 1,919. They may be different moments.

Chevoz NTSC: six boss scenes of 1,700 passes and acts 1-1, 2-4 and 4-3 equal, no unknown command, no picture missing. `tools/play.py 1200 1` in both emulators, NTSC and PAL, passes.

**OPT-9c:** Ran `python3 tools/comparison.py --test` and `python3 tools/showcase.py --test` with Janus. Private fingerprints saved in local/studies/toggle-hashes. The first comparison was black. Corrected the CRAM word index and second VDP2 character read slot. Chevoz NTSC with no cart matched all three inputs exactly, including wrap in both directions and return to menu. Repeated C and Right with pad two. No VDP2 read warnings on Original or pad-two Sunset. Mednafen regional builds booted to the menu with 474 NTSC and 372 PAL updates. No console check yet. Verified both ZIP members against the tested all-region files. Ran `make test` before and after. Only source and notes are public.

**OPT-9d:** Rechecked the three private capture hashes with `shasum -a 256 -c local/studies/toggle-hashes`. Ran `python3 tools/comparison.py --test` and `python3 tools/check_fade.py`. Seven manual captures and eight timed checks passed in Chevoz NTSC including pause, resume and manual override. No missed VDP2 reads during the timed checks. Mednafen booted the regional menu builds (473 NTSC and 367 PAL updates). Compared both private ZIP members with the tested all-region build. Ran `make test` before and after. PAL fade speed, visible RGB555 stepping and physical controls still need hardware review.

**OPT-9e.** Based on 281bed5. Ran `uv run --no-project --with numpy python optional/daylight/build.py --check` with the current private playable inputs. Checked directory and item CRCs, relinked zone blocks, compared ZIP members byte-for-byte with the all-region disc (ZIP SHA-256 `048c7f42f090c028359e855a147f4c42cffef7215895fb595012136239bf6501`). Static headroom 8,532 high and 1,488 low bytes. Local C harness checked each phase at 50 and 60 Hz and the integer luminance calculation.

Chevoz NTSC, no cart, same two-pad input as `play.live` through field 3100. Direct blending had 487 late fields, lookup optimization 8, staging before blank 1 versus 0 on the main disc. Final build had 1,722 passes, worst 16,441 us, 111 plane updates outside blank versus 64 on main, no unfinished draws or lost calls. Repeated with pad1b 127 for eight fields starting at 3020, 3040 and 3060 for successive presets, then 247 at 3080 for restart. Only CRAM entries 64–127 differed between captures. Restart PNG matched fixed Original.

Fixed Original also matched the main disc PNG at field 3099, aligned by game pass. Seed 1 replay matched host CRC `c7aa96df` at 2,048 passes, two late fields, 205 outside blank, no unknown or missing art. Ran `make test` before and after. Console appearance, timing and PAL playback remain unverified.

**OPT-9g.** Based on ede8603. Ran `uv run --no-project --with numpy python optional/daylight/build.py --foreground --check`. The staged variant uses VDP2 offset A only for NBG0. Checked signed channel encoding and layer bits against Janus VDP2 fields and map headers. Host harness `cc -O2 build/daylight-both/check.c -o build/daylight-both/check && build/daylight-both/check` checked the endpoints and at most one offset unit per field in uninterrupted 50 and 60 Hz cycles. Static headroom high 8,516 and low 1,488 bytes.

Repeated OPT-9e's five Chevoz NTSC no-cart captures at field 3100. CRAM matched each corresponding background-only capture, with Original and restart PNGs identical to OPT-9e Original. Read back NBG0 offsets (−26, −45, −48) mid-transition, (−8, −36, −54) at Sunset and (−76, −68, −32) at Night. Reviewed the three preset images. One late field and 114 plane updates outside blank in 1,722 passes, versus one and 111 for OPT-9e. ZIP SHA-256 `cfa9976364e5ba88071004018b05713dd3c91d4888f468e15a30eafba6ee8eca`. Verified both members against the tested all-region files and rechecked the unchanged OPT-9e ZIP fingerprint.

Seed 1 replay matched host CRC `c7aa96df` at 2,048 passes, two late fields and 225 outside blank. No lost calls, unknown or missing art, or unfinished draws. Ran `make test` before and after. PAL playback and console timing, including near-black clipping on a TV, remain unverified.

**OPT-9h.** Based on 276ed04. Ran `uv run --no-project --with numpy python optional/daylight/build.py --actors --check`. Reviewed private Botanic sprite groups and the score/icon paths. Groups 0–15, 20, 24, 27 and 36 select the duplicate bank during lighting. Other sprites retain the original bank. Local C harness `build/daylight-actors/test.c` checked all 65,536 input words at 513 phases, including priority bit masking and the group selections. Static headroom 8,004 high and 1,488 low bytes. Compared both ZIP members against the tested all-region files. ZIP SHA-256 `162f151469369769059bd4c9a9556d5415de7934cd2ff2acd77bba8cebee3a5e`. OPT-9e and OPT-9g fingerprints unchanged.

Chevoz NTSC no cart at field 2400 with zero through three R presses (2150, 2170, 2190, eight fields each). Compared Night with OPT-9g at the same field. All 1,544 differing pixels were inside x 113–202, y 79–134 around the players. HUD unchanged. First moving capture rejected later pad events beyond the stop field. Trimmed the input list to events before each stop and repeated. Live pad mask 2804, one late field in 1,722 passes, worst 16,789 us. Seed 1 matched host CRC `c7aa96df` after 2,048 passes with two late fields, 241 outside blank, no missed calls, missing art or unfinished draws.

The first build missed group 27. At field 2812 the green enemy still selected bank 256. Added group 27, rebuilt, repeated the host check and verified the final ZIP members. The [texture regression check](optional/daylight/README.md#characters-and-enemies) failed on the first dump as expected and passed on the corrected automatic, Sunset and Night dumps. Compared Night against KC TWILIGHT at the same encounter. HUD rectangle (0,0) to (118,56) unchanged. Rechecked field 2400 Night against the first build. Ran `make test` before and after. Console timing, PAL playback, other enemy variants and boss appearance remain unverified.

**OPT-9i.** Based on 21639f0. Ran `uv run --no-project --with numpy python optional/daylight/build.py --compare --check` and `python3 optional/daylight/check_compare.py`. Chevoz NTSC, no cartridge, two pads at fixed Night. Switched from the default Z to X at 2640, then Y at 2690 and Z at 2740 in successive runs. All three field 2812 PNGs matched their respective standalone discs byte for byte and differed from each other. Rechecked enemy bank 512 and HUD bank 256 on Z with `check_actors.py`. Local staged header harness `cc -DLIGHT_COMPARE -O2 check.c -o check && ./check` in `build/daylight-compare` switched every 17 fields through 50 and 60 Hz cycles and verified uninterrupted phase, foreground enable and sprite selection. Static headroom high 8,004 and low 1,488 bytes. Both ZIP members matched the all-region test files. ZIP SHA-256 `718e091a0a15170a2dc1e0512570f82fb8e905a70a24c20c4f5732371da6aed5`. All three standalone ZIP fingerprints unchanged.

Live mask 2804, two late fields in 1,721 passes, worst 17,917 us. Seed 1 matched host CRC `c7aa96df` after 2,048 passes, one late field, 270 plane updates outside blank, no lost calls, missing art or unfinished draws. Ran `make test` before and after. Hardware and PAL playback remain unverified.

## Storage review, 2026-12-31

Fast-forwarded from 6761d7b (six baseline tests passed) to 5d417d9. The expanded baseline exposed Python 3.9's missing bisect key argument and an Apple Clang 17 AddressSanitizer startup stall. Stopped stalled readers. The x86-64 retry failed three checks and swapping just the runtime failed ABI matching. With Python 3.12 and matching native conda-forge Clang and compiler-rt 23.1.7, `make test` passed all 27 with sanitizers. Use an isolated package cache for future temporary toolchains.

Ran `du -sk`, checked references and ran `python3 tools/clean_replays.py` before and after `--apply`. Removed 63 identical second-pass frames (9,216,504 bytes), then zero candidates. Retained both traces per run. Removed three clean updates.sh screening clones after checking Git state, fetching the exact revisions in docs/dependencies.md into temporary bare repositories and running `git fsck --full FETCH_HEAD`. Archived an early short replay of uncertain route (18 files, 2,582,200 bytes). Verified paths, sizes, manifest and SHA-256 at destination before removing the local copy. Total build allocation removed was 104,544 KiB before test scratch and cache costs.

The console-test archive passed its checksums. The cloud mount and direct archive are the same filesystem objects. No remote deletion. Corrected an initially blank archive index label and verified the row. Transfer skipped Mac provenance attributes. File contents verified through the container mount and archive account, while direct cloud service-user access was denied. Left permissions unchanged. Plex health passed.

After cleanup, `shasum -a 256 -c tests/replay.sha256 tests/screens.sha256` matched both traces and three screens. `python3 tools/compare.py` matched 2,520 frames and 84 checkpoints for each of three pairs. `python3 tools/ledger.py` confirmed 906,892 and 1,048,576 bytes free. No new hardware run. Restore the early replay per its private README into empty staging, copy matching first-pass RGBs back to the paired directories and fetch screening pins by hash if needed. Undo policy edits by discarding only this patch before commit or reverting its commit afterward.

**Picture unpacker by hand, 2027-01-01 (E8):** Weekly usage had reset, work goes on. The long passes at the start of a boss are one routine, 8F492A: it unpacks 17 to 25 KB of pictures (Nemesis format) into video memory. It is now written by hand in `saturn/engine/video.c`. Variable shifts are a library call on the SH-2, so it multiplies by table values. Longest pass in Chevoz, zone 1: 251, now 129 ms, zone 3: 167, now 88 ms. The original stands still for 47 frames (783 ms) and 4 frames (67 ms) at these places, counted from the times of its display lists.

Checked: all 37 recordings exact with video memory (67,354, 67,359, 67,354), and 13 runs of 3,000 passes with made-up buttons equal to the translated routine.

Boss scenes in Mednafen NTSC for the first time, 1,700 passes with seed 3, zones 0 to 4: all equal, no picture missing, late fields 1, 15, 0, 9 and 1, longest pass 24.2, 98.9, 15.4, 66.7 and 18.5 ms. Of zone 3's 44 late fields in Chevoz, 30 fall where the test moves the players across the stage at once. The original itself has about 60 passes of more than one frame in zone 2's recording. So late fields there are not followed up.

Introductions beside the original's stills, by eye: zones 0, 3 and 4 alike. In zone 2 the original shows Robotnik's head in the monitor where a blue scene is seen here, not settled yet.

**Two video registers and colour 0, 2027-01-01 (E8):** The monitor of zone 2's boss showed a blue scene instead of Robotnik's machine. The list and video memory were right. The game moves plane B to the map of plane A there (VDP register 4, `8406`) to hide what plane B is being prepared with. `video_port()` ignored all registers but the step, on the wrong claim that the others never change in play. Registers written in 12 runs of 6,000 passes: the map of plane B changes once in zone 2, and register 11 changes between `8b03` (scroll by line) and `8b00` (whole picture) in zones 1, 2, 4 and 5. Maps and scroll mode now follow the game. Before, both came from one recorded moment of the stage. Other registers are still ignored: display on and off, backdrop, shadow mode (`8c89`) and scrolling by columns (`8b04`, once in zone 1).

The white ground in zone 1's introduction, open since 2026-12-31: empty 32X dots hide the planes when colour 0 itself lies in front. Now drawn, and purple as in the original.

The first version made map-heavy passes 2.7 ms longer. Map rows now have their own loop, and the register code stands apart so that `video_port()` saves no registers. Chevoz, 1,500 passes, before and after: 0-2 longest 16.5 and 16.7 ms, late 1 and 1, 1-2 82.7 and 82.5, late 30 and 33, 4-2 20.2 and 20.2, late 7 and 9.

Chevoz NTSC: six boss scenes of 1,700 passes, acts 0-2, 1-2, 4-2 and 4-3 equal with no picture missing. All 37 recordings exact on the host. Stills of zones 1 and 2 match the original's by eye.

`tools/play.py 9000 1` on this version passes whole: Chevoz NTSC, Mednafen NTSC and PAL equal, late fields 33, 5 and 4, song 03 0.954, live pads pass.

Storage, asked for by the owner: `build/` went from 28 to 10 GB. One-off probes and the recordings that `tools/mame.py` and `tools/starts.py` make were deleted. The recordings of `make tours` are packed with the file system's own compression, and all 37 are still exact when read.

**The round opening had the wrong colours at every end of an act, 2027-01-01 (E8):** Boss fights were played to their end for the first time. Host runs with made-up buttons end the fights of zones 0, 1 and 2. That an end comes does not show that the boss was beaten. Zones 3 and 4 do not end within 12,000 passes with eight seeds.

- Before each opening the game sends the 32X message 7 with `51BC`: unpack group 51 (hex) again with its colours from 187 on. The Saturn ignored it and drew the colours 1 to 31. The entry of 2026-12-30 (E3) was wrong to call the opening checked. It was compared with `end-01`, a recording into which memory was written after the message, so it shows the wrong colours too. Five boss recordings show the purple ones. A new recording of zone 2's end has every dot of the picture 187 higher than in the cartridge, and nothing else moved.
- The message is the same in all nine acts tried, so `layer.c` adds 187. Other uses of the message (two more places in the code) are not looked at.
- What the list draws after the opening stays in front of it: score and players. Saturn sprites have a level above the layer for that.
- The picture was also cut in two by the rule for large pictures and came out as two quarters. It stays whole now.

Chevoz NTSC: zone 2's end at 2,060, 2,080 and 2,140 passes, zone 1's at 2,380, act 0-1 to its end (5,660 passes), acts 0-2, 1-2, 4-2 and 3-1 for 1,500: all equal to the host, no picture missing, late fields as before. By eye the ends look like the original's. Mednafen not run on this version.

Found and open: zone 3's fight stops drawing after some time, at a display list command that is not known yet (seed 2, 5,000 passes).

**Shapes that the game brings along, 2027-01-01 (E8):** The unknown command of the entry above was not a new one. Display list command 11 gives the 32X a flat shape (slot, number of corners, x, y and z of each), and command 12 turns it. The Saturn skipped 11 and knew only the twelve plates of the title cards, so zone 3's shapes 14 and 15 counted as unknown, 1,014 times in 5,000 passes. The older note that 11 is a table for command 24 was wrong. There are 16 slots now, with the plates as their start in every stage. Shapes with more than four corners are drawn as triangles that share the last corner, which is exact for all shapes seen. Zones 0, 1 and 2 bring shapes to slots 0 to 9 too, some with depth. No run here drew one of those with command 12, so the depth part is not compared with the original.

Chevoz NTSC equal with nothing unknown: zone 0 for 1,500 passes, zones 1 and 2 (goal 1504,1088) for 1,700, zone 3 for 2,300 (before the slots were widened also 5,000). Mednafen NTSC: zones 1 and 2 for 1,700 passes equal. `tools/play.py 1200 1` passes whole in both emulators, NTSC and PAL, no late field. This includes the round opening's change only as far as it builds: no act ends within 1,200 passes, and its picture was seen in Chevoz only.

Next by the owner's question: X1, the drawing test for the 3D special stage.

**X1, the special stage's polygons on Saturn, 2027-01-01:** `tools/capture.c` has a new option, `POLYGONS=1`, that writes the clipped polygons. SDRAM 0x6004654 stores a polygon's first corner, 0x600465E the others, and the fill that follows has the colour. `tools/special.py 700 1100 1500` draws three pictures of course 0 with VDP1 and passes in Chevoz NTSC and Mednafen NTSC and PAL. Longest: 18.2 ms of 33 ms. Table in docs/composition.md. The tool takes the recorded list that explains the original's picture best, since a list is on screen some frames after it is made. Taking the newest one gave 25,658 differing dots at first.

Two facts for X2. The special stage's 3D program is SH-2 code in SDRAM 0x6000000 to 0x6007FFF, loaded for this stage, and the Saturn has the same kind of processor at 28.6 MHz, against 23 MHz in the 32X. So its arithmetic could run nearly as it is, with the routine that fills shapes replaced by VDP1 commands. Not tried.

Open: how long the arithmetic takes, the line walls of courses 6 and up, column scroll, and a console.

**X2 begun, the special stage's program on the host, 2027-01-01:** The special stage is one SH-2 program in the cartridge at 0x77800 (0x9000 bytes, copied to SDRAM 0x6000000 at power-on, mode 8 of its command table). It holds rules, courses' logic, 3D arithmetic and drawing. The 68000 only sends the buttons (A15122) and plays the sounds that come back in A15120. SDRAM 0x6001110 starts it, 0x6004B10 is one pass and one picture.

`tools/sh2.c` runs that program on the host (never shipped) and `tools/tunnel.py` compares: with the buttons of a recorded run, 727 of 727 pictures have the same polygons as the original, 68,503 in all, in the same order with the same corners. Other alignments of the buttons by one picture fail after 381 to 383 pictures, so the buttons matter to the result. Waiting for the vertical blank runs its handler (0x6001280), so a picture always takes two fields here. Division by zero happens and gives the chip's overflow value. Not modelled: clocks, and the second processor, which only mixes sound here.

Instructions in a picture: median 290,942, most 418,976, filling included. Open: the same program on the Saturn, courses 1 and up, other characters, a second player.

**X2, memory for the Saturn, 2027-01-01:** docs/special.md holds the plan: the original's own program runs on the Saturn at its own addresses, and only its hardware accesses are replaced. `tools/course.py` lets the host run the original's start, saves the memory before the first picture, and moves the routine for numbers (0x60004E8 to 0x60006FF, the only part below 0x6001000 that a picture uses) to 0x6002300, where only other modes live. `tools/tunnel.py` runs both: from the prepared memory 727 of 727 pictures are equal again, with everything below 0x6001000 out of bounds. Courses 0 to 5 run to their end (674 to 1,292 pictures with the buttons of that run) without touching that area; course numbers 6 to 9 behave as 0 to 3 in this run, so there seem to be six courses. Courses 1 to 5 were not compared with the original. A picture reads only 0x80000 to 0x800FF of the cartridge in courses 0, 2, 5 and 7.

Instructions in a picture by part, over 727 pictures: filling 39%, polygon edges 19%, list and sorting 14%, rules 11%, screen clipping 7%, sprites and clearing 8%.

**X2, the original's 3D program on the Saturn, 2027-01-01:** `saturn/special` loads the prepared memory at the program's own addresses (0x6001000 to 0x603FFFF), lies itself from 0x6040000 on, and replaces the wait for the picture, polygon filling, two sprite routines and three waits for other processors. 32X registers are ordinary memory. `tools/tunnel.py --saturn` runs the recorded buttons for 727 pictures: memory (0x6003800 to 0x60038FF, 0x6008000 to 0x603A8FF) and all 81,395 polygons are equal to the host in Chevoz NTSC, Mednafen NTSC and Mednafen PAL. Arithmetic, rules and commands take 7.4 ms (Chevoz) and 7.9 ms (Mednafen) a picture, 10.1 at most, of the 33.3 (PAL 40) that two fields give. No picture was late. Up to 183 commands. Sprites are not drawn yet, 12,975 calls were only counted, so their time is missing from this.

Found on the way: the program reads 256 bytes of the cartridge (0x80000), which was noted before and then left out, so the movement differed from picture 19 on. The host now refuses cartridge reads from the prepared memory. The list of `POLYGONS=1` leaves out polygons too narrow for the 32X's fill register (12,892 of 81,395). `cpu_perf_init` before `disc_init` lost the timer's overflows and gave absurd times. The stack gate in tools/ledger.py now also accepts a stack above the program.

Open: sprites, the planes behind, pads, sounds, a console. Dots (0x6004A82) and lines (0x6004ABC) did not occur in courses 0 to 5 with these buttons.

**X2, sprites, 2027-01-01:** The two sprite routines are VDP1 commands now. Six courses with these buttons and two characters use 57 to 71 pictures of 32 to 54 KB in all, so each is unpacked into video memory once and stays. Same test as above: memory and polygons equal in all three runs, 7.7 ms (Chevoz), 8.1 and 8.2 ms (Mednafen NTSC and PAL) a picture, 10.8 at most, up to 197 commands, none late. The last picture (Chevoz) against the original's own drawing on the host: 3,337 of 40,223 dots differ, 312 of them from every neighbour too, all on edges, thin lines and shrunk spheres. Only that one picture was compared.

The wait at 0x4005 is for the second processor, which clears the picture. Without that the host's picture had leftovers. The 32X program thus gives about 8 ms of work to one SH-2 here, where the original needed two fields with filling.

**X2, the planes behind, 2027-01-01:** `saturn/special/planes.c` does by hand what the 68000 does for each field in this mode (0x927A46 scroll, 0x927AC8 colours): plane A moves as a whole, plane B has a wave by line and by 16-dot column, three palettes cycle at random speeds. Cells and maps come from the recording, tables from the cartridge. The recording's counters show one step for each field: 400 between frames 700 and 1100. Compared with the original's frame 1100 (picture 331, planes started 17 steps earlier): 4,308 of 64,000 dots differ in the upper 200 lines, on polygon edges and in the cycling colours, whose chance number differs. That single picture was compared, in Chevoz. The black border of the original, sprites there, is four polygons.

The full test again with character 0: see `tools/tunnel.py --saturn`, memory and polygons equal in all three runs.

**X3, line walls, 2027-01-01:** Courses 6 to 11 are 0 to 5 with their walls as outlines: 75,499 closed outlines in the first 400 pictures of course 6, drawn at 0x6004ABC without clipping before. This corrects the note above that 6 to 9 behave as 0 to 3: only the count of pictures was looked at there. Each outline is VDP1 lines now. Course 6 for 727 pictures: memory, polygons and outlines equal to the host in all three runs, 10.9 ms (Chevoz), 11.2 and 11.3 ms (Mednafen) a picture, 15.4 at most, up to 653 commands, none late. Of the last picture 2,839 of 8,732 dots differ from the host's, mostly where a line steps to the next row. Lines were not compared with a recording of the original.

**X3, all courses, 2027-01-01:** `tools/tunnel.py --saturn 0 1 2 3 4 5 7 8 9 10 11` after course 6 above: memory, polygons and outlines equal to the host in all 33 runs (Chevoz NTSC, Mednafen NTSC and PAL). Solid walls 7.6 to 8.6 ms a picture, 13.4 at most; line walls 10.7 to 12.0 ms, 19.2 at most (course 7, picture 329). None late at 30 pictures a second. The buttons were those recorded for course 0, so the later courses were driven blindly, and course 4 and 10 ended after 675 pictures.

**X3, 60 pictures a second, 2027-01-01:** Owner asked whether the spare time allows 60 instead of 30. The method and its limits are in docs/special.md. What went wrong on the way: (1) The first measurement said that VDP1 needs 223 lines at most. Wrong by a field: the change asked for inside the blank counts at its end, and VCNT does not move unless EXTEN is read before. Right: 300 on average, 440 at most, so the old drawing did not fit 60. (2) A change asked for on the last line of the blank still counts at once, and a timer interrupt left from the start came inside the blank. Changes are now asked for outside the blank only, with VDP1 idle, and SCU timer 0 asks 4 lines after the blank. (3) A leftover draw-end interrupt put the count of lists out of step, and then steps came every field, the game at double speed. (4) The place was read after the program had moved it on: two views 12 units apart in turns, seen as a shake in five consecutive refreshes while paused. After the repair neighbouring refreshes differ in 3,772 to 6,679 dots while moving, refreshes two apart in 7,859 to 11,074.

Checked so far with `tools/tunnel.py --saturn`: courses 0 and 4 in Chevoz NTSC, Mednafen NTSC and PAL, course 7 in Chevoz, whole runs of 727 (675 in course 4) steps. Memory, polygons and outlines equal to the host, no step late. Extra pictures 722, 669 and 722, of which 17 were left out in course 4 in Chevoz and none elsewhere. A step's picture takes 12.6 to 13.2 ms with solid walls, 18.5 at most.

**X3, all courses at 60 pictures a second, 2027-01-01:** `tools/tunnel.py --saturn 0 4 7 10 1 2 3 5 6 8 9 11`, whole runs: memory, polygons and outlines equal to the host in all 36 runs (Chevoz NTSC, Mednafen NTSC and PAL), no step late. A step's picture takes 11.2 to 13.6 ms on average, 20.1 at most (course 1 in Chevoz). Slowest drawing 246 of 263 lines on NTSC, 273 of 313 on PAL. Extra pictures left out, of 669 to 722: course 4 17 and course 10 19 in Chevoz, course 10 20 in Mednafen NTSC, courses 1 and 2 one and two in Chevoz, none elsewhere. The buttons are course 0's as before. This replaces the "so far" of the entry above. Not tried on a console.

Storage: 46 emulator folders of these runs and one-off probes deleted, about 48 MB, all reproducible. Two folders of unknown origin stay.

**PAL set aside, 2027-01-01:** The owner has no PAL console and wants the PAL release in the backlog. V1, V2 and H3 moved to a backlog section in TASKS.md. `tools/tunnel.py` and `tools/play.py` run PAL only with `--pal` now. Programs still detect PAL. Two tasks were added that no list had: long sessions (Q6) and delay from button to picture (Q7).

**X2, live pads, sound and the end of a course, 2027-01-01:** docs/special.md has the facts. `tools/tunnel.py --ends --saturn 0 7`, NTSC in Chevoz and Mednafen: memory, polygons and outlines equal to the host for courses 0 and 7, and for course 4 to the program's own return, lost and with the won flag set by the test. None late. In Mednafen PAL the same passed for course 4, recorded and lost, before PAL was set aside. `--live` in Chevoz: right, left, a jump and pause through the emulator's pad arrive, the song matches the original's recording with 0.98, and without buttons the rings run out, the picture fades and the course starts again. The won page was forced, no course was won by play. Memory of sound effects was not compared one by one: only their count. Courses 1 to 3, 5, 6 and 8 to 11 were not run again on this version.

Found on the way: (1) VDP1 draws in every field until the first change, and ran into the first list while it was being made. It hung in both emulators once loading took longer. Command 1 is the end now until a list is ready. (2) `vdp2_sync` takes VDP1 over, so it is used before its setup only. (3) The long at 0x24000200, next to the won flag, needs an address that divides by 4. (4) The host began the last fade with black instead of the course's colours, so its memory was wrong and the Saturn's right. (5) The page's pictures lie where the course's were, so the list of unpacked pictures is emptied. (6) Three colours pulse during play, which was missing before.

**X2, the way into the special stage and back, 2027-01-02:** docs/special.md has how. `tools/play.py --ring 0`: made-up buttons, both players held at the ring of zone 0 act 1 with 60 rings, course 4 with Vector and recorded buttons until it is lost, then the World Entrance. After 2,600 passes work RAM equals the host's (d7c5f6f5) in Chevoz and Mednafen NTSC, nothing lost or unknown. Pictures looked at in Chevoz: the act's results, the special stage with 60 rings, the World Entrance. One pass in the World Entrance took 79 ms in Chevoz and 39 in Mednafen (pass 2,483), not looked into.

**Found: the end of every act was missing on the disc.** The routes that find what a zone needs never reached a goal sign, except in zone 2. So touching it in zones 0, 1, 3 and 4 would have called routines that are not there (0x890610 and up to 30 more in a zone). `tools/cover.py` was run with the players held at the sign of all acts 1 to 4 (names end0 to end4, 6 seeds of 5,000 passes) and at the ring of act 1 (ring0 to ring4, 12 seeds of 6,000), then added with `--add`. Nine routines had not been translated at all. These routines lie in low work RAM, since high work RAM has 6,756 bytes left.

**All five zones through the ring, 2027-01-02:** `tools/play.py --ring 1 3 4 0 2` (act 1, seed 1, 2,600 passes, zones 1 and 3 with the special stage won, 0, 2 and 4 lost): memory equal to the host's in Chevoz and Mednafen NTSC, CRC 33619a8, 892663e2, 4215a645, d7c5f6f5, eb5272a7, nothing lost or unknown. Three faults on the way:
- Zones 1 and 3 did not load ("STATUS 4"): with the pictures of an act's end they no longer fitted. Title cards held the six zone names in every zone, now only their own, 52 KB less. The build stops if the largest pair of characters would not fit. Free: 612 bytes of high and 3,840 of low work RAM.
- Zone 4 differed by one byte after the return: the held buttons of the pads were not kept.
- Display list command 20 was unknown, and everything behind it on the results page was missing. It is one number: style, x, y, 32-bit value (SDRAM 0x6000E54). The page was looked at in zone 2, Chevoz: time, ring and secret bonus and total count. `tools/cover.py` was run again for the ends of all acts, because its list walker stopped there too: no new pictures.

**X4 begun, the bonus stage on the host, 2027-01-02:** docs/bonus.md. A big ring inside the acts leads there, not a mode of its own, so the discs so far lack it in the middle of a stage. `tools/tours.py bonus-01` records the original with both players held at the ring of zone 0 act 1 and compares: 1,902 of 1,902 passes equal, without the counts at FFE004 and FFE006. First tries differed for two reasons of the test, not of the code: the recorder also saved memory when the interrupt set its flag (tools/capture.c now skips that), and the host kept setting 60 rings. All 37 older recordings compared again, each exact: 67,354 passes. That was with the new ends of acts. After the change of the checker only act-01 was compared again.

**X4, the bonus stage on the Saturn, 2027-01-02:** `tools/play.py --bonus`, acts 0-1, 1-1, 2-1, 3-2 and 4-1 with 60 rings, 3,000 passes each, over the bonus stage and back in the act: memory equal in Chevoz and Mednafen NTSC (CRC 15e3e4a, 86515752, e806204c, f0db2bc8, f0e2bb9), nothing lost or unknown. Pictures looked at, all from Chevoz: five after the return and six inside the bonus stage. The song 1A comes from the disc, and the act's song after it. Measured in zone 1 with a temporary build: the way in waits 106 fields in Chevoz and 154 in Mednafen, the longest pass in it takes 19 ms, 18 or 19 of some 1,900 come a field late. The way back is about 280 to 330 fields, estimated from the totals.

Memory was full twice. What only runs while the disc is read (`RARE` in saturn/play/main.c) moved to low work RAM, the space for pictures went from 711 to 698 KB after the title cards had shrunk, and recorded buttons may now be 12,000 passes at most, not 16,000. Free at the end: 900 bytes of high and 5,488 of low work RAM.

**Cleanup, 2027-01-02:** removed scratch of this day's runs from build/ (emulator folders, test pictures, memory dumps, saved older coverage lists). Kept: the discs, all recordings with the new bonus-01, and coverage lists. Three emulator processes left over from stopped special stage runs were ended. `make test` OK after it.

**Shorter way back from the bonus stage, 2027-01-02:** the entry above estimated 280 to 330 fields, too much. Measured in zone 1 with a temporary build: 195 fields in Chevoz and 252 in Mednafen, 36 and 44 of them the loading pages, 60 and 84 the pictures that stay, 82 and 113 those that are loaded. Now it reads only the 10 to 16 pages it needs of 30 to 41, no title card, and a boss only in act 5. Starts of acts 1 to 4 leave the boss out too. Zone 1: 78 fields less in both emulators for one start and one way back together. The way back alone was not measured again.

For this `tools/cover.py` went through the first big ring of all 25 acts of zones 0 to 4, 8 seeds of 6,000 passes each. Nothing was missing, and 80 more routines of the zones were reached. Boss picture groups were not drawn in 120 runs of acts 0 to 4 in the zones that have them. Techno Tower's block grew to 131 KB. Room came from buffers that were larger than what they hold (song, effects, picture lists), and the lists before data pages take 2 KB, not 4. Free: 2,948 bytes high, 8,528 low.

`tools/play.py --boss` is new: bosses of zones 0 to 4, 1,700 passes, equal in Chevoz and Mednafen NTSC (7db5ee24, 5c812a6c, 9122a55d, b6f448c5, 17193b01), no picture missing.

Regression on this version: `--bonus` and `--ring` for zones 0 to 4 and the normal 3,000 passes, all equal in Chevoz and Mednafen NTSC with the CRCs of before; live pads pass.

**Objects that were missing on the disc, 2027-01-02:** made-up buttons had been run from the start and the goal of acts only, and short new runs kept finding routines that no earlier run had reached. Now both players were also put next to up to three of every kind of object of every act (1,446 places in zones 0 to 5, two runs of 2,500 passes each, build/x2/every.sh). That reached 70 to 109 more routines per zone than the lists had, a few pages of data, and picture groups 2C, 38, 3B, 49, 57, 58, 66 and 67. Nine routines had not even been translated. Every disc before this one would have left these objects without their code. The same can still hold for what neither these places nor these buttons reach.

To fit it, the game's data is now kept in pages of 2 KB, not 4. A zone needs 105 to 129 of them (210 to 258 KB, 4 KB pages took 280 to 344), at no cost in the lookup. What is left is filled with the pages next to them, nearest first, in case a run missed something there. Zone 3's block is 145,088 bytes. Free: 15,236 bytes high, 3,520 low.

**Pause, 2027-01-02:** the comment that Start does nothing was wrong for the disc. The translated pause works in the whole loop, only the checker that steps recordings leaves it out. New: the sound stops and goes on where the game tells its sound driver to (A01C10). `START=97` for build/m68c_check presses Start every 97 passes, and `tools/play.py --pause` runs it on the disc.

**Logo, title, menus and credits on the host, 2027-01-02 (G):** `tools/cover.py` now also starts from a game mode. After 15 more routines were translated, modes 0, 8, 28, 38, 48, 60, 68 and 70 run on through each other for 6,000 passes with four seeds, nothing missing. Mode 40 stops at 8878C2 and mode 30 never gets past its first wait. Nothing is compared with the original yet. Plan in docs/front.md.

Regression with the small pages: `--boss`, `--bonus` and `--ring` for zones 0 to 4, `--pause` for zones 0 to 4 (de5f82d6, eb7f8481, dd4f6570, e2871b0a, a0c115da) and the normal 3,000 passes, all equal in Chevoz and Mednafen NTSC, live pads pass, the word PAUSE looked at in zone 1, silence in each pause heard in the recorded sound's level. All 38 recordings exact on the host.

**Both demos exact, 2027-01-02 (G1):** the original recorded from power on without a button, 8,900 frames. The translated game, also from power on, plays two SEGA screens, demo 1 (zone 3 act 2) and demo 2 (zone 0 act 3): 4,987 of 4,987 passes equal. The memory was taken over four times, at the first pass of each part, because loading takes another time there. Not compared on the SEGA screen: the counts of fields and pictures, as the original is late with the large logo. `python3 tools/starts.py demos`.

Mode 40 needed the instruction `movep`, mode 30 a third way to wait for a frame. With both in tools/m68c.py and 8 more routines all ten modes run on the host.

**All five demos exact, 2027-01-02 (G1):** there are five, not two. Recorded 23,000 frames from power on: 3-2, 0-3, 6-3, 2-1 and 4-1 and the SEGA screens before them, 12,869 of 12,869 passes equal, memory taken over 11 times at the first pass of a part. Zone 6, where a new game begins, had not been compared before.

**SEGA screen and title on the Saturn, 2027-01-02 (G1):** host coverage first: zone 6 has 564 routines, 101 pages and 28 groups of pictures, and the five demos went into the lists of their zones. All screens outside the stages together add 115 routines to the shared program, 66 pages and 24 groups. Not looked into: an endless loop on the host when players are moved to (864,112) in zone 6 act 3.

On the disc they are one more set, 0x10, with its pictures apart for each screen. Changed for it: a block of code may have 150 KB (zone 3 needs 150,460 bytes), the pack of this program has an index of two sectors (254 entries, 126 were not enough), a map may have 64 by 64 cells (register 16, the title). Free: 4,996 bytes of high and 3,168 of low work RAM, little.

Found beside the original's pictures: Metal Sonic was green, because the title unpacks that picture a second time with other colours, so it now comes from a later recording. The title also keeps pictures at 256 times their size until they fly in. Their corners do not fit VDP1's coordinates, so `sprite()` leaves out what reaches beyond -1024 to 1024. That took the unfinished pictures from 89 to 0 in Chevoz and from 616 to 2 in Mednafen. Not a fault: the searchlights are drawn in every other pass, in the original too.

`python3 tools/play.py --front 2200`: equal to the host in both emulators, crc 4e29bed7, no picture missing, longest pass 11 ms. Open: in one field a line one dot wide stood between the two halves of the sign while it flew in. Not tried on a console.

**Standing still for a minute, 2027-01-02:** found by accident. The pad log of a 21,922-pass attract run did not fit its buffer, the disc dropped it without a word and stood still in zone 0 instead, where it called a routine that no disc had (8A9D96, 7 times). On the host all of zones 0 to 4 reach it after about 3,700 passes without a button, then pictures 2, 3 and 7 of group 19 come. `tools/cover.py` has `idle-ZA` runs for this: 37,800 passes, past the time over at 36,000, acts 1 to 3 of zones 0 to 6, six pairs of characters. They add 25 to 78 entries to each zone's list. A first try with 42,000 passes ran on into a demo and mixed in other zones, so those lists were made again.

To make room: `MORE` is 16 pages, not 24 (no zone needs more than 130 of now 140), `rows` holds 640 pictures, and group 39, an enemy that zone 1 unpacks, is left out. No run draws it and no instruction found names it. If that is wrong, `no_art` counts it. Free: 2,948 bytes of high and 4,032 of low work RAM. Passes beyond a pad log now count as no buttons, and a log that does not load stops the disc.

`python3 tools/play.py --idle`, 5,000 passes in act 1 of zones 0 to 4: equal to the host in Chevoz and Mednafen NTSC, nothing missing (7d327eaf, d4cd7a58, bc1016df, a426d297, 228f2fc1). The long attract run with all five demos is still to be repeated.

**Menus on the disc, 2027-01-02 (G2 to G5, first step):** the title's menu has Scenario Quest (save slots, mode 60), Training (68, then player select 48) and Options (40, drawn over the title). All go on now, each with its pictures. The characters of player select are listed one picture at a time by `tools/cover.py` (X lines, 54), whole groups of five characters would not fit. A new game enters zone 6 by mode 58, which sets the zone itself after loading has begun: the disc loaded zone 0 and tried again for ever. `game-ZA` runs of cover.py now enter zone 6 that way.

`python3 tools/play.py --menus`, made-up buttons and Start every 500 or 400 passes, 6,000 passes, memory equal to the host in Chevoz and Mednafen NTSC: 500 goes title, Data Load, new game in Isolated Island (3bcef0da), 400 goes options, title, training, player select, zone 5 (b01b492c). **Wrong on the screen:** the words of the title's menu, and in Data Load the heading, arrows and brick wall, do not show. Picture 0 of group 50 is asked for and missing on the second path.

**Menus right on the screen, and the disc starts at the SEGA screen, 2027-01-02:** looked at beside the original on the same routes: title menu, options, sound test, Data Load, Training, Play Style, Player Select, Combi Select, credits, and a new game in zone 6. What was wrong, all of it unseen by the memory check:
- The 32X's priority bit (A15180, bit 7) changes in play: the title's menu turns it over. It is now followed.
- The table of sprites (register 5) and that of the scroll values (13) lie elsewhere in some menus. Both are now followed. Outside the acts sprites come from our copy of the video memory.
- Old pictures stood on the screen while the next ones loaded. Planes and sprites are now off from `game_enter` to the first new picture when a menu, the title or the SEGA screen is on either side.
- Characters were invisible in acts on today's builds only: their pictures were made with the priority of the last snapshot read, a menu's. `tools/play.py` now stops if a character's picture would lie behind the planes.

The live pads press Start from the title to a new game in Isolated Island, then run and jump: passes. Credits for 4,000 passes equal the host's (4e4bb03b), but song 26 is asked for there and dropped. Not checked: endings, saving (nothing is kept yet), two pads in the menus, a console.
