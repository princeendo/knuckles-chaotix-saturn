# Diagnostic memory ledger

Run `make diagnostic`. Values in bytes come from build/saturn/probe.map and sections.txt. tools/ledger.py checks bank ends and stack ordering. The uncached alias consumes physical High RAM once.

| Allocation | Bytes | Evidence |
|---|---:|---|
| High WRAM | 1,048,576 | 0x06000000 through 0x060fffff |
| System reservation | 3,584 | Below 0x06000e00 |
| Slave stack | 4,096 | Top 0x06001e00 |
| Master stack | 8,704 | Top 0x06004000 |
| Text | 53,784 | Starts 0x06004000 |
| Read-only data and unwind | 15,404 | 15,204 + 200 |
| Initialized data | 188 | .data |
| BSS | 55,360 | .bss |
| Uncached data and function | 564 | 528 + 36 |
| High static headroom | 906,892 | First free 0x06022974 |
| Low WRAM static headroom | 1,048,576 | Both low sections empty |
| VDP1 VRAM | 524,288 capacity | Up to 34,440 bytes of sprite art per stage picture, see docs/composition.md |
| VDP2 VRAM | 524,288 capacity | A stage frame uses 100,352: 65,536 cells, 32,768 maps, 2,048 line scroll |
| Color RAM | 4,096 capacity | A stage frame uses 1,024 |
| SCSP RAM | 524,288 capacity | See docs/audio.md, occupancy unmeasured |

Static headroom counts only linked sections and listed reservations. Measure stack high-water marks, SDK heap, DMA buffers, sector padding, pack indexes and simultaneous old/new scene residency before budgeting gameplay. No release fit claim.

## Test discs

Static headroom after `tools/ledger.py`, NTSC and PAL alike.

| Disc | High | Low | Large buffers |
|---|---:|---:|---|
| Movement slice | 807,252 | 524,288 | Two 256 KiB scene slots in Low, 64 KiB checkpoint in High |
| Audio check | 880,728 | 786,432 | One 256 KiB slot in Low. The stream library's own buffers are linked in High |
| Scene check | 934,836 | 524,288 | One 512 KiB slot in Low |
| Playable stage | 760,740 | 720,896 | One 320 KiB loading buffer in Low, unused while playing. 64 KiB level data in High |

The playable stage also uses 188,448 bytes of VDP1 memory (184,352 of sprite art after 4,096 for commands), about 100 KB of VDP2 memory as above, and 455,416 bytes of samples in sound RAM (277,262 song, 178,154 effects). Nothing is loaded during play.
