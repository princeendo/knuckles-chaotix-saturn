# Botanic Base live lighting

From the repo root, with the Janus environment and a current private
`tools/play.py` build, run
`uv run --no-project --with numpy python optional/daylight/build.py --check`.
Use matching generated code, pack and host checker from the same revision.
The script copies sources under `build/daylight`, checks the private pack,
relinks the six zone blocks and omits any replay from the all-region ZIP.
The check uses a separate NTSC replay disc plus live input on the all-region disc.

Extract `build/botanic-live.zip` to a separate folder and load `play.cue`
with its ISO alongside. It boots directly into Botanic Base. Both pads play
as usual. On pad one, tap R to hold Original, then tap again for Sunset,
Night and back to Original. Tap L to restart automatic lighting.

The automatic loop follows display fields during active Botanic Base play.
It holds each stop for two seconds and takes six seconds between stops,
returning through Sunset for a 32-second round trip at nominal 60 or 50 Hz.
It resets outside play. The game clock and stage progression are unchanged.
Plane B alone uses CRAM entries 64–127. Black stays black during fades.
Check palette stepping, scroll seams and responsiveness on stock hardware.

## Foreground and background

Add `--foreground` to the build command for the separate KC TWILIGHT disc.
Extract `build/botanic-both.zip` into its own folder. The original experiment
still builds as KC DAYLIGHT and uses a different staging directory and ZIP.
Controls and timing are identical.

The foreground uses VDP2 color offset A on NBG0 alone. Sunset subtracts
8, 36 and 54 from red, green and blue respectively. Night subtracts 76,
68 and 32. These are 8-bit channel units. Each channel follows the same
phase as the distant palette. Original disables the offset. Check dark
platform edges and foliage on a TV because offsets clip near black.
