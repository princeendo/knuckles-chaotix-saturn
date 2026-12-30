# Movement slice

`saturn/slice/motion.c` is one game-logic pass of player movement in portable integer C. It covers two pads, the CPU partner, the tether, the camera, walking, rolling, jumping, falling, collision and stage bounds. It contains no game data. `tools/tables.py` extracts the constants into build/.

```sh
make captures   # needs the ROMs, writes build/m-*
make slice      # replays three captures on the SH-2, in Chevoz and Mednafen NTSC and PAL
```

## Tolerance

Zero, on every compared field: camera, tether length and stretch, flags, partner delay ring, and for each player position, velocity, ground speed, tether pull, status, state, angle, animation number and decoded input. `snapshot_digest` lists the 76 bytes.

## Host result

`tools/motion.c` starts each pass from a decoded checkpoint and compares the result with the next one. The free run starts once and then uses only pads and the inputs listed under limits.

| Capture | Passes in scope, all exact | Longest free run | Not in scope |
|---|---:|---:|---|
| Solo route, JU | 1,027 | 1,027 | 20 title card |
| Solo route, EU | 1,038 | 1,038 | Title card only |
| Power-on to partner tutorial, no patch | 2,524 | 1,169 | 20 title card, 3,344 other states |
| Partner stage, CPU partner | 1,246 | 796 | 249 title card |
| Partner stage, pad 2 partner, hold and release | 1,809 | 676 | 249 title card, 41 other states |
| Attract demos | 2,483 | 417 | 1,083 title card, 1,925 other states, 159 other modes |
| Character swap, run by the game's own code after a forced monitor type | 567 | 345 | 129 other states |

A free run stops where a stage object moves a player, since objects are not in the slice.

The power-on route found one error the other captures missed: flag bit 5 of FFFCEA blocks pausing for one pass and is cleared at 0x884DAC before the camera runs. All captures were rechecked after the fix.

## Saturn result, master SH-2

Same digests in all three runs. All 2,048 free-running passes were exact in each.

| Replay | Passes | Chevoz NTSC mean / worst | Mednafen NTSC mean / worst | Mednafen PAL mean / worst |
|---|---:|---:|---:|---:|
| Two pads with tether | 676 | 484 / 608 us | 357 / 477 us | 359 / 448 us |
| After the swap | 345 | 461 / 607 us | 334 / 401 us | 336 / 403 us |
| Solo | 1,027 | 248 / 327 us | 170 / 230 us | 172 / 235 us |

**Slave work.** None for movement. The worst pass is under 4% of an NTSC frame.

## Limits

- Animation number and frame, collision box, item flags and tether corner points come from the capture in this replay. The stage computes the animation and the box itself, for one player without items.
- The spin charge, glide and wall climb were added for docs/stage.md and are exact in its recordings. They were not in the table above.
- Holding the partner, recall, special abilities, conveyors, wrapping levels and springs are outside. Pausing is in saturn/stage/stage.c. `world.unported` counts every pass that needs them.
- 41 of 582 lines have never run against a capture: standing still on a steep slope, power and shrink items, one surface type, stopping a roll, grabbing in the air, the CPU partner chasing, part of the bent tether, and the fixed camera.
- Emulator timing is not hardware timing.
