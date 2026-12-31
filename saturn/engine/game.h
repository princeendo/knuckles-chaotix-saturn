/* The game's code, translated by tools/m68c.py, and what it expects around it. Used by the Saturn program and by tools/m68c_check.c. */
#pragma once
#include "video.h"
enum { STACK = 0x200 };                                 /* the stack ends here, at the bottom of work RAM */
#define game_ram work_ram
extern u8 game_held[2], game_colours[512];     /* held: pad byte of each player, Start A C B Right Left Down Up. Colours of the 32X, 256 words */
extern int game_late;                                   /* the last picture was not ready, so the interrupt skips its part */
extern u32 game_lost, game_lost_count;                  /* calls of routines that were not translated */
enum { GAME_PARTS = 17 };                               /* calls in a pass, for GAME_CLOCK */
extern int game_left;                                   /* the stage ended or starts again, its mode is at DFDE. Load before the next pass */
extern u8 game_saved[2][256];                            /* the cartridge's saved games, two copies */
void game_sound(int number);                            /* given by the program: a request, songs below 2A, effects above */
void game_list(u32 a, u32 v);                           /* given by the program: a word for the 32X display list port */
void game_run(void);                                    /* the game's modes from the one at DFDE on, never returns */
void game_wait(void);                                   /* where the game waits for a frame: game_frame, then the interrupt */
int game_ready(void);                                   /* given by the program: is it time for the next frame? */
void game_frame(void);                                  /* given by the program: the picture is complete, wait for the next frame */
/* Single parts of a stage's pass, to compare them with recordings */
void game_interrupt(void);                              /* the start of a pass: video transfers */
void game_players(void);                                /* pads, players, camera */
void game_objects(void);                                /* second half: objects and display list */
