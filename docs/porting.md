# How the rest of the game code is moved over

Task P2 compared two ways on real recordings: translate the original's 68000 code to C by machine, or write it by hand. **The owner chose the mix of both below on 2026-12-30.**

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

**Exactness of the machine route.** All 64 KiB of the original's work RAM are compared after each half of a pass, except 512 bytes of stack.

| Recordings | Object half exact | Player half exact |
|---|---:|---:|
| `make tours`: acts 1 to 5 of zones 0 to 4, acts 1 to 4 of zone 5 (training), eight boss scenes | 67,354 of 67,354 | 67,359 of 67,359 |
| `route`, `encounter`, `duo` without the title card | 8,887 of 8,887 | 8,744 of 8,745 |

- `python3 tools/mame.py tour` repeats all 37 recordings in MAME: 67,288 of 67,288 and 67,293 of 67,293 exact. Two boss fights went another way there and needed four more routines.
- Every one of these 74 recordings also stays exact to its end when the code runs on alone from the first pass, with only the pads as input. See docs/engine.md.
- The one other pass holds a byte that `make captures` itself forces (FFE05C, `duo` pass 259).
- The title card at the start of the last three (20, 20 and 249 passes) runs loops of its own and is not compared.
- The interrupt skips its work when the SH-2 is still busy with the last frame. The check takes that one bit from the recording. Everything else is computed.
- Passes after a boss scene ends and the game changes to another mode are left out.

**Time of the machine route, two players, no hand-written part.** Objects and display list 2.7 to 3.1 ms, players, camera and background 3.3 to 3.9 ms. Together about 6 to 7 ms of a 16.7 ms frame on one SH-2, before any drawing. The player half was timed once with a temporary build whose memory was not compared. **Later and better figures, with video transfers, are in docs/engine.md.**

**Memory.** The first 1,717 routines found were 1,244 KB with `-O2`, more than one bank of work RAM. One recording uses 157 to 332 KB of them. All recorded acts and bosses of one zone together use 203 to 373 KB, Amazing Arena the most. So code is loaded per zone, like art. Routines that no recording reached are not in these figures.

## Decision: both

1. Machine-made code is the base for objects, bosses and rules of play. It brings all of them at once, with the original's own quirks.
2. Hand-written code replaces the parts that cost the most: movement (done, exact), the display list and everything that draws or plays sound.
3. Both work on the original's memory layout, so a part can be swapped at any time and compared the same way. `HAND=894788` does this for the item box today.

## Limits

- `make tours` uses one shared route of 30 seconds from the start of each act, from forced entries. The far parts of acts, a boss beaten by play, item boxes in most zones, the special stage, menus and the title card are not covered.
- Writes to the video and sound chips are ignored so far. Those parts need Saturn code in any case.
- 34 instructions are not translated. Most look like data that was read as code.
- The generated C comes from the game, so it is private like the ROM. A player's own builder would have to make it (D2), and that builder would then need a compiler, or a translator that writes SH-2 code directly.

The next steps are in docs/engine.md.

`make tours` also saves the original's video memory. With `FREE=0 VIDEO=.../video.bin` the check compares it after every pass.

## Run it

```sh
make captures                       # private recordings
M="uv run --no-project --with capstone python tools/m68c.py local/ju.32x"
$M build/objects.c 891D2A 8AAB82 880E18 8F4B5C    # add the addresses that the check reports as missing, then repeat
cc -O2 -Itools -w build/objects.c tools/m68c_check.c -o build/m68c_check
build/m68c_check local/ju.32x build/m-duo/mid.bin build/m-duo/ram.bin 0             # objects
PLAYERS=1 build/m68c_check local/ju.32x build/m-duo/mid.bin build/m-duo/ram.bin 0   # players
```

`tools/objects.py` times it on the SH-2. It also needs a list of the routines and data a recording uses (build/hit).

`python3 tools/cover.py OUT recording ... --seeds 300` makes that list. It plays the recordings, then goes on from their start with made-up buttons, and adds each routine that is missing to the translation until none is left. A routine that nobody has reached yet stops the pass it is called in and is counted on the report screen. Few seeds are not enough: in zone 0, 24 seeds for each act found nothing missing, 100 found eight more routines, 300 one more.
