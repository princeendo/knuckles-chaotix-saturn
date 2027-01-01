# Layers and composition cost

Reproduce the captures with `tools/trace.sh`. `HIDE` is a bit mask: 1 plane A, 2 plane B, 4 low sprites, 8 high sprites, 16 the 32X layer.

```sh
sh tools/trace.sh ju tests/route.txt t-route
MODE=8f6f6c sh tools/trace.sh ju tests/partner.txt t-partner 2400   # partner stage, two pads
MODE=885850 sh tools/trace.sh ju tests/special.txt t-special 2400   # special stage
HIDE=0f sh tools/trace.sh ju tests/route.txt h-route-0f             # 32X layer alone
```

`MODE` enters a handler directly by changing one jump in a private ROM copy under build/. The stage itself then runs normally with live pads, but the entry is synthetic. The unmodified attract demos show partner play in five stages. `tests/encounter.txt` reaches partner play from power-on with no patch: the partner joins at frame 2885 and the tether tutorial takes live input from frame 6628. The special stage has only the patched entry.

## What each layer holds

| Source layer | Stage | Special stage | Saturn target |
|---|---|---|---|
| Plane B | Far background, scrolled per line | Star field | VDP2 NBG with line scroll |
| Plane A | Level, foreground and water | Rotating molecules | VDP2 NBG |
| Genesis sprites | Rings, columns | None seen | VDP1 |
| 32X, 8-bit packed pixels | Characters, tether, HUD, clouds | Whole tunnel, player and HUD | VDP1 |

- Stages use 320 pixels, line scroll on both planes (register 11 = 3) and a 64 by 32 cell map. The special stage adds two-cell column scroll (register 11 = 7) and a 32 by 32 map. There is no shadow or highlight mode in these scenes.
- One bit in each 32X palette entry decides whether that color goes in front of every Genesis pixel or behind every one. The priority register bit is on (mode word 0x8081), so entries with the bit set go behind. Stages have 123 of 256 entries behind. The special stage has 2, so the tunnel covers both planes. The 32X never sits between plane A and plane B. On Saturn this needs two VDP1 priority values.
- Water is a stripe pattern on plane A, not blending.
- Zoom is real. The giant-character monitor draws one character at about 160 pixels.
- Visible 32X pixels cover 3.0 to 3.4% of the screen in solo play, 4.0 to 8.4% with a partner and zoom, and 81.6 to 86.7% in the special stage. Genesis pixels hid at most 1.6% of the screen's worth of 32X pixels. Sampled every 120 frames.
- In the partner route the 68000 sends at most 204 words of display list and 1,472 words of VDP DMA per frame. The special stage sends no display list and loads different SH-2 programs, with the master still doing the drawing.

## Cost on Saturn

`python3 tools/bench.py` builds saturn/bench and prints the worst of four runs in microseconds. The shapes are synthetic and sized from the captures. A frame is 16,683 us in NTSC and 20,000 us in PAL.

| Work | Chevoz NTSC | Mednafen NTSC | Mednafen PAL |
|---|---:|---:|---:|
| VDP1, 24 small and 2 character sprites | 1,322 | 1,106 | 1,109 |
| VDP1, same plus one 2.5x zoom | 2,557 | 2,321 | 2,337 |
| VDP1, same plus zoom and 45 degree turn | 2,554 | 2,320 | 2,336 |
| VDP1, 168 flat quads, screen covered twice | 11,136 | 10,328 | 10,394 |
| SH-2, the small and character sprites | 7,985 | 8,428 | 8,466 |
| SH-2, one 2.5x zoom | 13,624 | 14,456 | 14,556 |
| SH-2, zoom and turn | 43,537 | 43,468 | 43,761 |
| SH-2, 168 flat quads | 9,224 | 9,056 | 9,120 |
| SH-2, copy a finished 320x224 canvas to VDP2 | 25,259 | 5,868 | 5,905 |
| SH-2, build and copy line scroll for two planes | 349 | 319 | 321 |

**Decision.** Use VDP2 for both planes and VDP1 for the 32X layer. Software zoom or rotation of one large character already takes most of a frame or more. Line scroll is cheap.

**Special stage.** `COUNT=6004654` makes the trace count polygons that survive culling and clipping (draw.csv). Over 898 pictures:

| Per picture | Median | Most |
|---|---:|---:|
| Polygons | 93 | 164 |
| Filled spans | 2,920 | 4,133 |
| Pixels written, as screens of 320x224 | 1.18 | 1.46 |

