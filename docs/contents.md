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

- The names come from a menu text at ROM 0x7739E, where Bonus Stage and Special Stage follow. That they are in zone order is an inference. Zone 6 is the stage the Saturn plays today, the Introduction.
- Zones 0 to 4 have a list of their own for each time of day. Zones 5 to 7 use one for all four.
- An entry has 8 bytes: x, y, kind, ring mask, ring layout.
- All lists together hold 15,441 entries, 6,085 of them ring groups. Lists for two times of day repeat most of each other.
- **Five levels per zone.** In zones 0 to 4 acts 1 to 5 have different lists. Act 0 has the same list as act 1. Act 6 has it too, or an empty list in zone 2.
- **Start routines.** A second table at 0x8AA490, also by zone, act and time, gives each stage a routine that runs once (0x8AA45E). Zones 0, 1, 2 and 4 use it, in zones 0 and 4 with another routine at the last time of day. Zones 3 and 5 to 7 have empty ones. What they start is not read yet.

## Objects

- **96 kinds** besides rings are placed in stages, with 92 different routines. The routine table at 0x891D72 has 201 entries and 173 different routines. Of the 104 kinds that are not placed, 62 are created by a plain store in the code. The rest have no such store or are unused.
- **Most used:** 10C with 2,405 entries, 164 with 1,039, 220 with 404 and 178 with 339. 10C is in every zone but the last, 164 in zones 0 to 6.
- **Shared.** 11 kinds appear in three zones or more. The rest belong to one or two zones, so most of the work is per zone.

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

- Where bosses are started. No placed kind is used once in the last act of each zone.
- What each object kind is. Only rings are named.
- The other 13 modes, and the lists for the bonus and special stages.
- Art, palettes and code size per zone and per character.
- Whether all lists can be reached in normal play. The ROM also names a zone "Not used".
