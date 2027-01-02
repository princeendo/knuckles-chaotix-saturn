/* Where the game's pictures go. The program gives video_put(): a cell or map word, a colour, or a vertical scroll value. */
#pragma once
#include "m68c.h"
enum { VIDEO_TILES, VIDEO_COLOURS, VIDEO_SCROLL };
void video_put(int kind, u32 at, u32 value);        /* `at` counts bytes and is even */
void video_copy(u32 at, const u8 *from, u32 words);  /* the same for a row of cell or map words that does not wrap */
void video_mode(u32 reg, u32 value);                /* a register: where the maps (2, 4), sprites (5) and scroll values (13) are, kind of scrolling (11), size of the maps (16), and 32 for that of the 32X at A15180 */
void video_port(u32 a, u32 v, int size);            /* a write of the translated code to C00000 to C00007 */
