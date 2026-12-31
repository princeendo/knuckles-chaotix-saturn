# Plan: the translated game code on the Saturn

The owner chose the mixed method on 2026-12-30 (docs/porting.md). This is the order of work that brings it into the playable stage. The present stage (docs/stage.md) stays as it is and playable until the new one is at least as good.

## Why it can work

`FREE=pass build/m68c_check ...` loads the original's memory once and then runs the translated code alone, with only the pads as input. All 37 recordings of `make tours` stay exact to their end, 67,354 passes in all, the longest 2,998 passes or 50 seconds. So does play in `route`, `encounter` and `duo` after the title card.

One bit still comes from the recording: whether the 32X's processor was late in that frame. On the Saturn our own drawing decides it.

## The border between translated and hand-written code

In all 40 recordings the translated code touches the hardware in few places, and it never reads from the video chip.

| What | Original routines | Saturn part, written by hand |
|---|---|---|
| Tiles, maps, scroll and Genesis sprites | 8F4000, 8F4084, 8F41B4, 889AD6, 8F50F4 | Copy to VDP2 memory, scroll tables, VDP1 commands |
| Rare text and tile loads | 8F49B8, 8F49C2, 8F4C2C, 8AFC76, 8AFC98, 8B1F7E, 8ACDD2, 8AABF8 | Same copy routines |
| Display list for the 32X | 883202, 8819A8 | VDP1 commands, as `make scene` does on the host |
| 256 colours of the 32X | 8831AE, 8AABB8, 8AB7B0, 882FD6, 8830B8, 883102, 8818AE and four rare ones | Colour memory, with the priority bit |
| Work given to the SH-2, mostly unpacking art | 882EE0, 8A94A2 | Loader and unpacker |
| Pads | 8F45E8, 8F45F0 | Saturn pads, both players |
| Sound requests | 8F6E76, 8F6E72, 8F6EFA | The existing music and effects code |

The original's chips are not imitated at run time. The routines in the middle column that copy, unpack or draw get a Saturn version that does the same job. Simple writes go through a function that keeps the next address.

## Steps

Each ends with a check against the original, a frame time and a commit.

