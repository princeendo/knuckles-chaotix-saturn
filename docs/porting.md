# How the rest of the game code is moved over

Task P2 compares two ways on real recordings: translate the original's 68000 code to C by machine, or write it by hand. The owner picks.

## Result

| | By machine | By hand |
|---|---|---|
| Item box, 2,558 updates in `duo` | Exact | Exact |
| Item box and its small helpers, SH-2 code | 8,416 bytes | 3,464 bytes |
| Item box, time on the SH-2 | About 65 us more per box | Reference |
| Players and camera, time | About 2.6 to 3.0 ms, animation included | 0.36 ms mean, 0.48 ms worst, no animation |
| Work per object | None, once the translator is right | 101 lines for the box. About 11,700 instructions are left for placed objects and bosses, a lower bound |
| Reads like source | No | Yes |

Times are from Mednafen NTSC. The two player figures do not cover the same code, so the ratio is only a rough one.

**Exactness of the machine route.** All 64 KiB of the original's work RAM are compared after each half of a pass, except 512 bytes of stack. In 9,034 passes of three recordings the only differences are the title card at the start of each (20, 20 and 249 passes, driven by other code), 7 passes that look like a busy SH-2, and one byte that `make captures` itself forces (FFE05C, `duo` pass 259).

**Six more stages.** `make tours` plays one shared route of running, jumping, rolling and turning back in act 1 of zones 0 to 5, with characters 4 and 2. In 10,778 passes the object half is exact in all, and the player half in all but 11 of zone 0, which have the same mark of a busy SH-2. Only 35 more routine addresses had to be found for it, and the translator needed no change.

**Time of the machine route, two players, no hand-written part.** Objects and display list 2.7 to 3.1 ms, players, camera and background 3.3 to 3.9 ms. Together about 6 to 7 ms of a 16.7 ms frame on one SH-2, before any drawing. The player half was timed once with a temporary build whose memory was not compared.

**Memory.** The first 1,123 routines found were 922 KB with `-O2`, too much to keep loaded beside everything else. What one recording uses is 263 to 269 KB with both player and object code (`duo`) or objects alone (`encounter`). Code would have to be loaded per stage, like art.

## Recommendation: both

1. Machine-made code is the base for objects, bosses and rules of play. It brings all of them at once, with the original's own quirks.
2. Hand-written code replaces the parts that cost the most: movement (done, exact), the display list and everything that draws or plays sound.
3. Both work on the original's memory layout, so a part can be swapped at any time and compared the same way. `HAND=894788` does this for the item box today.

## Limits

- The recordings cover the opening stage and the first part of act 1 in six zones. No boss, special stage, menu or later act has been compared. Each needs its own recording first (P4).
- Writes to the video and sound chips are ignored so far. Those parts need Saturn code in any case.
- 33 instructions are not translated. Most look like data that was read as code.
- The generated C comes from the game, so it is private like the ROM. A player's own builder would have to make it (D2), and that builder would then need a compiler, or a translator that writes SH-2 code directly.

## Run it

```sh
make captures                       # private recordings
M="uv run --no-project --with capstone python tools/m68c.py local/ju.32x"
$M build/objects.c 891D30 8AAB82 880E18 8F4B5C    # add the addresses that the check reports as missing, then repeat
cc -O2 -Itools -w build/objects.c tools/m68c_check.c -o build/m68c_check
build/m68c_check local/ju.32x build/m-duo/mid.bin build/m-duo/ram.bin 0             # objects
PLAYERS=1 build/m68c_check local/ju.32x build/m-duo/mid.bin build/m-duo/ram.bin 0   # players
```

`tools/objects.py` times it on the SH-2. It also needs a list of the routines and data a recording uses (build/hit), which a private script makes. shortcut: move that script into tools/ if this route is chosen.
