# Optional work handoff

The [queue](../TASKS.md#optional-work-queue) is deferred. Selecting the next main port task never selects this queue. The [design](enhancements.md) describes possibilities. No menu, save format, character behavior or unlock has been approved for implementation.

## Resume here

> /goal Continue OPT-1e as private research only. Start with the OPT-1d two-player findings and test the suspected damage-to-turn transition. Read the current ledger, research log and prototype audit. Reproduce the baseline, extend input coverage and report what each trace establishes. Leave the main port untouched.

Start from [the inventory](prototype-audit.md) and the OPT-1c log entry. The old private directory name predates the OPT identifiers. Main X1 is a separate special-stage task. In the workspace with the owner's inputs, run these read-only checks from the repository root.

```sh
make test
git check-ignore local/x1/notes
(cd local/x1 && python3 verify.py && unzip -t Crackers-motion.zip)
```

Compare the private digest with notes before interpreting results. The ZIP and raw prototype matched, despite conflicting dates. scan.py currently picks the first matching file of each kind in the owner's input directory. Check for ambiguity. If private files are absent on another checkout, obtain the owner's materials before proceeding. Never download replacements.

Expected distinct requests versus available lists, in verify.py order, are Sonic body 37/88, Tails combined table via body 26/123, Sonic hand 32/86, Tails hand 11/68 and Tails combined table via tail 20/123. The inventory separates the combined table into 84 body and 39 tail entries. These ratios measure trace coverage only.

### Preserve the baseline

- Keep notes, solo/trace, trace, solo/trace.lua, two.lua and the archive intact. The old notes include overwrite commands. Use a fresh ignored working directory per run, copying the needed scripts there. Avoid the old commit helper.
- run.sh launches muted background MAME and reads trace.lua from the working directory. Choose the appropriate Lua copy before each run. Preserve logs, pad schedules, emulator version, frame numbers and snapshots separately. Both old runs drove only pad one. A menu change is insufficient evidence for pad two.
- audit.py draws diagnostic layouts. motion.py uses the palette, frame tables and ring offsets and rewrites previews. Run it only on a scratch copy with the private Python environment. Read motion/guide.txt for timing assumptions. No private images, scripts with local paths, ROM data or frame lists belong in Git.

### Evidence checklist (first playback pass completed in OPT-1d)

1. Replay the baseline and verify the menu selection on screen. Vary one action at a time. Record independent second-pad movement and whether swapping roles is possible. Try idle, braking, wall contact, airborne tension, bracing, pickup, release, recall, damage and recovery. Separate natural input from forced state inspection.
2. Log character, slot, pad, state transitions, update counter, animation cursor, requested layers and visible result. A persistent transfer pointer does not prove a visible pose. Compare changes frame by frame with screen captures. Label observed, table-only, inferred and unresolved cases. Unseen in a trace does not mean unused.
3. For OPT-1e, verify the paired ring turns against the original update cadence. The palette is shared. The turn previews include hands. Alternate poses isolate the body. Stretch speed is illustrative and the flight study also infers order. Check for independent tail motion before calling identical field body frames static. Search remaining pose groups for direct state references outside the sequence table.
4. When Mighty is documented, fill one row per required action and role with source evidence, frame count, timing, origin, grip, facing, tail overlap, collision expectations and gaps. Count reusable, adjustable, missing and unresolved drawings separately. Estimate art, engine work and testing independently. Record only aggregate findings publicly.

## Choose the smallest useful experiment

Recommend the fixed pair first if both characters are viable. It tests the tether without committing to every character pairing. A Sonic-only trial using Mighty’s movement can proceed independently if approved. Keep Mighty selectable. Do not infer flight physics from artwork. Ask the owner about carrying limits, exhaustion, release, CPU behavior and level skips before choosing rules.

Research, visual budgeting and a text-only Museum outline can proceed independently. Coordinate changes to shared character loading, renderer, save handling and menus. Test optional content in a separate build or configuration. Keep host conversion and emulation off the Saturn. Ship only native SH-2 code and keep the base build independent of optional inputs.

## Comparison checks

- Run `make test` before and after edits. With JANUS_ROOT set and the prerequisites in tools/play.py available, use `uv run --no-project --with numpy python tools/play.py 1200 1` as a smoke check. Record exactly which scene and regions ran. Add a feature-specific replay for any path the smoke check misses.
- Compare disabled and enabled builds with the same inputs. Require Original to retain its replay results, selection, saves and progression. For visuals compare gameplay state and review intended pixel changes. For changed rules define expected outcomes before testing.
- Use Chevoz and Mednafen in NTSC and PAL, then owner hardware validation on stock 2 MiB with two pads. Log peak work RAM by bank, VDP1 textures and commands, VDP2 access, sound RAM, loading stalls, worst frame time and late frames. Include transitions and crowded scenes. Keep an unverified effect disabled.
- Record commands, failures and remaining uncertainty in research_log.md and update TASKS.md. Follow the repository test, staged-file review and push rules. Keep unrelated work out of each commit.
