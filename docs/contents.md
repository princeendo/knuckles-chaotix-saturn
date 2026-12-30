# What the game holds

Read from the Japan/USA ROM by `make contents`, which prints every list and object kind. Part of task P1, the rest is under "Not found yet".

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
- **Other uses.** Zone 5 act 5 is an empty red stage. Zone 6 act 5 shows a file selection picture. Zone 7 act 5 is a plain white screen with two balls.

## Objects

- **96 kinds** besides rings are placed in stages, with 92 different routines. The routine table at 0x891D72 has 201 entries and 173 different routines. Of the 104 kinds that are not placed, 62 are created by a plain store in the code. The rest have no such store or are unused.
- **Most used:** 10C with 2,405 entries, 164 with 1,039, 220 with 404 and 178 with 339. 10C is in every zone but the last, 164 in zones 0 to 6.
- **Shared.** 11 kinds appear in three zones or more. The rest belong to one or two zones, so most of the work is per zone.

## Second object list and bosses

- A second list, headed at FFE02E, has its own dispatcher at 0x8AAB82 with 28 kinds, numbered in steps of 4 in byte 6.
- Kind 58 (0x8ACBF6) has 34 sub-types in byte 24, also in steps of 4. Its code runs from 0x8ACBF6 to about 0x8AF4E4, 10 KB.
- **Bosses, inferred.** Five background routines test for act 5 and flags in the background state, then create kind 58 with sub-type 0C, 10, 14, 18 or 1C (sites 0x8882C2, 0x8886E0, 0x888824, 0x888994, 0x888C7A). Five main zones and five starts fit one boss each. Zone 6 from act 5 on is treated apart at 0x8AAF5A, 0x8AC9A6 and 0x8B195E.
- **Seen running.** `EXTRA="900:ffc21c=6 901:ffc21c=6" sh tools/visit.sh zone 5 2400` forces the two flags. In zones 0, 1, 3 and 4 the picture shrinks to a frame and an introduction scene plays. In zones 1 and 3 a boss room follows. Zones 0 and 4 go back to the stage, perhaps because the players are not at the right place. Zone 2 shows "No clear" and leaves for a room with exit and save, so its rule differs.
- Which sub-type belongs to which zone, and which are parts of a boss, is open.

## Characters

Seven names are at ROM 0x3267A: Knuckles, Mighty, Espio, Charmy, Vector, Bomb and Heavy.

## Game modes

FFDFDE picks one of 16 entries at 0x883270, 8 bytes each. Known so far:

| Mode | Routine | What |
|---:|---:|---|
| 0x20 | 885850 | Special stage |
| 0x38 | 88691A | Attract demo |
| 0x58 | 884C18 | Stage started from the menu, zone 6 |

## Not found yet

- The boss rooms of zones 0, 2 and 4, a fight in each zone, and the final boss.
- What the other 27 kinds of the second list are.
- What each object kind is. Only rings are named.
- The other 13 modes, and the lists for the bonus and special stages.
- Art, palettes and code size per zone and per character.
- Whether all lists can be reached in normal play. The ROM also names a zone "Not used".
