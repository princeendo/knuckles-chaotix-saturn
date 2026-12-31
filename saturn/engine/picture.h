/* The running game's picture: both planes on VDP2, Genesis and 32X sprites on VDP1. */
#pragma once
#include "video.h"
/* Made by tools/engine.py. Addresses are places in the game's video memory. */
struct layout { u16 plane[2], lines, line_mask, count, invert; };    /* invert: the 32X shows colours without its priority bit in front */
struct art { u8 group, number, half, front; int16_t x, y; u16 width, size; uint32_t texture; };   /* sorted by the first three. texture counts bytes in the first part of the
   textures, which stay in VDP1 memory, or for groups below LOADED in the second, which is loaded picture by picture */
enum { LOADED = 16 };
void picture_start(const struct layout *, const struct art *, const u8 *textures, u32 bytes, u32 loaded);      /* bytes of both parts */
void picture_list(u32 a, u32 v);            /* a write of the game to the 32X display list port */
void picture_planes(void);                  /* in vertical blank, after the game's transfers */
void picture_sprites(void);                 /* at the end of a pass, from the list it just sent */
extern u32 picture_loads, picture_unknown, picture_no_art; /* list commands and pictures that were left out */
