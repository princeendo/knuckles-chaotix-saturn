# Dependency order

1. [x] Establish private edition fingerprints, reproducible host route, linked SH-2 diagnostic and two no-cart emulator checks.
2. [x] Cross-check the decoded state with a second 32X source. MAME agrees on all five recordings, solo and partner play, see docs/state.md. Its BIOS files came from the owner.
3. [x] Capture partner play and the special stage, separate the layers, benchmark composition and measure PAL and NTSC apart. See docs/composition.md. Partner play is also reached from power-on. The special stage was entered by a private patch.
4. [x] Master-SH-2 movement slice, exact against decoded checkpoints, profiled. No slave work needed. See docs/motion.md for states outside the slice.
5. [x] Host pack writer and bounds-checked C reader, with corruption, transition and cold read tests and the two-bank gate. See docs/pack.md.
6. [x] Verify cold boot, two pads, pacing and sound on a physical Saturn. On 2026-12-30 the owner ran the kit KC1: both discs work, both pads respond, the stage runs and sounds right. The owner dropped the streamed audio disc. The numbers and console details moved to H1.
7. [x] Choose the music source. On 2026-12-28 the owner rejected FM imitation on the SCSP, then heard version C and chose it: the SCSP plays samples of the game's own instruments. See docs/audio.md.
8. [x] Measure VDP2 bandwidth and VDP1 texture memory on real stage frames. `make scene` draws five captured frames, see docs/composition.md. The special stage was not drawn, and an unpatched route to it is optional.
9. [x] Record every song privately without effects and find its loop point (`make music`). See docs/audio.md.
10. [x] Build sampled playback for all songs, with looped samples so that they fit sound RAM beside the effects. All 41 pass in Chevoz and Mednafen, and the owner approved the sound. See docs/audio.md.
11. [x] Play the recorded sound effects on the SCSP, in the sound RAM that task 10 leaves. Passes in Chevoz, and in Mednafen NTSC and PAL. See docs/audio.md.
12. [x] One playable solo stage without enemies, chosen by the owner on 2026-12-28. Built, with rings, score display, song and effects, and exact in five recordings in both emulators, see docs/stage.md. The owner played it on their Saturn on 2026-12-30: "Everything seems to be fine."
