# Optional lighting and layer trials

**Try a separate background palette first in Botanic Base.** A back-screen gradient was invisible in all five tested stills. The independent menu disc can use that gradient because its foreground deliberately leaves the sky open.

## Botanic Base

The act 1 stock scene rendered through the standalone Saturn scene program in Chevoz matched the captured 32X frame in all 71,680 pixels at five bits per channel. The same scene with a dusk or night palette changed 24,211 pixels each. VDP1 reported 1,017 microseconds for each of the three draws. This measures a single static draw, not a live transition or total frame cost.

The experiment duplicated 64 palette entries into slots 64–127 of the scene converter's color RAM image (128 bytes). Only the second plane's pattern names select the duplicate banks. No actor, foreground or HUD art was replaced. For each 5-bit color, compute brightness as floor((3R + 6G + B) / 10). Interpolate from (5,2,10) to (31,19,8) at dusk or (1,2,6) to (14,14,30) at night, dividing brightness by 27 and clamping channels to 31. These are study colors. The Act 1 flower highlights remain bright because the foreground retains its own palette.

The next live trial needs S2/S4. Check palette ownership in that build, animated tile changes, palette cycling, fades, transitions and player contrast. Compare the same inputs across both regions and measure the busiest two-player frames before deciding whether to keep it.

## Six environments

Each row uses one act 1 capture. The last row is Training, whose title card says Isolated Island. Introduction shares the title but was not sampled. The two counts are exposed back-screen pixels out of 71,680 and distinct horizontal offsets on plane B in the visible lines. Multiple offsets show existing variation, not spare capacity.

| Environment | Exposed | Offsets | Next experiment |
|---|---:|---:|---|
| Botanic Base | 0 | 5 | Keep sky effects on the distant palette. Inspect foliage contrast at each time of day. |
| Speed Slider | 385 | 8 | Animate selected sign colors. Check for shared foreground entries before altering them. |
| Amazing Arena | 212 | 1 | Try a lighting transition around machinery. The backdrop affected only five rows. |
| Techno Tower | 0 | 9 | Preserve existing scroll bands and darken the industrial distance first. |
| Marina Madness | 0 | 1 | The shown 32X buffer had no zero pixels. Identify its ocean region before trying water distortion. A plane B scroll alone may miss it. |
| Isolated Island | 12,942 | 18 | Inspect the exposed area by line before trying a gradient. In this scene it includes water, not just sky. |

### Method and limits

Use the existing private act captures from [tours.py](../tools/tours.py). These are forced stage entries. Convert each saved state with [scene.py](../tools/scene.py), pack it into a separate build directory and run [saturn/scene](../saturn/scene/main.c) on Chevoz NTSC, no cartridge, through frame 1200. Compare two renders of the same scene with only the solid back color changed to magenta. Count changed RGB pixels, not pixels matching a guessed sky color. The five Botanic Base captures each had zero changes.

The standalone converter's initial backdrop comes from the Genesis palette. Using the 32X palette's first color, as the engine does, reduced source mismatches in Speed Slider from 469 to 84, Amazing Arena from 212 to zero and Training from 12,990 to 51. Botanic Base acts 1–5 had 0, 100, 105, 0 and 2,648 baseline mismatches. Techno Tower and Marina Madness had zero. The paired tests isolate the backdrop in the rendered scene, but the remaining baseline differences limit extrapolation, particularly in act 5.

Private scripts, RGB comparisons and logs are in local/studies. From the repository root with the same private inputs and Janus, source local/studies/env. Run zones.py and results.py with the private Pillow environment for layer analysis and pixel counts. The native trial scripts palette.py, visibility.py and correct.py run between those steps with Python 3. The comparison slider in compare.html uses the three act 1 Chevoz outputs directly. No game material belongs in the public repository.
