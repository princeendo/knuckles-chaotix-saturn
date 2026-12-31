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
