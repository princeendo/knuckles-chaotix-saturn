# What the game holds

Read from the Japan/USA ROM by `make contents`, which prints every list and object kind. This is the result of task P1.

## Stages

A list of objects is chosen by zone, act and time of day (0x884EB8, table at 0x884EEA). There are 8 zones, 7 act slots and 4 times. Several slots share a list.

| Zone | Name in the ROM | Different acts with objects | Kinds besides rings, per act | Entries per list |
|---:|---|---:|---:|---:|
| 0 | Botanic Base | 5 | 12 to 26 | 110 to 181 |
| 1 | Speed Slider | 5 | 15 to 21 | 97 to 148 |
| 2 | Amazing Arena | 5 | 20 to 23 | 144 to 222 |
| 3 | Techno Tower | 5 | 15 to 19 | 94 to 168 |
| 4 | Marina Madness | 5 | 14 to 15 | 141 to 189 |
| 5 | Training | 4 | 5 to 11 | 53 to 174 |
| 6 | Introduction | 5 | 5 to 8 | 20 to 64 |
| 7 | World Entrance | 1 | 2 | 42 |

- The names come from a menu text at ROM 0x7739E, where Bonus Stage and Special Stage follow. `sh tools/visit.sh zone act` starts any stage in the traced emulator. The title cards confirm zones 0, 2, 3 and 4. Zone 1 was seen without its card and fits by order. Zones 5 and 6 both show "Isolated Island" on their cards, zone 7 is the World Entrance. Zone 6 is the stage the Saturn plays today, the Introduction.
- Zones 0 to 4 have a list of their own for each time of day. Zones 5 to 7 use one for all four.
- An entry has 8 bytes: x, y, kind, ring mask, ring layout.
- All lists together hold 15,441 entries, 6,085 of them ring groups. Lists for two times of day repeat most of each other.
- **Five levels per zone.** In zones 0 to 4 acts 1 to 5 have different lists. Act 0 has the same list as act 1. Act 6 has it too, or an empty list in zone 2.
- **Start routines.** A second table at 0x8AA490, also by zone, act and time, gives each stage a routine that runs once (0x8AA45E). Zones 0, 1, 2 and 4 use it, in zones 0 and 4 with another routine at the last time of day. Zones 3 and 5 to 7 have empty ones. What they start is not read yet.
- **Other uses.** Zone 7 act 5 is the backdrop of the SEGA screen, title and credits, act 3 of the bonus stage, act 6 of menus. Zone 5 act 5 is an empty red stage. Zone 6 act 5 shows a file selection picture.

## Special and bonus stages

- **Special stage:** index in FFE01A. 0 to 5 are six courses that ask for 4, 6, 8, 10, 12 and 14 blue spheres. From 6 on the walls are lines only, and 6 to 8 match courses 0 to 2. 9 to 11 were not run. The course data is read by the SH-2 program and not located yet.
- **Bonus stage:** mode 0x50, a fall through a round shaft past scaled blocks. It ends when the rings run out. One layout was seen, and whether there are more is open.
- **Credits:** the byte at FFE27A picks one of two scenes at 0x886366, so there are two endings.

## Objects

- **96 kinds** besides rings are placed in stages, with 92 different routines. The routine table at 0x891D72 has 201 entries and 173 different routines. Of the 104 kinds that are not placed, 62 are created by a plain store in the code. The rest have no such store or are unused.
- **Most used:** 10C with 2,405 entries, 164 with 1,039, 220 with 404 and 178 with 339. 10C is in every zone but the last, 164 in zones 0 to 6.
- **Shared.** 11 kinds appear in three zones or more. The rest belong to one or two zones, so most of the work is per zone.

## Second object list and bosses

