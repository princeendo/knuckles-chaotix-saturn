# OPT-1. Sonic Crackers animation evidence

**Decision:** Investigate a fixed pair before a full roster addition. The prototype supplies movement art and separate tether components. It does not establish how many new drawings a Chaotix conversion needs. Mighty is still pending in C1. No port work depends on this audit.

## What was measured

The two owner-supplied files contain one identical 1 MiB image. The header says July 1994 and the title screen displays 19940401. Neither establishes two revisions. Private notes retain the digest, scripts, traces and inspection images.

On the host, followed frame indexes to sprite layout and transfer lists, checked tile placement with grayscale contact sheets and sampled graphics request pointers in MAME (megadrij, muted). Two 1,500-frame runs used Start at 500 and 670, Right after 640 and C for the first 20 frames of each 90-frame cycle after 700. The second also tapped Down at 460 to change the menu selection. Only pad one was driven. A single Start left the camera at the stage introduction.

| Component | Index entries | Distinct transfer lists | Lists requested across both runs, frames 671–1500 |
|---|---:|---:|---:|
| Sonic body | 91 | 88 | 37 |
| Sonic hand/ring | 86 | 86 | 32 |
| Tails body | 84 | 84 | 26 |
| Tails separate tail poses | 39 | 39 | 20 |
| Tails hand/ring | 68 | 68 | 11 |

The Tails split is a visual classification of one 123-entry table, corroborated by separate body and tail requests. Requests can persist for several frames. These counts measure neither unique drawings nor completed actions. An unobserved entry may still be used elsewhere.

## Action coverage

“Candidate” means a plausible pose in the ROM without a verified action sequence. The runs show Sonic in the first slot and Tails in the second. Every reversed-role action remains unverified.

| Action | Sonic as leader | Tails as partner | Remaining comparison |
|---|---|---|---|
| Movement, slopes, airborne roll | Observed | Observed | Match facing, ground contact and speed changes |
| Tether under tension | Observed with separate hand art | Observed with separate hand and tail art | Check reach and attachment through turns |
| Brace or hold partner | Candidate | Candidate | Distinguish holding the ring from holding a character |
| Throw partner | Unverified | Unverified | Verify pickup, release and follow-through |
| Hang or be carried | Candidate | Candidate | Check suspended pose and recovery in both slots |
| Wall contact | Candidate | Unknown | Compare Mighty’s grab, kick and departure separately |
| Damage and recovery | Candidate hit pose, recovery unknown | Candidate hit pose, recovery unknown | Trace knockback and return to control |
| Flight and exhaustion | Outside proposed Mighty role | Horizontal body and rotating tail candidates, exhaustion unknown | Flight rules and partner load remain undecided |

The solo trace shows six successive Sonic running requests lasting 15, 9, 8, 7, 6 and 6 video frames during acceleration. A fixed delay inferred from artwork would lose this variation. Body layouts give local piece offsets, not the world-space hand pivot. Hand requests changed alongside running poses, but the exact grip point, mirroring and release timing have not been checked against Chaotix.

| Outside ordinary play | Evidence for either character |
|---|---|
| Selection portraits | Unknown |
| Overworld | Separate small Tails poses are candidates. Neither character verified in field play |
| Special stages | Unknown for both |
| Endings | Unknown for both |

## Effort and next check

- **Drawing work:** Low expected for a movement demonstration. Budget separate reviews for holding, throwing, hanging, wall contact and damage before estimating new frames. A full roster also needs the four presentation checks above.
- **Animation integration:** Moderate for Sonic, higher for Tails. Test body origins, ring grip and independent tail layering at slow and fast speeds, then swap roles.
- **Gameplay:** Reusing Mighty’s rules is the smaller experiment. Flight with a tethered partner is a separate, higher-effort design decision. No Saturn timing, memory fit or two-pad behavior was tested.

After C1, compare each required state in both slots against the observed sequences and candidate poses. Count reusable, adjustable, missing and unresolved frames separately. Do not count an untested action as missing.

