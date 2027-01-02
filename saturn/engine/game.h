/* The game's code, translated by tools/m68c.py, and what it expects around it. Used by the Saturn program and by tools/m68c_check.c. */
#pragma once
#include "video.h"
#include "../common/special.h"
enum { STACK = 0x200 };                                 /* the stack ends here, at the bottom of work RAM */
#define game_ram work_ram
extern u8 game_held[2], game_colours[512];     /* held: pad byte of each player, Start A C B Right Left Down Up. Colours of the 32X, 256 words */
extern int game_late;                                   /* the last picture was not ready, so the interrupt skips its part */
extern u32 game_lost, game_lost_count;                  /* calls of routines that were not translated */
enum { GAME_PARTS = 17 };                               /* calls in a pass, for GAME_CLOCK */
extern int game_left;                                   /* the stage ended or starts again, its mode is at DFDE. Load before the next pass */
extern u32 game_tiles;                                   /* unpacked so far, see game_poll */
extern u8 game_saved[2][256];                            /* the cartridge's saved games, two copies */
void game_pause(int on);                                /* given by the program: the sound stops, or goes on */
void game_sound(int number);                            /* given by the program: a request, songs below 2A, effects above */
void game_list(u32 a, u32 v);                           /* given by the program: a word for the 32X display list port */
void game_special(const struct special *s);             /* given by the program: plays the special stage. Once it is over, game_back and then game_run */
void game_back(int won);
void game_run(void);                                    /* the game's modes from the one at DFDE on, never returns */
void game_wait(void);                                   /* where the game waits for a frame: game_frame, then the interrupt */
/* Given by the program for game_run: before a mode starts, with its number at DFDE; the picture is complete, wait for the next frame;
   the interrupt is over and has set the planes. */
void game_enter(void);
void game_frame(void);
void game_planes(void);
void game_new(unsigned mode, unsigned zone, unsigned act);                    /* clears work RAM for game_run, Knuckles and Tails as in the recordings */
void game_keep(int only);                               /* for game_enter: keeps the game to stages, or to one zone and the World Entrance */
enum { CARD = 0x8b1cac, PLAY = 0x884d58, BONUS = 0x8be27a };              /* interrupt routines at C032: title card once its stage is loaded, a stage, and the bonus stage */
/* Single parts of a stage's pass, to compare them with recordings */
void game_interrupt(void);                              /* the start of a pass: video transfers */
void game_players(void);                                /* pads, players, camera */
void game_objects(void);                                /* second half: objects and display list */
/* For tests: keeps both players at a boss's start object for a while, as tools/tours.py does, and says in time that the way there is done. */
void game_goal(u32 pass, u32 x, u32 y);                 /* x + 0x8000: with enough rings for the special stage, whose ring is 120 above the goal */
