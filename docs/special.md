# The special stage on Saturn

The special stage is one SH-2 program of the cartridge, see X2 in research_log.md. The Saturn has the same processor, so the plan is to run that program, prepared from the owner's image at build time as the 68000 code is, and to replace only what touches the 32X.

## Facts

- Program: cartridge 0x77800, 0x9000 bytes, to 0x6000000. Mode 8 starts at 0x6001110 and calls 0x6004B10 once for each picture. That call changes only memory up to 0x603FFFF.
- Once the first picture begins it reads 0x80000 to 0x800FF of the cartridge and nothing else there, courses 0, 2, 5 and 7 alike, and every course runs with the cartridge out of bounds. What the start has loaded and unpacked can therefore be made on the host for each course and kept on the disc, with those 256 bytes at 0x6002600.
- Memory: addresses can stay as they are if the Saturn's own program lies above 0x6040000. Below 0x6001000, which belongs to the Saturn's system, a picture uses only a routine for numbers at 0x60004E8 to 0x60006FF. 0x6002300 to 0x60035FF belongs to other modes and is free for it.
- Hardware, by constants from 0x6001000 on: 0x4005 (waits for 0), 0x410A and 0x410B (waits), 0x4020 (sounds to the 68000), 0x4022 (buttons), the picture at 0x24000000 and the colours at 0x4200. The divider is the Saturn's own.
- The program waits for two vertical blanks at 0x6001230. Their handler is 0x6001280.
- All drawing of a picture goes through three routines: polygons (0x6004630, their clipped corners are ready at 0x6004642), plain sprites (0x6001380) and shrunk sprites (writes at 0x60021B6 to 0x600228A).
- Instructions in a picture: about 297,000 on average over 727 pictures, of which 57% fill polygons. That part falls away with VDP1.

## Steps

1. [x] Program on the host, equal to the original: `tools/sh2.c`, `tools/tunnel.py`.
2. [x] Prepared memory for a course with the number routine moved to 0x6002300, `tools/course.py`, checked on the host: same polygons, nothing below 0x6001000.
3. [x] Saturn test program `saturn/special`: runs it with recorded buttons, compares memory and polygons with the host, and times it: `tools/tunnel.py --saturn`. 
4. [x] Polygons and sprites with VDP1, and the planes behind with line and column scroll, `saturn/special/planes.c`.
5. [x] Live pads, and the sounds that the program asks for in 0x4020: `tools/tunnel.py --live`, disc in `build/special-any`.
6. [x] All courses, 0 to 11, equal to the host in Chevoz and Mednafen. The 68000 counts 0 to 11 and then goes on with 6 (0x927A16). 6 to 11 are the same courses with line walls, closed outlines at 0x6004ABC, which are VDP1 lines here (done).
7. [x] Two players. Only one of them plays here: whoever touched the ring, with their own pad (0x885B3E).
8. [x] The way in and out: `tools/play.py --ring`. In the emulators. Open: a partner with a pad of their own going in, and the time the disc needs.

## The way in and out

- **The ring:** with 50 rings or more when the goal sign of an act comes into view, a big ring is 96 above it (0x890610). Zone 2 also wants bit 5 of FFC21D. Touching it leads through 0x891020 to 0x885850.
- **What goes in:** the course (FFE01A), the character (FFE048), the rings (FFE008, at most 200, 0 counts as 200: one byte at 0x6007DF0) and the pad of the character's control block. What another character changes is 63 to 71 KB and the same in every course, so the disc has twelve courses with Knuckles and seven lists of differences.
- **What comes out:** won or not. A won course counts up FFE01A and is worth 50,000 points from course 6 on. Then the game goes on at 0x885BF0, which is its own code again. `F_885850` in saturn/engine/game.c is written by hand; compared with the original's, memory differs at the start of the next stage only in scratch areas and by one count of the frame counter.
- **Two programs** (saturn/common/swap.h): each is in the other's pack without its zeros, game 441 KB, special stage 67 KB. It is read to low work RAM, and a small routine there copies it over the running one and starts it. The game's memory waits at 0x2E8000. On the way back it is copied into the game's .data, because the game's start clears all its other memory, and video memory as well.
- **Traps:** Janus reads code for low work RAM from LWRAM.BIN, which a disc has only once. It also watches the end of its stack with the break controller: that must be off before the copy, or the next program stops with "User break" (seen in Chevoz, Mednafen does not show it).

## Sounds, pads and the end

- **Buttons** at 0x4022: held, newly pressed, then left or right and up or down as -1, 0 or 1, a byte each. The program uses the first, third and fourth.
- **Sounds** at 0x4020, a byte: up to 0x7F an effect. 0x80 the course is lost, 0x81 it is won: the 68000 fades its colours to black or white, one step a field, and stops the song 256 fields later with request F1, which is silence at once. 0x82 and 0x83 pause the sound and let it go on. The song is 14.
- **Colours:** three of the 256 pulse during play, and the end fades all of them, by writing to 0x4200. They are copied in every blank.
- **The end** is at 0x6001164. The handler of the blank changes to 0x6001314, 18 waits fade the picture, then 0x60075D0 looks at 0x240001FE. 0: back to the caller. 1, the course is won: the page "GOT THE CHAOS RING", some 290 fields, one picture a field. Its rings are in every second picture only, in the original's program too. What the page unpacks from the cartridge (0x600038C) is made on the host and lies on the disc as PAGE.
- **Next course:** after a won one the next, after 11 comes 6 (0x927A16). After a lost one the test disc starts the same again. In the game both lead out of the special stage.

## 60 pictures a second

Asked for by the owner on 2027-01-01. The original shows 30 pictures a second and moves the game one step with each. Here the game still makes 30 steps a second with the same memory, and between two steps comes one more picture (`saturn/special/between.h`):

- The view of a step is one place (0x6007DA0, three longs) and one turn (0x6007DCA, nine words). The extra picture takes the mean of this step's and the last one's, and lets the original's own routines list (0x60057C4) and draw (0x6004B78) the course again. They are noted on the way into 0x6005E40, since the program moves the place on before its picture is done.
- Objects and flat sprites are put halfway between their places in both steps. Their programs do not run again.
- The extra picture is shown first, then the step's own. So everything is seen one field (17 ms) later than at 30 a second.
- A step's picture comes two fields after the last one. The extra one is left out when it would be late, so the game keeps its speed.

**Drawing time decides, not the SH-2.** VDP1 draws a shape as lines from one side to the other, which cover each other where the sides differ, and it writes the steps of slanted lines twice. The walls cover 80,000 dots and took 250,000, about 300 lines of time where a field has 263. Now each shape starts at the corner that needs the fewest dots, and large shapes are cut into level or upright slices. That leaves about 240 lines at most on NTSC in Chevoz and 221 in Mednafen.

**Not known:** how fast a real VDP1 draws this. Both emulators only estimate it. If a console is slower, extra pictures are left out and it looks like 30 a second again.
