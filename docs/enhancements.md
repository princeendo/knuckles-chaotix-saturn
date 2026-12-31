# Original / Saturn / Extras

Only Original is in scope for the current port. The three menu entries describe a possible later release. The port can ship on its own without the menu, extra assets or unlock data.

## Original

Play the 32X game with its seven characters, Combi Catcher, progression and one- or two-player controls. Keep this mode as the reference for replay and hardware checks. Unlocks elsewhere must leave it unchanged.

## Saturn

Keep the original roster and offer enhanced presentation and optional direct partner selection. Sonic and Tails are candidates for unlockable characters. One possibility is for Sonic to use Mighty's movement and wall kick. Tails' flight would need a separate decision about carrying a partner, tether tension and level shortcuts. Neither moveset nor unlock conditions are settled.

## Extras

- **Time Attack** saves best times by stage and character pair. Ghost replays are optional.
- **Boss Rush** chains boss encounters under a single timer.
- **Museum** covers development history and the Saturn port.
- **Project Crackers** pairs Sonic and Tails for a dedicated tether challenge inspired by the prototype. This could give the pair a home even if they never join the Saturn roster.

Keep future enhancements optional. Retain stock 2 MiB support, native SH-2 execution and two-player controls. Review changes to gameplay, fidelity or hardware requirements with the owner before implementation.

## OPT-1 animation audit

Use only owner-supplied material. Keep inputs and derived files in `local/` or `build/`. Record the revision, fingerprint and commands privately. Publish only findings and limitations.

1. List the actions needed for each role using C1 evidence. Compare Sonic with Mighty. For Tails, separate shared partner actions from proposed flight and exhaustion states.
2. Check movement, wall contact, tether strain, holding, throwing, hanging, damage and recovery in both leader and partner roles. List portraits, overworld, special stages and endings separately so a playable pair and a full roster addition can be estimated independently.
3. For each action record whether the prototype shows it in play, contains unused art, lacks it or leaves it unknown. Check frame order, timing, origins and hand positions separately. A sheet alone cannot establish playback timing.
4. Report coverage by character and role, listing gaps and unknowns. Estimate artwork, animation integration and gameplay work separately. State what remains untested on Saturn.

See the [prototype audit](prototype-audit.md) for measured coverage and the remaining C1 comparison.

## Saturn visual proposals

Start with a sunset in one scene. Interpolate the existing time-of-day palettes, darken distant scenery, then illuminate windows or add a few fireflies. Preview transitions without advancing the gameplay clock or changing stage selection. Preserve contrast around both players, rings and the tether.

| Trial order | Effect | Saturn implementation to evaluate |
|---|---|---|
| 1 | Gradient skies, dawn and dusk | VDP2 back-screen color per line where sky is transparent, palette interpolation elsewhere |
| 2 | Deeper parallax, cloud motion and water ripples | Reuse line scrolling where possible. Try repeating cloud tiles and horizontal offsets confined to water rows |
| 3 | Underwater tint, haze, translucent foregrounds and lightning | VDP2 windows, color offsets and color calculation. Check layer priorities and keep the HUD clear |
| 4 | Shadows, glowing rings and tether, speed trails | Palette cycling first, then small VDP1 shadows and a capped number of repeated player draws |
| 5 | Rain, snow, debris and pollen | Compare a repeating tiled overlay with a small particle pool. Avoid conflicts with the crumbling platform layer |
| 6 | Rotating scenery, perspective and enhanced special stages | Evaluate VDP2 rotation backgrounds and VDP1 polygons separately after the original special-stage test |

### Zone sketches

| Zone | First scene to try | Further detail |
|---|---|---|
| Botanic Base | Sunset through layered foliage | Pollen, shafts of sunlight, animated waterfalls and evening fireflies |
| Speed Slider | Carnival lights switching on at dusk | Neon signs, distant moving rides and brief speed trails |
| Amazing Arena | Machinery lighting up as the room activates | Animated displays and localized changes in light |
| Marina Madness | Ocean shimmer and rippling reflections | Distant ships and haze along the horizon |
| Techno Tower | Industrial layers moving at different speeds | Steam, sparks and city lights behind the machinery |
| Isolated Island | A sunset reflected across moving waves | Slow cloud drift above the ocean |

### Stock system checks

At 224 lines, a 16-bit gradient takes 448 bytes and one 32-bit horizontal scroll table takes 896 bytes. A 256-entry 16-bit palette takes 512 bytes. Uncompressed 4-bit tiles covering 128 × 128 or 256 × 256 pixels take 8 or 32 KiB before maps, alignment and buffering. These are storage examples only.

The [sprite budget](budget.md) already estimates 465 KB in the worst case. The [diagnostic](memory.md) predates the current engine. Measure both work RAM banks, VDP1 commands and textures, VDP2 bank access, color RAM and transfer time in the actual scene before allocating space. Compare identical two-player replays with effects off and on, including enlarged characters, busy scenes and transitions. Record worst frame time and late frames in NTSC and PAL, then verify on a stock console. Drop or simplify effects that obscure play or cost frames.
