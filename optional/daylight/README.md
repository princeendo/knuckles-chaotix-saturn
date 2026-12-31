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

## Characters and enemies

Use `--actors` for KC AFTERGLOW. It includes the foreground treatment,
stages under `build/daylight-actors` and writes `build/botanic-actors.zip`.
The previous two builds and their controls are unchanged.

Player sprites, common enemies, Botanic enemies and boss parts select a
second sprite palette at CRAM 512–767. It subtracts half the foreground
offset, rounded to RGB555 steps. Dark channels stop at zero. The original
sprite palette at 256–511 stays available to the HUD, including lower
icons, and to other sprite groups. Both palettes follow in-game changes.
Original selects the untouched bank. Check enemy visibility, hits and
palette flashes on hardware, especially near dark foliage.

For the first enemy regression check, capture a no-cart NTSC Chevoz dump
at field 2812. Connect pad one at 2130, tap R for eight fields each at
2150, 2170 and 2190, then use the first two events from `play.live`
at 2600 and 2800. Run
`python3 optional/daylight/check_actors.py build/play/media/PLAY.PAK DUMP/vdp1-vram.bin`.
The checker compares the active command list with private textures from
the matching pack. It requires the enemy and score display together.

## All three versions on one disc

Build with `uv run --no-project --with numpy python optional/daylight/build.py --compare --check`.
Extract `build/botanic-compare.zip` into its own folder and load `play.cue`.
KC LIGHTING starts with all three layers enabled and the clock running.

| Pad one | Lighting |
| --- | --- |
| X | Background only (Daylight) |
| Y | Background and foreground (Twilight) |
| Z | Both, plus subtle player and enemy tint (Afterglow) |

These buttons select the version directly. The choice persists across
loads. Switching leaves the current clock or fixed preset alone.
Tap R three times from automatic mode to hold Night, then compare X,
Y and Z. L restarts the automatic loop with the selected layers.
At Original all three versions intentionally look alike.

With all three private standalone builds available, run
`python3 optional/daylight/check_compare.py` in the same environment.
It compares field 2812 in Chevoz NTSC with two pads after switching
during movement. Each Night capture should match its standalone disc.
