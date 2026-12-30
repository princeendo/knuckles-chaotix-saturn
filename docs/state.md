# State ownership and decoded fields

Host evidence from the traced PicoDrive core. `tools/trace.patch` adds write, interrupt and VDP DMA hooks to a separate copy of the pinned core. With hooks active, both editions still reproduce the whole-trace hashes in tests/replay.sha256, so the hooks do not change emulation.

```sh
DUMP=1470,2520 sh tools/trace.sh ju tests/route.txt t-route   # owners.csv, events.csv, ram.bin
python3 tools/state.py build/t-route/ram.bin > build/t-route/state.csv
```

`owners.csv` has one row per CPU, PC, 256-byte page and access size. CPU 0 is the 68000, 1 the master SH-2, 2 the slave SH-2, 3 the Z80 through its 68000 bank window and 4 the Z80 bus. PCs for the 68000 and Z80 point just past the writing instruction. `events.csv` logs each 32X control, COMM and bank write, accepted interrupts (value is the level) and VDP DMA (value is target type and address, size is the length in words).

## Who does what during play

| Owner | Work | Evidence, frames 1560 to 2519 |
|---|---|---|
| 68000 | All game logic, Genesis VDP, sprite list building | Only writer of work RAM and VDP ports. Three VDP DMAs per frame |
| Master SH-2 | Draws the 32X layer | Only writer of the framebuffer (0x24020000 on). No SDRAM writes by the slave |
| Slave SH-2 | PWM audio only | Its interrupt code runs from its own cache RAM. About 370 PWM interrupts (level 6) per frame |
| Z80 | FM and DAC driver | Writes only its RAM, YM2612 and the bank register |

- **Frame hand-off.** The 68000 sets the transfer length (A15110) and 68S (A15107), raises the master CMD interrupt (A15103) and pushes a display list through the DREQ FIFO. In VBlank it writes 2 to COMM0 (A15120). The master clears COMM0 when the picture is ready. If COMM0 is still set at VBlank, the 68000 skips the hand-off.
- **Banks.** A15105 is set to 2 at boot and does not change in these runs. The 68000 window at 0x900000 is therefore ROM 0x200000 to 0x2FFFFF, and 0x880000 is ROM 0 to 0x7FFFF. A130F1 toggles only at frames 1082 and 1083, on the data screen.
- **Interrupts.** 68000 level 6 (VBlank), master level 8 (CMD), slave level 6 (PWM), Z80 once per frame.

## Decoded fields, 68000 work RAM

| Address | Field |
|---|---|
| FFDFDE | Game mode. Table index into 0x883270. 0x58 is a stage started from the menu, 0x38 an attract demo |
| FFE004, FFE006 | VBlanks and completed 32X hand-offs. Their difference counts dropped frames |
| FFE008 | Rings |
| FFC13C, FFC14C | Pad 1 and pad 2, held |
| FFE04C, FFE05C | Leader and partner control block. First byte is the pad offset (0, 0x10) or negative for the CPU partner, which follows a delay ring at FFFD00 |
| FFE034, FFE036 | Pointers to the leader and partner objects |
| FFE038, FFE03A | Leader and partner character index |
| FFFCEA | Flags. Bit 0 is partner present, bit 7 is demo input |
| FFDFEC, FFDFEE | Camera X and Y before stage bounds. FFDFE8 and FFDFEA after bounds |

Object fields, offsets from the pointer: X +08, Y +0C, X velocity +18, Y velocity +1C (all signed 16.16 pixels), ground speed +2C (signed 8.8), angle +2A, status +25 (bit 0 on ground, bit 3 facing), state +07, tether angle +2B.

The slot at FFE036 exists in solo play too. It is a hidden object that shadows the leader, so test FFFCEA bit 0 before treating it as a player.

## Sampling point

Sample when the main loop clears FFFFD1 bit 7, just before it waits for VBlank. The end of `retro_run` falls about 38 lines into the next pass, where the camera can be new and an object old. That sampling broke the camera law in half of the partner frames. The loop-boundary sampling removes every X mismatch.

## Checked laws

| Law | Solo JU | Solo EU | Three attract demos with partner |
|---|---|---|---|
| Camera X: midpoint of the players minus 160, 8 pixel dead zone, from the previous pass | 1009/1009 | 989/989 | 5204/5204 |
| Camera Y: same with minus 112 | 1009/1009 | 989/989 | 4395/5204 |
| Free fall adds 0x3C00 to Y velocity, then velocity to position | 150/153 | 150/153 | 682/765 |
| Player separation | n/a | n/a | At most 192.04 pixels |

The Camera Y misses are all in the first 330 frames of each demo, where 0x8910F6 copies the scroll position instead. The free fall misses are frames that also changed position through collision or a tether pull. That is an inference, not a per-frame proof.

## Pad perturbation

| Change | First difference | Effect on the other slot |
|---|---|---|
| Pad 1, solo (tests/control.txt against tests/idle.txt) | FFC13C at 1560, then slot 0 at 1561 | n/a |
| Pad 2, solo (tests/p2.txt against tests/idle.txt) | FFC14C only, no other work RAM word | n/a |
| Pad 2, demo stage, partner set to pad 2 | Slot 1 X at 2537 | Slot 0 at 2617 |
| Leader input, same stage | Slot 0 X at 2543 | Slot 1 at 2640 |

The last two rows use forced state (`POKE="2390:e05c=10"`, and FFFD29 for the leader), because no scripted route reaches a partner yet.

## Second source

`make crosscheck` plays five recordings in MAME 0.289 with its own boot timing and the owner's BIOS files, saves work RAM after each pass, and runs the same host checkers on it (tools/mame.py, tools/mame.lua).

- Solo play: 6,427 passes exact from pads alone, with movement, animation, scrolling, rings, clock, sprites and sound requests.
- Partner play on tests/encounter.txt: 2,537 passes of both players and the tether exact, pass by pass. The longest free run is 1,182 passes.
- Not checked in MAME: the forced demo and swap captures, the special stage, the European edition and the picture.
