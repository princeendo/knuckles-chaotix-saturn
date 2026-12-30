# Pack format

`tools/pack.py` writes and `saturn/common/pack.c` reads. All words are big-endian.

| Offset | Content |
|---|---|
| 0 | `KCP1`, entry count, sectors in the file, CRC-32 of the rest of this sector |
| 16 | Up to 126 entries: 4-character id, first sector, bytes, CRC-32 |
| 2048 | Entries in order, each padded to a whole sector |

- The writer refuses an entry that does not fit the scene slot after padding.
- The reader checks everything before it writes to a caller's buffer. Failed reads and bad checksums are tried three times.
- `scene_load` uses two static slots. The old scene stays live until the new one is checked, so the linker map shows the peak of a transition.
- Reads return only when complete, so no DMA can still write to a buffer that was handed back. An asynchronous reader would need its own lifetime test.

| Test | Where |
|---|---|
| Every single-bit change in the index, 16 wrong fields under a valid checksum, wrong file sizes | `make test` |
| Alignment, sector rounding, no write past the slot, missing id | `make test` |
| Failed and damaged reads, old scene unchanged after a failed transition | `make test`, and on the SH-2 in `make slice` |
| First read after boot, including CD start and directory lookup | `make slice`: 0.69 s in Chevoz, 1.34 s in Mednafen |

`tools/disc.py` runs the RAM and stack gate on every disc it builds. Real drive errors and seek times are untested.
