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
| VDP1 VRAM | 524,288 capacity | Usage unmeasured |
| VDP2 VRAM | 524,288 capacity | Debug text, font and back color, occupancy unmeasured |
| Color RAM | 4,096 capacity | Debug palette, occupancy unmeasured |
| SCSP RAM | 524,288 capacity | No audio test |

Static headroom counts only linked sections and listed reservations. Measure stack high-water marks, SDK heap, DMA buffers, sector padding, pack indexes and simultaneous old/new scene residency before budgeting gameplay. No release fit claim.
