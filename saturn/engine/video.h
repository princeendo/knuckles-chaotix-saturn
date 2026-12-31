/* Where the game's pictures go. The program gives video_put(): a cell or map word, a colour, or a vertical scroll value. */
#pragma once
#include "m68c.h"
enum { VIDEO_TILES, VIDEO_COLOURS, VIDEO_SCROLL };
void video_put(int kind, u32 at, u32 value);        /* `at` counts bytes and is even */
void video_port(u32 a, u32 v, int size);            /* a write of the translated code to C00000 to C00007 */