## OPT-1d. Two-player playback

The preceding inventory describes the original two pad-one runs. This follow-up used ordinary controller input in muted MAME 0.289 (megadrij), with no state writes. Both old traces reproduced byte for byte. The new runs distinguish a requested graphic from a pose visible on the following screen. Private route names below refer to local/x1/opt1d. Frame numbers count emulator callbacks from boot.

### What can be triggered

| Action | Result | Evidence |
|---|---|---|
| Independent control | Select 2P START. Pad one moves Sonic, pad two moves Tails. C on either pad alone makes just that character jump. The same pad-two input in the one-player control did not move Tails. | mirror and control at 796, one, plus separate walking and braking runs |
| Stretched rolls | From rest hold Down, press A, let go of A while retaining Down, then release Down to launch. Works independently and simultaneously. Both complete stretch sequences occurred during charging. | 1focus, 2focus and both. Down from 761, A from 820 through 869, release Down at 910. Both visible at 840 |
| Tails picks up Sonic | Approach Sonic from the left with pad two, hold B when close and release to throw. Sonic curls up over Tails and travels ahead. | 2lift, Right 761–793, B 790–849. See 840 and 867 |
| Sonic picks up Tails | Walk Tails toward Sonic, hold B on pad one, move right and release. Tails curls up and launches ahead. The held sprites overlap more in this direction. | reverse, pad two Right 761–789, pad one B 796–869 and Right 821–874. See 840 and 891 |
| Alternate poses | Sonic pose A appeared briefly on the curved wall. Tails pose B appeared at a platform edge. All three B drawings were requested across visits. Only the first drawing of Sonic A and Tails A was requested. No complete sustained loop established. | edge 1228–1231, sel3000 2147–2158 and 2752–2754. Tails A is request evidence only |
| Idle, braking and tension | Waiting, reversing direction and pulling apart changed movement or animation as expected. The partner can be pulled without pressing a button on that pad. | idle, 1brake, 2brake, dual |

The charge requests advanced one table step per sampled frame during steady charging. The earlier 100 ms preview delay was illustrative. The carrier used idle or running body art during the two recorded pickups. Neither throw used the separate ring-turn sequence.

### Still unresolved

No ring turn, distinct Tails flight or exhaustion, sustained Sonic pose B, dedicated wall kick, deliberate recall or verified overhead roll was demonstrated. The field test used brief button taps. The damage path is a lead for the turns. Code inspection suggests a hurt state followed by a landing check and depleted counter can select the turn. No confirmed damaging contact and recovery was captured. Target that transition next, recording both counters and visible layers. Do not classify any of these actions as unreachable.

Both characters carried and were carried. No reversal of pad assignments was established. Stage selection probes are separate from the 2P START evidence. The optional Saturn implementation and hardware remain untested.

### Recheck

From the private opt1d directory read notes, then run `route=both bash repeat.sh` to replay into a fresh scratch folder. The same comparison passed for mirror, control, 2lift, reverse, edge and sel3000. Each route keeps its Lua schedule and probe. The probes log positions, animation state, cursor, layer requests and pad words. Inspect neighboring screenshots around a transition. The private playback.zip contains eleven selected original screenshots.

## OPT-1e. Ring turns after spike damage

**Confirmed for both players.** The turns previously marked unresolved in OPT-1d are damage recovery animations. Neither character needed to hold or throw the partner. The prototype can enter recovery while still against ceiling spikes. The landing test in the code does not require a visible return to the floor.

### Evidence and limits

In the two-player opening stage, pause allows directional movement. Move both characters up and right to the platform below the three ceiling spikes, resume, then jump into them with one pad. The successful runs used controller inputs only. This demonstrates reachability using the prototype's pause feature. Traversal from the start without pause was not tested successfully.

| Private run | Hurt animation, inclusive callbacks | Turn, inclusive callbacks | Result |
|---|---|---|---|
| s155 and gs155 | 1436–1485 | 1486–1741 | Sonic turns while Tails stays below |
| t165 and gt165 | 1437–1494 | 1495–1750 | Tails turns while Sonic stays below |
| s165 | 1436–1450 | None | Shorter contact left Sonic's counter at 2 |
| c160 | None | None | Neither player jumped |