- A second list, headed at FFE02E, has its own dispatcher at 0x8AAB82 with 28 kinds, numbered in steps of 4 in byte 6.
- Kind 58 (0x8ACBF6) has 34 sub-types in byte 24, also in steps of 4. Its code runs from 0x8ACBF6 to about 0x8AF4E4, 10 KB.
- **Boss rule.** Object 274 is the goal. In act 5 it sets bit 2 of FFC21C when the leader touches it. In zone 0 the camera must also be in the boss area, and in zones 1 to 4 bit 5 of FFC21D must be set before. Then the zone's background routine creates kind 58 with sub-type 0C, 10, 14, 18 or 1C (sites 0x8882C2, 0x8886E0, 0x888824, 0x888994, 0x888C7A).
- **Seen running.** With the leader held at the goal, and that bit forced in zones 1 to 4, all five main zones play an introduction and then a boss scene. In zone 4 the scene is a ship's side, and no attack was seen in 45 seconds.
- **Final boss:** zone 7 act 2, with its own introduction and a Metal Sonic larger than the screen.
- Which sub-types are parts of a boss is open until each boss is moved over.

## Characters

Seven names are at ROM 0x3267A: Knuckles, Mighty, Espio, Charmy, Vector, Bomb and Heavy.

## Game modes

FFDFDE picks one of 16 entries at 0x883270, 8 bytes each. Known so far:

| Mode | Routine | What |
|---:|---:|---|
| 0x00 | 8833F8 | SEGA screen |
| 0x08 | 883712 | Title |
| 0x10 | 884C08 | Back to mode 0 |
| 0x18 | 884C26 | Stage, zone and act already set |
| 0x20 | 885850 | Special stage, index in FFE01A |
| 0x28 | 885CCE | Ending credits, with Metal Sonic |
| 0x30 | 8F6F6C | Debug stage select, with the zone names |
| 0x38 | 88691A | Attract demo |
| 0x40 | 88697A | Sound test among its four sub-modes in FFDFE0 |
| 0x48 | 8B212A | Player select |
| 0x50 | 8BCC9A | Bonus stage |
| 0x58 | 884C18 | Stage started from the menu, zone 6 |
| 0x60 | 8BE5E2 | Data load, the save slots |
| 0x68 | 8BE5E8 | Training stage choice |
| 0x70 | 8BFC5A | World Entrance |
| 0x78 | 8832F0 | Back to mode 0 |

Modes were identified by starting them with `MODE=... sh tools/trace.sh ju tests/stand.txt` and reading the pictures. 0x30 is judged by the text next to its code.

## How much code

`tools/codesize.py` counts the 68000 instructions that each routine can reach. These are lower bounds: six jump tables and the objects that an object creates are not followed.

| Part | Kinds | Instructions |
|---|---:|---:|
| Used in more than one zone | 20 | 2,124 |
| Botanic Base only | 20 | 2,067 |
| Speed Slider only | 12 | 1,247 |
| Amazing Arena only | 13 | 1,134 |
| Techno Tower only | 15 | 1,685 |
| Marina Madness only | 10 | 1,067 |
| Training only | 5 | 284 |
| World Entrance only | 1 | 33 |
| All placed kinds together | 96 | 9,238 |
| Bosses and their parts, kind 58 | 34 sub-types | 2,459 |

The kinds with the most are 1C8 with 595 instructions, 224 with 397 and 234 with 320.

## Left for later tasks

- Names of all object kinds. Each kind was visited once in its stage, and most show in the picture. Read by eye: spikes (54, 58, 5C, 60), a crane claw (130, 138), balloons (264), a car enemy (E8), a spring (1D4), a door (224), a sign (1C8), items that enlarge the player (A8, 134, 298). Each gets its name when it is moved over.
- **Enlarged player.** Those items can fill the screen with one sprite. That is a worst case for VDP1 and belongs in the budget of P3.
- The sub-modes of mode 0x40, and the course data of the special stage.
- Art and palettes per zone and per character, for P3.
- Whether all lists can be reached in normal play. All runs here were forced entries.