- [x] E1. Video transfers, on the host first: `saturn/engine/video.c`. Tile memory, maps, colours, scroll values and sprite table equal the original's after every pass in all 37 recordings, running alone. Three routines that copy whole blocks are written by hand. The others write one value after another through `video_port()`.
- [x] E2. `saturn/engine` runs whole passes from a saved state with recorded pads, without a picture. `python3 tools/engine.py m-duo 260`: 1,839 passes in a row with two players, work RAM and tile memory equal to the host's (compared every 16 passes) in Chevoz NTSC and Mednafen NTSC and PAL.
- [ ] E3. Picture: planes, colours, Genesis sprites and the display list, with character art loaded picture by picture (docs/budget.md). Equal stills, as for the present stage. Done so far: all of this runs at full speed in both emulators, and five stills (zones 0, 1, 3, 5 and a boss scene) differ from the original in 0 to 314 of 71,680 pixels. What differs is the tether, which VDP1 shrinks with slightly different source pixels, and the moment at which "RINGS 0" blinks. Pictures that crumble into dots (commands 6, 13, 14) and the round opening at the end of a stage (25) are on a VDP2 layer of their own, which the second SH-2 fills. They are checked by eye only. Still open: filled shapes are written but not compared, the art comes from one saved state of the recording, and characters are unpacked (433 KB for the largest pair).
- [x] E4. Pads and sound: `saturn/play`, built and checked by `make play`. Act 1 of zone 0 can be played by two players with partner, tether, objects, song and effects. 5,400 passes with made-up buttons, the end of the act and a new start among them, leave the same memory as on the host in Chevoz and Mednafen, NTSC and PAL. At the end the act starts again. Start pauses, L, R and Start show a report. Not yet played by a person.
- [ ] E5. Speed: replace the slowest translated parts by hand-written ones until every frame fits. Done so far: direct block copies and a quick path to work RAM, 9.4 to 8.2 ms in Mednafen. Then the memory access of all translated code and signed branches, 10.5 to 9.2 ms in Chevoz. In Mednafen the slowest act seen (4-3) has no late field in its first 1,500 passes. What is left are the passes in which the game draws a plane anew, 42 ms. The largest parts before that, Mednafen NTSC mean: player movement and animation 2.4 ms (889C10, the movement is ready in saturn/slice), sort and display list 1.7 ms (880E18), background 0.8 ms (88804A), objects 0.7 ms (891D2A).
- [ ] E6. Start and end of a stage: title card, results, next stage, loading per zone.
  - [x] E6a. The original's own main loop runs translated (`game_run`): loading, title card and start of all 29 acts of zones 0 to 5 are equal to the original on the host (`tools/starts.py`).
  - [x] E6b. End of a stage on the host: the end of zone 0 act 1, its results and the World Entrance after it are equal to the original (`tools/starts.py end`). Ends of the other acts and the way out of the World Entrance come with P4.
  - [x] E6c. The whole loop on the host: act, results, World Entrance, the zone it picks, and on. Also partner choice, training choice, title, logo and demos run (`BOOT=18,0,1 ROAM=seed,frames build/m68c_check local/ju.32x /dev/null /dev/null`). Only the parts named in E6a and E6b are compared with the original.
  - [x] E6d. Zone 0 and the World Entrance on the Saturn through this loop, loading from the disc, with title cards, results and one song per stage. 9,000 frames over the end of an act, the World Entrance and the next act are equal to the host in Chevoz and Mednafen, NTSC and PAL.
  - [x] E6e. The other zones: code and data swapped per zone. All 29 acts of zones 0 to 5 load and run for their first 1,500 frames in Chevoz NTSC, equal to the host, with seven pairs of characters. The change through the World Entrance was run from zone 0 to zone 1 in both emulators. Not yet on a console.
  - [ ] E6f. What a start still lacks. Done: short songs within a stage, which start 0.3 to 0.9 seconds after the game asks. The stage's own song is read after its picture appears, which makes a start some 2 seconds shorter. Open: the rest of the wait while the disc is read, a few seconds, a new partner in the World Entrance without a stop, 32X pictures in the first part of a title card.

How it is split (`tools/play.py`, `saturn/play/main.c`): routines that three or more zones reach stay in the program (360 KB with the bosses, 47 routines of it that only run while a stage loads in low work RAM). The rest is one block per zone, 20 to 107 KB, linked for a fixed place. `dispatch` looks in the program first, then in the block. A zone's data pages (up to 264 KB) come with its block, and both hold what the World Entrance needs too, so only a change of zone loads them. Pages that only loading reads go where the pictures are afterwards. Characters have two places of 240 KB there and get their colours when they are loaded, 18 for each player.
- [ ] E8. The bosses of zones 0 to 4. All scenes run on the Saturn side with memory equal to the host and no unknown drawing command, and no picture is missing. **Open:** the introduction of zone 1's boss is wrong around its window: the original is black there and shows no score, here a garbled background and the score are seen. Passes of 251 and 167 ms where the bosses of zones 1 and 3 begin, late fields in zone 2, boss scenes in Mednafen, and the comparison with the original's picture. Work RAM is nearly full: 10,868 bytes high, 1,488 low. The final boss, zone 7 act 2, is apart (S9).
- [ ] E7. Console test. **Owner**

This covers T1 to T6 and O1 to O8 of TASKS.md in one go. Those rows stay as checks: each is ticked once its part has been seen to work.

## Risks

- **Time.** Measured after E2 and the first two steps of E5, with video transfers, before any drawing, sound or loading:

  | One pass of `duo` | Mean | Worst |
  |---|---:|---:|
  | Mednafen NTSC | 8.2 ms | 10.8 ms |
  | Chevoz NTSC | 9.8 ms | 12.5 ms |

  A frame has 16.7 ms. The earlier estimate of 6 to 7 ms left out the video transfers. This is too much to add drawing and sound on the same processor, so E5 is needed, not optional. The second SH-2 is still free.
- **Unseen code.** A routine that no recording reached is missing at run time. The program counts and reports such calls. More recordings and play find the rest.
- **Building.** The generated C comes from the game, so it cannot be in the repository. How a player builds it is open (D2).