The signed counter starts at 16. Repeated spike damage can drive it below zero in a single jump. The hurt routine tests the sign when the collision or grounded check succeeds. Zero is on the ordinary recovery branch by inspection. In both successful isolated traces recovery reset the counter to 16. The timer is separate. Each turn occupied 256 sampled frames, about 4.3 seconds at 60 Hz. Pause or a missed update can change elapsed time.

Both body sequences held each drawing for 16 samples. Sonic cycled through six poses and Tails through eight. The separate glove and ring requests also changed every 16 samples after the initial 15. Sonic's hand changes led later body changes by one sample. Tails' first hand request followed his first body request by one sample, then changes aligned. These are request timings. Do not infer exact display latency. The separate Tails tail object was hidden during hurt and turn, then re-enabled. A retained transfer pointer alone would give the wrong result.

### Other candidates

- The earlier isolated turns used plausible timing. The gameplay clips show actual layer interaction, interruption and recovery. The old stretch previews remain slower than playback.
- The proposed flight body poses have no references in the main Tails sequence table. No verified flight, fatigue or synchronized flight tail cycle. Keep the earlier study labeled illustrative.
- Held A, B and C separately on both pads in the overhead field, stationary and moving. Only idle and directional states appeared. The inspected field movement routine selects those states. The roll table alone does not establish a playable roll. No claim that all paths are exhausted.

### Reproduction

In local/x1/opt1e use `sh repeat.sh gs155` and `sh repeat.sh gt165` for fresh scratch replays with byte comparisons. Run `python3 validate.py` against the saved traces. The same input schedules with sparse versus dense screen capture produced identical data. The private folder also holds controls, field probes, GIFs and checksums. Do not use the preliminary forced-position trials as playback evidence.

Both routes use muted MAME 0.289 megadrij. Callback 460 selects two players, Start at 500 and 670, pause at 800. Hold Up on both pads at 821–1236 and Right from 821 for 155 callbacks for Sonic or 165 for Tails. Resume at 1300. Hold C on the chosen pad at 1420–1439. No further inputs. Clips sample every second frame from 1400 through 1898 at 30 fps.

## Optional character texture budget

Model each layer as one 8-bit indexed VDP1 texture. Take the bounding rectangle of all mapped pieces including transparent borders, round width up to eight pixels and retain the original origin separately. This is a storage model, not a measured Saturn allocation.

| Layer | Indexed poses | All poses, bytes | Largest, bytes |
|---|---:|---:|---:|
| Sonic | 91 | 123,480 | 1,920 |
| Tails | 84 | 95,040 | 1,920 |
| Sonic hand and ring | 86 | 29,632 | 768 |
| Tails hand and ring | 68 | 19,968 | 576 |
| Separate tails | 39 | 15,680 | 768 |
| Total | 368 | 283,800 | 5,952 combined |

Every individual pose fits the current 3,328-byte small slot in [picture.c](../saturn/engine/picture.c). Five simultaneous layers could occupy 16,640 bytes of reserved slots. Two disjoint command lists would occupy ten of 24 slots, or 33,280 reserved bytes. Those slots already exist. Do not count them twice or assume they are free during play.

In the Sonic hit, Tails hit and control traces from OPT-1e, callbacks 1400–1960, peak visible texture payloads were 3,584, 3,072 and 3,008 bytes. Across adjacent samples at most eight distinct layer and transfer pairs were active, totaling at most 6,016 bytes. A reused transfer uses the largest associated layout for this estimate. The samples do not cover every combination.

Prefer loading selected character data at stage entry and testing slot reuse. Before choosing storage, measure replacement versus additional work RAM, include palette, metadata, tether segments, giant forms, stage objects and transition overlap. Check for slot refusals and late frames. No evidence yet that a complete optional pack fits alongside the existing game.
