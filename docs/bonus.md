# The bonus stage (X4)

A fall through a round shaft past scaled blocks. It ends when the rings run out.

## Facts

- **Way in:** object kind 30, a big ring, 0x8927CC. Two to five in every act but the first of Techno Tower. It shows with 20 rings or more. Touching it notes the character (FFE048) and calls 0x8BCC9A. So it runs inside a stage and goes back into the same pass. Mode 0x50 is the same from the debug menu only.
- **Course of 0x8BCC9A:** 32 passes of fading to white (0x8BE048), from 0x8BCD46 on its own picture is loaded, loop at 0x8BCDD4, and from 0x8BE0F2 a fade of 96 passes. At 0x8BE1AC the stage's picture is loaded again. Interrupt 0x8BE27A, one step of the game in two fields.
- **Picture:** both Genesis planes with colours that turn, and sprites of the 32X. Command 18 is a block: front picture, scale of its front, distance to its back, colours of the four sides (SDRAM 0x6000CD0).
- **On the host:** the translated code equals the original in all 1,902 passes of one run with Vector and no buttons (`python3 tools/tours.py bonus-01`), but for the counts of fields and pictures, where the original is late.

## Steps

1. [x] Recording of the original and comparison on the host.
2. [x] What it reads, for all characters and with buttons: 65 routines, 15 pages of data, 12 picture groups with 254 pictures (tools/cover.py, build/hit/bonus.txt).
3. [x] Its code, data and pictures take the place of the zone's from 0x8BCD46 to 0x8BE1AC, like a zone of its own on the disc. 0x8BCC9A itself and the fade stay in memory.
4. [x] Command 18 with VDP1: `block` in saturn/engine/picture.c. Looked at next to pictures of the original, not compared dot by dot.
5. [x] On the Saturn from the act into it and back, memory equal to the host's, in two emulators. Loading times.

## On the Saturn

- `python3 tools/play.py --bonus [ZONE ...]`: an act, its ring, the bonus stage until it is over, and on in the act. Recorded buttons, 3,000 passes, memory compared with the host's.
- **Memory:** `game_bonus` in saturn/play/main.c, called from two places that tools/m68c.py marks in the translated code. Pictures (100 KB), pages (64 KB) and code (30 KB) go to low work RAM below the characters. The act's own code, pages and characters stay, so they are not read again.
- **Making its data:** run tools/cover.py for the rings of zones 0 to 4 as bonus0 to bonus4, add each to its zone with `--add`, and turn their lines B, C and J into F, D and G of build/hit/bonus.txt. Lines R are the data that the way back reads, which needs a ring of every act. The pictures come from `SCENE=1500 python3 tools/tours.py bonus-01`.
- **Open:** a console. The way back takes two to three seconds (it was 3.3 in Chevoz and 4.2 in Mednafen before parts of the reading went), the original needs less than one. A block that is very near may have a bent side.
