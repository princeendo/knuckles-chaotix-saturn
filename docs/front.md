# Around the stages: logo, title, menus, demos, credits

Plan for G1 to G6. The original's own code runs translated here too, like the stages (docs/engine.md).

## What is known (host, 2027-01-02)

`BOOT=0,0,1 ROAM=seed,passes START=n build/m68c_check local/ju.32x /dev/null /dev/null` starts at the SEGA screen and goes on by itself. `tools/cover.py front mode-0 mode-8 ...` lists what each mode needs: 876 routines, 120 pages of 2 KB, 224 more that only loading reads. No screen of ours was looked at yet.

| From | To | When |
|---|---|---|
| 0x00 SEGA screen | 0x08 title | after 339 passes, earlier with Start |
| 0x08 title | 0x38 demo | after 1,399 passes without a button |
| 0x38 demo: 3-2, 0-3, 6-3, 2-1, 4-1 in turn (zone-act) | 0x00 | after 2,311 passes, or Start |
| 0x08 title | 0x60 save slots | its first entry with Start |
| 0x08 title | 0x68 training stage choice | another entry |
| 0x08 title | 0x40, sound test, then back to the title | another entry |
| 0x60 save slots | 0x58, zone 6 | a new game begins with the stages of zone 6 |
| 0x68 training | 0x48 player select, then a stage of zone 5 | |
| 0x48 player select | 0x18 stage | |
| 0x70 | the World Entrance, then a stage | |
| 0x28 credits | runs on for 6,000 passes | |

Mode 0x40 has the sound test. Mode 0x30, the developers' stage select, runs too.

## Steps

1. [x] All modes run on the host without a missing routine.
2. [ ] Compare with recordings of the original: SEGA screen, title, a demo, each menu, credits. Memory first, then pictures. A demo must play out the same. **Done:** six SEGA screens and all five demos between them, 12,869 of 12,869 passes equal from power on (`python3 tools/starts.py demos`). The title, which shows its introduction in between, is not compared.
3. [x] What the host's list says must fit: one block of code (124 KB) and 66 pages for all screens, 0x10 in the pack, and pictures for each screen (0x10 SEGA, 0x11 title), loaded like a zone.
4. [x] `game_keep` lets the modes through, and `saturn/play` loads the front, a demo's zone, and zone 6. **Done:** all but mode 30, the developers' stage select, and 70, which both become the World Entrance. The disc starts at the SEGA screen.
5. [ ] `python3 tools/play.py --front PASSES`: from power on without a button. 2,200 passes (SEGA, title, start of demo 3-2) are equal. `--menus`: two paths through title, options, sound test, training, player select and data load into a stage, equal. The pads do the same in Chevoz. Still to do: the long run with all five demos. On the Saturn from the SEGA screen to a stage and back to the title, in two emulators, memory equal to the host's.
6. [ ] Saving: what F_ff0200 keeps in memory goes to backup memory (G7).
7. [ ] Credits and both endings (G6). The final boss before them is S9.
