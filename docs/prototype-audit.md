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
