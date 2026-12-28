# First feasibility run

**Recommendation** — proceed to state mapping. The development loop works. Gameplay fit and timing remain open.

## Compatibility matrix

| Target | Expected | Observed | Evidence |
|---|---|---|---|
| Synthetic host | Reject invalid files, divergent and truncated traces, overflow | Six tests passed | make test |
| Japan/USA, region 5 | Two identical cold runs | 2,520 frame rows matched, 735 stereo sample frames per call | build/ju-{a,b}/trace.csv |
| Europe, region A | Same events on the same frames | 2,520 rows matched within edition, 882 sample frames per call | build/eu-{a,b}/trace.csv |
| Chevoz NTSC, cart none | Boot, one Start edge, continuing VBlank | Frames 950/1100/1200 showed 107/257/357 ticks and 0/1/1 presses. Marker moved once. Three repeat PNG hashes matched. | make smoke, tests/screens.sha256 |
| Mednafen 1.32.1, cart none | Boot and advance counter | 712 then 715 ticks in separate 24-second runs with sound disabled | make mednafen, build/mednafen-*/run.log and mcs/ |
| Physical Saturn, PAL Saturn, second pad | Pending | Untested | TASKS.md |

## Private inputs and replay

Run make inventory then make replay. Both uncompressed images were 3,145,728 bytes with SEGA 32X headers and product GM MK-84503-00. tools/catalog.py pins the first supplied hashes. They identify these files without independent dump certification. A mask of 0x2fffff aliases 0x100000 to zero. Avoid the uncorrected mdref bus. No explicit physical bank mapping validation yet.

tests/route.txt is the fixed input log. The first column is zero-based frame, the second is a held hexadecimal libretro mask. Start pulses begin at 360, 600, 840, 1080 and 1320. Right begins at 1560, C joins at 1780 and 2090 for 30 frames each, release at 2400. Contact sheets show title at 719, Scenario Quest at 959, new data selection at 1199, stage at 1559 and airborne movement at 1799. This covers initial solo play. Partner selection remains open.

A prior B trial (tests/hold.txt) did not clear the ledge. C was a distinct experiment at the same timestamps. Against the Japan/USA right-only control in build/control/trace.csv the first changed video CRC was frame 1782. Reproduce separately with `PREFIX=control- ROUTE=control.txt sh tools/replay.sh ju`.

The frontend hashes visible RGB565 rows and audio samples every frame. Every 30th frame it parses PicoSEXT chunks for 68000, main RAM, VRAM, Z80, master and slave SH-2, 32X system, SDRAM and framebuffer DRAM. All 84 checkpoints matched within each pair. See tests/replay.sha256 for whole CSV fingerprints. tools/compare.py reports the first mismatching frame, most recent input event and columns. Frame numbers are core calls. Matching CRCs cannot establish every intervening state, CPU ownership, isolated video layers, hardware audio timing or numeric player, partner, velocity, ring, camera and mode fields. Do not infer those from screenshots.

## Diagnostic notes

An early 800-frame pulse preceded readiness. The later test uses active-low Start 0xf7 at frame 1000 and release at 1020. Both timing and mask changed during bring-up. Only the final sequence is a regression baseline. The initial muted Mednafen run stalled during SDL audio initialization and required termination. Sound-off runs checked the linked tick symbol in High WRAM. No sound or pad claim for Mednafen. See [memory](docs/memory.md) for the link ledger and [dependencies](docs/dependencies.md) for version checks.

## Initial commit verification, 2026-12-28

Ran `make test` (6 passed), `shasum -a 256 -c tests/replay.sha256 tests/screens.sha256` (2 stored replay traces and 3 diagnostic screenshots matched), and `python3 tools/ledger.py` (both banks and stack ordering passed). These checks reused the first session's emulator outputs. Reviewed the staged file list and confirmed that the private ROMs, trace CSVs, screenshots and Saturn disc image remain excluded.

## Setup generalization, 2026-12-28

`tools/saturn.sh` no longer assumes a Janus or tool directory. `JANUS_ROOT` is required, and CMake and Ninja come from `PATH`. `SATURN_TOOLS` is gone. On a second Mac, `make test` passed (6 tests) under Python 3.15.3 before and after the change, and `make inventory` matched both pinned editions. Replay, diagnostic, smoke and Mednafen were not rerun there. No Janus package was found on it.

Janus source identified: `cheviman/saturn-fullset`, release v0.1.0. GitHub reports the tag at d3f51c13cfe2ce6c35e57ac0b7e4f862d1e4cb05 and the macOS universal archive digest as b7b660d6653fb291ed34ff8658450a8df6fbadb5a0c16b853660a5573e3dbfe6. Both equal the pins in docs/dependencies.md. The archive has not been downloaded or run on the second Mac.

## Second Mac Saturn checks, 2026-12-28

Followed the README install steps. The Janus archive passed its checksum. Versions were CMake 4.3.2, Ninja 1.13.2 and Mednafen 1.32.1 on an Apple M4 Pro.

- `make diagnostic` built the disc. Ledger reported 906,892 bytes static headroom in High WRAM and 1,048,576 in Low.
- `make smoke` passed. The 950, 1100 and 1200 frame PNGs matched tests/screens.sha256 from the first machine.
- `make mednafen` passed with 683 ticks in 24 seconds, sound off. The first machine recorded 712 and 715. The count depends on host speed.
- `make replay` passed. Both editions matched 2,520 frames and 84 sampled checkpoints across two cold runs, and both traces matched tests/replay.sha256 from the first machine.

Mednafen sound and pads, PAL, a second pad and physical hardware remain untested.
