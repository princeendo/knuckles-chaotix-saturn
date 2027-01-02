/* The running game's picture: both planes on VDP2, Genesis and 32X sprites on VDP1. */
#pragma once
#include "video.h"
/* Made by tools/engine.py. Addresses are places in the game's video memory. */
struct layout { u16 plane[2], lines, line_mask, count, invert; };    /* invert: the 32X shows colours without its priority bit in front */
struct art { u8 group, number, kind, unused; int16_t x, y; u16 width, size; uint32_t texture; };   /* sorted by group and number */
/* kind: in front of the planes, in front with colours 128 up (flag 4 of the list), and where texture counts from: the pictures that
   stay in VDP1 memory, or those that are loaded one by one */
enum { FRONT = 1, FRONT_HALF = 2, LOADED = 4, CUT = 8 };
void picture_start(const struct layout *, const struct art *, const u8 *stay, u32 bytes, const u8 *loaded);
void picture_art(const struct layout *, const struct art *, const u8 *stay, u32 bytes);     /* other pictures, at the same place in memory */
void picture_none(void);                 /* takes the sprites and 32X pictures off the screen, before their memory is used for others */
void picture_recast(void);                                /* the list of pictures and those not yet in VDP1 memory have changed */
void picture_list(u32 a, u32 v);            /* a write of the game to the 32X display list port */
void picture_planes(void);                  /* in vertical blank, after the game's transfers */
void picture_sprites(void);                 /* at the end of a pass, from the list it just sent */
extern u32 picture_loads, picture_unknown, picture_no_art, picture_wanted; /* list commands and pictures that were left out */
