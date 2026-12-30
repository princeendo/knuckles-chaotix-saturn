# Plan: one playable solo stage

Status: done. Approved by the owner on 2026-12-28 and played on their Saturn on 2026-12-30. Results are below.

## Goal

The owner boots a private disc, takes a pad and plays Knuckles through the game's opening stage, with its own picture, music and sounds. It is the first time the separate test programs run together, so it also shows whether they fit in one frame and in 2 MiB.

Stage: zone 6, act 0, the one tests/route.txt plays. It is 3,072 by 768 pixels. Solo movement in it is already exact for 1,027 passes.

## In and out

| In | Out |
|---|---|
| Running, rolling, jumping, slopes, camera | Enemies, bosses, the partner and the tether |
| Spin charge, and Knuckles' own air moves if the stage lets him use them | Item boxes, springs and other stage objects |
| Rings that can be collected, with score, time and ring count on screen | Losing rings, dying, saving, menus, title card |
| Stage song and the effects for these moves | Special stage |
| Start pauses | Other stages and characters |

The stage starts at the original position. Where the original brings in the partner, it starts again. Pad 2 is read and shown in the test data but moves nothing, as in the original's solo play.

## What was checked for this plan

- Tile art in video memory did not change between frames 1600, 1900 and 2300. Only the map, scroll and sprite tables did. Some palette colors change over time.
- The foreground map can be rebuilt from level data. All 194 different blocks seen in the three frames matched the block table at FF0D08 exactly.
- Knuckles has 113 pictures, 159 KB as 8-bit sprites. A second set of 36 pictures drawn over him takes 14 KB. Sprite memory has 512 KB, so nothing has to be loaded during play.
- Movement takes at most 0.33 ms per frame solo and sound 0.47 ms. A frame has 16.7 ms.

## Approaches

| | How | For and against |
|---|---|---|
| A, proposed | Add live parts to the exact movement code: animation, map scrolling, rings. Take level data and art from the owner's ROM and captures on the host | Each part can be compared with the original. More work before it looks finished |
| B | Play over prepared pictures of the stage, as `make scene` does | Quick to show, but all of it would be thrown away |
| C | Translate the game's whole 68000 program to SH-2 code by machine | Would bring enemies and all stages at once. Large and unproven, and sprites, video and sound still need the work in A |

## Steps

Each step ends with a check that fails on a difference, and is recorded in research_log.md.

1. **Stage pack.** Host tool writes level map, blocks, tiles, palettes, sprites and ring positions to a private pack. *Check:* the rebuilt foreground equals the captured one in every sampled frame of the route.
2. **Scrolling.** Saturn program moves both planes from a camera position, writing new map columns and rows as they come in. Find the rule for the background's line scroll and the color changes. *Check:* pictures at sampled route frames differ by at most the 128 pixels `make scene` allows, without sprites.
3. **Animation.** Port the code that picks animation, frame and collision box, which movement now takes from captures. *Check:* exact on the route and on the solo part of tests/encounter.txt, with only pad input.
4. **Knuckles on screen.** Pads, movement, animation, sprites and camera together at 60 frames per second. **First version to play.**
5. **Missing moves.** Spin charge, Knuckles' air moves, pause. Needs new input recordings. *Check:* exact against them. `unported` stays 0 over the whole stage.
6. **Rings, score display and sound.** *Check:* ring count and collection frame equal the original. The song and effects start on the right frame.
7. **Whole check.** Replays on the SH-2 in Chevoz and Mednafen, NTSC and PAL, worst frame time, memory ledger, then the owner plays it.

## Result, 2026-12-28

All seven steps are done. `make stage` runs everything below.

| Recording | Passes, pads only | Rings | Sounds |
|---|---:|---:|---:|
| tests/route.txt | 1,027 | 11 | 13 |
| tests/encounter.txt, up to the partner | 908 | 21 | 25 |
| tests/moves.txt, spin charge and air moves | 1,500 | 6 | 13 |
| tests/climb.txt, walls and pause | 1,500 | 11 | 15 |
| tests/wall.txt, wall grab | 1,500 | 3 | 10 |

- **Host.** In every pass movement, animation, box, both scroll planes, background strips, colour step, held ring, dust, PAUSE, ring count, clock, ring and sparkle sprites and sound requests equal the original.
- **SH-2.** The same digests in Chevoz NTSC and Mednafen NTSC and PAL, no late frame. Worst work in one frame is 2,706 us in Chevoz and 2,463 us in Mednafen.
- **Pictures.** Of 11 stills without enlarged sprites, 7 are equal and 4 differ in 32 to 52 pixels, all in the last digit of the clock. A picture taken while everything moves is equal to frame 1827 of the original.
- **Sound, Chevoz.** The song matches its recording at 0.985 in the 4.5 seconds before the first effect. Every effect starts within one frame of the original.
- **Random pads.** 1.4 million passes with address and undefined-behaviour checks: no error, nothing unported, never off screen.

## How it works

- **Ring groups** come from the list at 9F7CC4, with layouts at 8921A4. A ring is taken when the leader's box plus 8 pixels reaches it. The two ring sounds alternate.
- **Rings turn** with the frame part of the clock, so they start again in each second.
- **Clock.** It starts when the opening scroll lock ends. Frames become hundredths through a 60-entry table in the SH-2 program, which is in the private pack.
- **RINGS is red** for 32 frames in every 64 while the count is zero.
- **Fly-in.** Positions in the first 32 passes come from the display lists that a capture left in work RAM.
- **Timing.** The original shows rings with the planes, and Knuckles and the score one frame later. VDP1 buffers swap at the end of vertical blank, so each sprite list is started after it.

## Limits

- Enlarged letters and PAUSE have edges up to two pixels off, since the 32X and VDP1 round differently.
- The last digit of the clock is sometimes one frame old or new.
- The clock stops at 9'59, where the original ends the life. The blinking label was only checked in the first five seconds.
- The score stays 0, since nothing in scope gives points.
- Rings beyond the partner's entry and the partner's sounds are left out.
- When the stage starts again, the song goes on.

## Risks

- **Stage objects.** The original may have platforms or springs that the solo route never touched. If one is needed to get through the stage, it moves into scope. Step 1 lists them.
- **PAL** runs 50 frames per second. The original's PAL speed is kept, not corrected.
- **Hardware:** the stage runs well on the owner's Saturn, with no fault seen. No timing was read from that console.
