/* One pass of the solo stage: movement, animation, rings, clock, score display, sounds and both scroll planes. Layout and evidence are in docs/stage.md. */
#ifndef STAGE_H
#define STAGE_H
#include "../slice/snapshot.h"

enum { STRIPS = 22, CYCLES = 3, SPECKS = 8, RINGS = 24, SPARKS = 12, FLIGHT = 32, LETTERS = 12, SCORE = 14 };
enum { PIECES = 3 + SPECKS + SCORE, COINS = RINGS + SPARKS, STAGE_DIGEST = DIGEST + 16 + 8*PIECES + 6*COINS };
enum { ART_RING = 113, ART_DUST = 149, ART_PAUSE = 156, ART_DIGIT, ART_MINUTE = ART_DIGIT + 10, ART_SECOND, ART_NONE,   /* a red 0 */
       ART_SCORE, ART_TIME, ART_RINGS, /* red, then yellow */ ART_COIN = ART_RINGS + 2, ART_SPARK = ART_COIN + 5, ART_COUNT };     /* first rows of the ART entry: Knuckles is 0 */
/* The ANIM entry of the pack, big-endian as on disc. */
struct script {
    uint8_t strips[64];                 /* speed band of each 8-line strip of the background */
    uint8_t cycle_at[4];                /* palette entries that change */
    uint8_t cycle[CYCLES][4][2];        /* their Saturn colours in each step */
    uint8_t held[37][16][6];            /* x, y and picture << 2 | flips << 14 by animation and frame, 0xffff is hidden */
    uint8_t ring[RINGS][4];             /* x and y of every ring, 0xffff in unused rows */
    uint8_t flight[FLIGHT][LETTERS][4]; /* x and y of the letters that fly in at the start */
    uint8_t hundredths[60];             /* shown for each frame of a second */
    uint8_t motion[1];                  /* animations, then poses at `poses` */
};
struct piece { int16_t x, y; uint16_t shrink; uint8_t art, flip, shown; };      /* shrink 256 is full size, 128 is double */
struct speck { int32_t x, y, vx, vy; uint8_t left; };
struct spark { int16_t x, y; uint8_t left; };
struct stage {
    struct world world;
    struct tables tables;
    const struct script *script;
    const uint8_t *poses, *pose;        /* pose is the leader's current picture record */
    int16_t x, y, wantx, wanty, backy;  /* scroll of the foreground, where it is going, and background height */
    int32_t strip[STRIPS];              /* background scroll of each band, 16.16 */
    uint8_t pad[2];                     /* last pads, to find a new press of Start */
    uint8_t paused, twirl;              /* paused: 1 is stopped, 2 goes on next pass */
    uint8_t halted, word, swell;        /* the last pass was a stopped one, PAUSE is on screen, its size counter */
    uint8_t count;                      /* passes, also while paused */
    uint8_t dusty;                      /* counts passes of charging */
    uint16_t random;
    struct speck speck[SPECKS];         /* dust, oldest first, gone when left is 0 */
    uint8_t taken[RINGS], chime;        /* collected rings, and which of the two ring sounds is next */
    struct spark spark[SPARKS];         /* sparkles, like the dust */
    uint16_t rings, clock;              /* rings held, passes played */
    uint8_t age;                        /* passes since the start, up to FLIGHT + 1 */
    uint8_t cycle, tick, hold;          /* hold counts the opening passes in which the planes stand still */
};

int stage_start(struct stage *, const uint8_t *ram, const uint8_t *tables, const struct script *, unsigned poses, unsigned hold);
void stage_step(struct stage *, const struct input *);
void stage_sprites(const struct stage *, struct piece out[PIECES]);             /* on screen, back to front. The original shows them a frame late. */
void stage_rings(const struct stage *, struct piece out[COINS]);                /* rings and sparkles, behind the others, shown with the planes */
void stage_digest(uint8_t *, const struct stage *);                              /* what tools/stage.c found equal to the original */
const uint8_t *stage_block(const struct stage *, const uint8_t *ram, int plane, int x, int y, int *flips);
#endif