The original draws one picture every two frames, 30 per second. The benchmark row of 168 quads covering the screen twice is therefore a worst case, and it fits in one frame. Drawing this stage with VDP1 is realistic in the two frames the original takes. Polygons with more than four corners need splitting: 8% have five, 1% six or seven, 90% three or four, over 780 pictures.

**Drawn on Saturn.** `POLYGONS=1` makes the trace write each clipped polygon with its colour (polygons.csv). `tools/special.py` turns them into VDP1 commands and draws them on the disc of `make scene`:

| Picture at frame | Polygons | VDP1 commands | Chevoz NTSC us | Mednafen NTSC | Mednafen PAL | Dots that differ |
|---|---:|---:|---:|---:|---:|---:|
| 700 | 126 | 140 | 13,014 | 12,044 | 12,128 | 7,891 |
| 1100 | 137 | 149 | 11,975 | 11,045 | 11,122 | 6,271 |
| 1500 | 78 | 84 | 18,203 | 17,526 | 17,649 | 7,208 |

149 commands are the most of any picture in the recording. Of the dots that differ, 3,000 to 5,000 are players, spheres and score, which are not in the test, and the rest are edges, one dot wide. So drawing takes up to 55% of the time of a picture at the original's 30 pictures a second. Time on a console is not measured.

## Real stage frames

`make scene` converts five captured stage frames, draws each with two VDP2 cell screens and VDP1 sprites, and compares the Chevoz picture with the original, pixel by pixel. All commands and textures are prepared on the host, so this measures video memory and drawing, not game code.

| Capture and frame | Pixels that differ, of 71,680 | VDP1 commands | VDP1 us, Chevoz NTSC | Mednafen NTSC | Mednafen PAL |
|---|---:|---:|---:|---:|---:|
| route 2000, solo | 0 | 29 | 838 | 619 | 623 |
| encounter 3300, partner | 63 | 50 | 1,742 | 1,314 | 1,323 |
| encounter 7000, partner | 4 | 27 | 1,149 | 836 | 842 |
| demo 3200, partner | 94 | 49 | 1,578 | 1,154 | 1,162 |
| demo 7200, partner | 31 | 60 | 2,103 | 1,610 | 1,621 |

In the frame viewed as a difference image, demo 7200, the errors are in the scaled tether. The saved list can be one animation step older than the picture, and VDP1 picks slightly different source pixels when it scales. Score and other pixels the sprite commands do not cover are cut from the original picture as 16x16 tiles, together with pixels where the decoded sprites disagree with it. The match therefore proves the layers, colors and priorities, not a finished HUD.

**VDP2 bandwidth.** Both planes fit as 16-color cells with per-line scroll. Each needs one map read and one cell read. With maps in bank B0 and cells in A0, each of those banks uses two of its eight read slots. Chevoz reported no missing read in the last 99 frames of any run. As a control, removing one cell read made it report all 99.

**VDP1 texture memory.** Counted as 8-bit textures over the pictures within 350 frames of each saved state:

| Capture and frame | Pictures | Most in one picture | Most new in one picture | All different art |
|---|---:|---:|---:|---:|
| route 2000 | 701 | 2,240 | 2,240 | 33,632 |
| encounter 3300 | 688 | 11,504 | 6,816 | 55,312 |
| encounter 7000 | 701 | 10,704 | 6,416 | 113,000 |
| demo 3200 | 701 | 23,464 | 17,040 | 99,808 |
| demo 7200 | 637 | 34,440 | 11,216 | 143,984 |

VDP1 has 524,288 bytes, so everything seen in any one stretch fits at once. The HUD and Genesis sprites added at most 9,408 bytes to a drawn frame. Other stages, characters and bosses are not covered.

**32X display list.** The 68000 sends a list of commands per picture. Commands 1 and 23 draw a sprite: art group, picture, mode, x, y, and shrink factors where 0x100 is full size and 0x80 is double. Mode bits 0 and 1 flip, and bit 2 adds 0x80 to the color index, which selects the other half of the palette. No sprite in the five frames mixed front and behind colors, so one VDP1 command each was enough. The converter stops if one ever does.

## Limits

- Emulator timing is not hardware timing. The two emulators disagree by four times on the CPU copy to VDP2, so do not budget from that row. VDP1 on hardware can be slower on turned sprites, which overdraw.
- PAL was measured in Mednafen only. Headless Chevoz 0.1.0 ran the PAL disc as NTSC under every name and area code tried.
- The SH-2 sprite loops are plain C and can be tuned, but not by the ten times needed to compete.
- Of the special stage only the polygons of three pictures of course 0 were drawn on Saturn. Its column scroll needs one more VDP2 read per plane.
