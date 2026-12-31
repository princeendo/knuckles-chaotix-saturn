# Original, Saturn and Extras study

Open [mode-study.html](mode-study.html) locally in a browser. It works offline with no ROM, emulator, build or server. The single file combines the three design trials. It has no link to runtime code, controller drivers or save storage.

## Menu sketch • OPT-9a

The menu uses a 320 × 224 frame, a shared island skyline and three times of day. Numbers, a sideways shift and yellow highlighting identify the selected row. Directional keys wrap. Enter previews a mode and Escape returns to the same row. Reset restores Original. All artwork is drawn from simple shapes. Browser fonts and the illustrated foreground are placeholders.

| Mode | In the sketch | Proposed console destination |
|---|---|---|
| Original | Standard-game description | Original title and game flow, independent of optional files |
| Saturn | Sky comparison | Enhancement settings, partner options and separate progress |
| Extras | Museum reader | Museum and any approved challenges |

After G2/G7, test both controllers, overscan, reset during navigation, absent packs and full or corrupt saves. Keep Original accessible when every enhancement is absent. No console menu or new save policy is approved by the sketch.

## Sunset feasibility • OPT-2a

Choose Saturn, drag the time slider, then toggle the flat backdrop at the same phase. Only the backdrop switches between modes. Scenery tint follows the slider. The sun, clouds, hills, ocean and palms are separate illustrative shapes. No game clock or stage logic runs here.

The study interpolates three sets of RGB endpoints, rounds channels to five bits, and packs one 16-bit word per line. The horizon stops the gradient at line 133. Across 101 phases, the table had 8–44 distinct colors. Banding is most visible near night. Compare on a console before adding texture or dithering. The [VDP2 manual](https://www.infochunk.com/saturn/segahtml_en/hard/vdp2/hon/p01_30.htm) describes when the back screen is visible. The [register reference](https://www.infochunk.com/saturn/segahtml_en/hard/vdp2/hon/p15_30.htm) identifies BKCLMD.

| Storage or transfer | Cost at 224 lines |
|---|---:|
| Existing solid backdrop | 2 bytes |
| One line table | 448 bytes, 446 more if replacing the word |
| Two line tables for swapping | 896 bytes |
| One upload every frame at nominal 60 or 50 Hz | 26,880 or 22,400 bytes/s |

These figures exclude the artwork, palette changes, code, staging buffers and bus contention. A full table could be generated once per phase change. The browser measures no SH-2 time.

**First decision for the port:** Capture a visibility mask in Botanic Base after S2/S4. In [picture.c](../saturn/engine/picture.c), empty pixels expose the original backdrop. A line color affects every exposed pixel on that line, including holes inside scenery. Opaque sky tiles will hide it entirely. Use isolated sky palette entries instead if the mask includes unintended gaps or the sky is opaque.

Do not extend the existing word forward at the end of bank B1. Check the line scroll tables, the opening window in [layer.c](../saturn/engine/layer.c) and the diagnostic result area in [main.c](../saturn/engine/main.c) against each build. Locate aligned free space before testing line mode. Preserve the original solid-color writes outside the trial. Record peak RAM, transfer time and late frames for identical routes with two players and transitions. Reject changes to game state, HUD readability, grip visibility or Original pixels. Follow [comparison checks](optional-work.md#comparison-checks).

## Museum editorial notes • OPT-14

The six pages are text-only. No prototype imagery ships with the reader. The missing-exhibits switch simulates unavailable pages two and four. Their positions stay navigable. The remaining pages work without them.

| Page | Evidence and editorial boundary |
|---|---|
| Two dates, one prototype | [Local inventory](prototype-audit.md). The supplied copies match. The title and header give different date clues. Keep the build date open. |
| The tether experiment | [Two-pad replay](prototype-audit.md#opt-1d-two-player-playback). [Ken Horowitz, Sega-16, June 24, 2005](https://www.sega-16.com/2005/06/sega-scan-sonic-crackers-the-lost-sonic-game/) describes the prototype as a precursor to Chaotix. The replay establishes the shared mechanic independently. Avoid attributing design intent or a cancellation story to Sega. |
| A new team on 32X | [Sega's Japanese game entry](https://sonic.sega.jp/SonicChannel/gametitle/Chaotix.html) documents the Japanese release, platform, characters and player count. |
| The mystery turn | [Spike recovery trials](prototype-audit.md#opt-1e-ring-turns-after-spike-damage). The 256 frames describe two measured runs using pause movement. |
| One stage on Saturn | [Console report](../README.md) and [engine milestones](engine.md). Keep host transitions separate from the console result. Refresh before release. |
| Painting the sky | This study and the VDP2 references above. Present the sunset as a proposed port feature. |

For a later build, consider a paired exhibit showing the charge in both roles and an annotated recovery timeline. Use only approved material. Confirm the reader fits the target font and TV margins and handles a completely absent exhibit pack.

## Standalone SH-2 disc

Set JANUS_ROOT as in the README and run `python3 tools/showcase.py` from the repository root. Load build/showcase-any/showcase.cue with its adjacent showcase.iso. The program has its own project, hand-drawn glyphs and tile canvas. No commercial files, save writes, sound or game boot paths are present.

- Either pad can navigate. A or Start opens a screen. B returns to the highlighted entry.
- Original is an entry preview. Saturn cycles five sky palettes with the D-pad. A switches between the gradient and a solid sky. Extras browses six short exhibits.
- This version uses a 35,840-byte foreground buffer and a separate 448-byte RGB1555 table. A screen change redraws the tiles. This is a standalone menu budget, not a per-frame gameplay benchmark.

Run `python3 tools/showcase.py --test` for Chevoz captures (menu, sky, flat, museum and back) and Mednafen no-cart boot checks. Inspect the captures in build/showcase-any. The latter checks read a live main-loop counter and menu state from regional autosaves. They do not test controller input. Physical testing and integration into G2/G7 remain open.

## Private Botanic Base comparison

The optional build adds a shortcut to the existing menu. Open comparison.cue with comparison.iso beside it. Press C at the menu for Original. Right or A advances to Sunset, then Night, then Original. Left reverses the order. B returns to the menu. Both pads work. No overlay obscures the stills.

With JANUS_ROOT set and the three private [Act 1 trial](zone-study.md) captures available, run `python3 tools/comparison.py --test`. It reads the stock, dusk and night Chevoz PNGs named botanic-1-{stock,dusk,night}.png in local/studies. It writes build/botanic-comparison.zip. Keep the package, generated header and screenshots private. The ordinary `tools/showcase.py` build has no dependency on those inputs.

The three 320 by 224 renders share 72 distinct color triples. The builder assigns one index to each triple, reserves zero and packs one 71,680-byte tiled picture. NBG1 reads the tiles from A1. Changing views writes 72 palette words during vertical blank. There is no disc access between views. This is a static comparison, separate from the live lighting trial.

### Timed lighting

In the private comparison, press C at the menu to open Botanic Base. Release it and press C again to play from Original. The background fades to Sunset over six seconds, holds for two, then fades to Night over six seconds and stays there. C pauses or resumes mid-transition. C after completion replays from Original. Left, Right or A returns to manual selection. B exits.

Timing follows display fields at the console's nominal 50 or 60 Hz. The SH-2 interpolates each five-bit channel independently and writes the palette in vertical blank. Entries shared by all three views remain constant. No new pictures are loaded. Five-bit rounding can produce visible steps. This tests lighting on a fixed frame, not live gameplay.

After building the private disc, run `python3 tools/check_fade.py` to check both midpoints, the Sunset hold, Night, pause, resume, a manual override and VDP2 read warnings in Chevoz NTSC.
