# Memory and disc budget

Task P3: does the largest stage, with the largest pair of characters and a boss, fit in a stock Saturn? On paper it does, if character art is loaded picture by picture during play. No such stage has been built yet.

KB is 1,024 bytes. **Measured** comes from the ROM, a saved state or a built disc. **Planned** is an allowance.

## Sprite memory (VDP1), the tight one

Art as 8-bit textures, by `tools/budget.py` from a saved state of 115 stage, act and time combinations and the boss scenes. The original copies each stage's art groups to its own memory, so the sets are its own. They depend on the zone. Within a zone only Botanic Base changes with the time of day, by 2 KB.

| Art | KB |
|---|---:|
| Every stage | 136 |
| Largest zone, Speed Slider | 167 |
| Largest boss set, Speed Slider, zone art included | 257 |
| Other zones: Techno Tower 135, Amazing Arena 118, Marina Madness 100, Botanic Base 75 | |
| Largest two characters with their overlays (numbers 4 and 7) | 433 |

Everything at once: 136 + 257 + 433 = **826 KB in 512 KB. It does not fit.** Without a boss it is 736 KB, still too much.

**So the characters stay in work RAM and only the pictures on screen go to VDP1.** The largest character picture is 3,264 bytes.

| Worst stage with a boss | KB | |
|---|---:|---|
| Common, zone and boss art | 393 | Measured |
| Two characters with overlays, two sets of buffers | 16 | Planned |
| Genesis sprites, all 48 KB of tiles at 4 bits | 48 | Upper bound |
| Drawing commands | 8 | Planned |
| **Total of 512** | **465** | 47 spare |

Boss sets count only groups that were unpacked in the saved states. A boss that unpacks more later would add to them.

## Enlarged player

Items A8 and 134 draw the player at up to 18 times size, one sprite of 749 by 859 dots. That is 643,000 dots or 9 screens, of which 89,000 dots of the whole picture are visible. At the measured fill time (168 quads that cover two screens in 11.1 ms) the whole sprite would take about 50 ms, three frames. Cut to its visible part, which is about 18 by 13 source dots, it should take about 8 ms. **The drawing code must crop enlarged sprites.** Both times are estimates, no such sprite has been drawn on Saturn yet. Item 298 was held too, but no large sprite appeared in that run.

## Background memory (VDP2)

The Genesis has 64 KB of video memory in all, and the Saturn uses the same cells and maps. A stage frame needs 100 KB of 512 KB (docs/memory.md). No stage can exceed that by much. The special stage needs column scroll as well, see docs/composition.md.

## Work RAM

| High, 1,024 KB | KB | |
|---|---:|---|
| System, stacks, the playable stage's program and 64 KB of level data | 281 | Measured |
| Machine-made code of one zone, largest | 373 | Measured for all routines that the recordings of a zone use. Unrecorded parts add to it |
| **Spare** | **370** | |

| Low, 1,024 KB | KB | |
|---|---:|---|
| Two characters, unpacked | 433 | Measured. About 260 KB in the original's packed form |
| Loading buffer | 320 | As in the playable stage |
| Song data, largest but one | 88 | Measured |
| Effect data | 27 | Measured |
| **Spare** | **156** | About 330 with packed characters |

All machine-made code found so far is 1,244 KB, so it must load by zone. Level maps and tables that the original reads straight from its cartridge are not counted. The recordings of one zone touch at most 54 pages of 4 KB of them, 216 KB. That fits in high work RAM, or in low work RAM only with packed characters.

## Sound memory

A song needs at most 336 KB and all effects 176 KB, together 512 of 512 KB. Song 28 alone needs 505 KB, so no effects can play with it. Nothing is left for more samples (docs/audio.md).

## Disc

41 songs at no more than 424 KB each are 17 MB. If every stage kept its own copy of 1 MB of data for each of its times of day, all would stay below 150 MB. A CD has about 650 MB. The disc is no limit.

## Uncertain

- Time to copy character pictures to VDP1 in each frame. The most new art in one picture was 17,040 bytes in the frames checked in docs/composition.md.
- The special stage's own memory. Its walls are flat polygons, but its program and course data are not located.
- Menus and endings use packed art groups that no saved state here unpacks. They are not counted.

## Run it

`SCENE=1100 sh tools/visit.sh zone act 1105 name` saves a state for a stage. Collect the scene.state files as build/budget/NAME.state, then run `python3 tools/budget.py local/ju.32x`. Everything it reads is private.
