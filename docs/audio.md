# Audio

## Owners in the 32X game

| Owner | Work |
|---|---|
| 68000 | Writes sound requests to Z80 RAM 1C0A to 1C0C. Once per main-loop pass, 0x8F6EFA copies the Z80 mailbox (1BF7 to 1BFF) to COMM8 to COMM15 |
| Z80 | Sequences music and effects. Writes the YM2612 and PSG, and puts sample commands in the mailbox |
| Slave SH-2 | Mixes four sample voices from ROM and clears each COMM word when it takes it |
| Master SH-2 | None |

- **Command.** One 16-bit word per voice: left and right level in the high byte, sample number in the low byte. Sample table at ROM 0x58000: 22 entries of 16 bytes (address, length, loop, step), 150,742 bytes counting reused data. All are 8-bit, unlooped. Table and samples are the same in both editions.
- **Rate.** The PWM cycle register is 1,047, which gives 22,000 Hz on NTSC and 21,798 Hz on PAL (calculated). The mixer runs on every second interrupt and interpolates, so samples play at half that rate.
- **Delay.** The slave took every command in the frame it was sent: 385 in the JU route, 450 in EU and 1,901 in the attract demos. None was overwritten.
- **Tempo.** The first 32 title commands are identical and span 54 frames in JU and 45 in EU, both 0.90 seconds. The EU driver corrects its tempo, so a Saturn sequencer must run on time and not on frames.
- **Risk.** The relay runs once per game pass, so slow passes delay drums but not FM.

`python3 tools/pwm.py build/m-route/events.csv local/ju.32x` prints the command figures.

## Supplied workflow

No separate audio workflow or music files were found among the supplied inputs, only the two game ZIPs. The rule applied here is to keep the split above and use no substitute music.

- The four sample voices fit four SCSP slots directly.
- FM music needs samples of its instruments. See below.

## Saturn check

`make audio` builds a disc with synthetic tones, records both emulators and measures the recordings. The slave decodes the stream.

| Check | Chevoz NTSC | Mednafen NTSC | Mednafen PAL |
|---|---|---|---|
| Ticks every 60 frames, spread in samples | 44,184 to 44,542 | 44,200 to 44,274 | 52,972 to 53,022 |
| Measured frame rate | 59.811 | 59.827 | 49.921 |
| Loop and four 256 KiB pack loads during play | No gap, no phase jump | No gap, no phase jump | No gap, no phase jump |
| Worst pack load during play | 1.33 s | 1.99 s | 2.02 s |
| Least audio buffered | 13,064 samples | 13,064 | 13,064 |
| Silence when changing sound | 0.24 s | 0.34 s | 0.38 s |
| Worst stream update on the master | 3.6 ms | 3.1 ms | 3.1 ms |

The detector was tested by cutting 10 samples and by silencing 300. It reported both.

The loop target is sample 94,560, inside a compressed block and inside a disc sector, so each loop is a seek to an arbitrary sample. Janus starts a sound only at its first sample. To start elsewhere, make that point the start of a file. The disc contains no CD audio track.

## Music on Saturn

The SCSP plays samples of the game's own instruments, triggered by the game's notes. The owner compared three versions of song 11 on 2026-12-28:

| Version | Verdict |
|---|---|
| A, streamed recording | Not given |
| B, FM imitated with linked SCSP slots | Terrible, very electronic. Removed |
| C, the same notes with sampled instruments | Good. Chosen |

The heard version C kept every note whole and used 499 of 512 KB. The first looped version of all songs sounded good to the owner but less bright than the original. The SCSP draws straight lines between samples, which takes treble away, so the samples are now stored with that much more treble. The owner approved that version. Its PSG noise is 7 dB quieter and its PSG tones 5 dB louder than in C, which measures closer to the original.

`make song` converts all 41 songs and plays them from one disc in Chevoz and Mednafen. Left and right on the pad choose a song. Untouched, the disc moves on five seconds after a song ends or repeats.

**Conversion, on the host.** tools/song.py turns the logged chip writes and drum commands into SCSP register writes. tools/bank.py renders each instrument with the host emulator's YM2612, tries ten-odd attack lengths and pitch groupings with a short loop, plays each back as the SCSP will, and compares it with the real note. It then picks the mix with the least error that fits the budget. The SCSP's own decay follows a looped note's fading, and volume writes correct what is left. The original sequencer is not ported. Changing the tempo or muting a voice in mid-song would need more work.

**Playback.** saturn/common/music.c writes the registers once per vertical blank, on the master SH-2. It keeps time on NTSC and PAL, uses 14 of the 32 slots, and needs neither the slave nor the disc during a song.

| | |
|---|---|
| Sound RAM for music | At most 336 KB. Song 28, an 18-instrument medley, needs 505 KB and leaves no room for effects |
| Song data in work RAM | 2 to 88 KB, song 28 147 KB |
| Worst master SH-2 time per frame | 0.34 ms, or 0.47 ms with three effects over the song |

Every song is compared with its host recording at equal loudness, in 50 ms steps and five bands:

| Chevoz NTSC, 41 songs | |
|---|---|
| Correlation over the song | 0.91 to 0.98 |
| Correlation for 4 seconds after the jump back, 35 songs | 0.92 to 0.99 |
| Mean loudness difference, 60 Hz to 4 kHz | +0.2, +0.3, +0.2 dB |
| 4 to 10 kHz and 10 to 16 kHz | +0.4 and -0.8 dB |

`make song` fails if a correlation is under 0.85 (0.80 after the jump) or a band below 10 kHz is 6 dB off.

**Known differences.** A few notes, under 2% in most songs, change their instrument settings while they sound. They keep the first setting. Drums are stored at twice their rate, not four times as in C. The host recording holds exactly 735 samples per frame and so runs 0.13% fast.

## All songs recorded

The game's request routine at 0x8F6E76 treats numbers 01 to 29 (hexadecimal) as songs and higher ones as effects. `python3 tools/music.py` plays each number alone in an idle stage, from a private ROM copy whose own requests are switched off, for 300 seconds. It finds the loop from the driver's notes and writes build/music/NN.wav, cut after one loop, with the loop point in songs.csv.

- 35 songs loop and 6 end (1f, 20, 23, 26, 28, 29). Together they are 1,934 seconds.
- The tempo is not a whole number of frames, so a repeat can be one frame early or late, 17 ms. The cut is made where both sides agree longest, and the last 20 ms are blended into the loop start.
- For 4 songs, 20 seconds after the jump were compared with the game playing on. See research_log.md.
- Which number belongs to which stage was not listed. Nobody has listened to the loops.

## Sound effects recorded

`python3 tools/music.py effects` records request numbers 2a to ff alone, in the same way, into build/effects. Numbers 2a to 6e sound, except 6a. That is 68 effects.

- 61 end by themselves, together 61 seconds. As 8-bit mono at 22,050 Hz they need about 1,318 KB, so not all fit in sound RAM at once and stages must load their own set.
- 7 still sounded after 12 seconds and need a loop: 32, 37, 4e, 4f, 64, 66, 6e.
- 12 differ between left and right: 2d, 31, 35, 36, 41, 42, 46, 4b, 5c, 5e, 69, 6b.
- On the original chips an effect takes up to 3 FM and 2 PSG channels from the music. None uses the drum samples.
- Which effects each stage uses was not listed.

## Sound effects on Saturn

The effects are played like the songs, as notes with sampled instruments. Stored as recordings, only a few would fit.

- All 68 fit in the 176 KB of sound RAM that a song leaves, with 27 KB of data in work RAM. No stage has to load its own set. Their samples are 8-bit.
- Three effects can sound at once, on slots 14 to 31. Asking for one that is already playing restarts it. A fourth replaces the oldest.
- Unlike on the original, an effect does not silence the song's channels.
- The 7 sustained effects repeat until `effects_stop`.

`python3 tools/bank.py --effects` (run by `make song`) plays each one alone, compares it with its recording, then plays them over song 01. In Chevoz 57 of 68 are within 3 dB of the original's loudness. Six measure worse and are listed in the tool: 2b, 39 and 4a lack a faint low thump, 43 and 64 clip in the original chip and not here, and 6e restarts a slow note in mid-attack. On the `make song` disc, up and down choose an effect, A plays it and B stops it.

## Hardware

Both discs work on the owner's Saturn (owner's report, 2026-12-30). Step 4 below is still open. The owner dropped step 3 on 2026-12-30: streamed music is optional, see TASKS.md. The first kit is `build/hardware-kc1` (KC1). Its README.txt has the steps and expected numbers. Keep it private. The streamed audio disc is not in it, because the stage does not stream.

By hand, with `build/slice-ntsc/slice.cue` and `build/audio-ntsc/audio.cue` (or the pal folders):

1. Cold boot the slice disc with no cartridge. Expect PACK 0, RECOVERED 1, PASSES 676, EXACT 676.
2. Hold different buttons on both pads. PAD 1 and PAD 2 must change separately.
3. Cold boot the audio disc. Expect a 919 Hz tone on the left without clicks, a tick about once a second on the right, a pause of a few seconds in the ticks during loading, then a higher tone and back.
4. Write down the console model, region, disc or drive emulator, WORST and LOAD values, and the ISO hash.
