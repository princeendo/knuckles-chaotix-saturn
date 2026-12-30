/* One game-logic pass of player movement, integer exact. Evidence and limits are in docs/motion.md. */
#ifndef MOTION_H
#define MOTION_H
#include <stdint.h>

enum { SPEED = 1, POWER = 2, SMALL = 4 };
enum { ASKS = 3 };                              /* sound requests that one pass can hold, 0x8F6E76 */
enum { GROUNDED = 1, FACING = 8 };              /* Body.status low byte */

struct body {
    int32_t x, y, vx, vy;                       /* 16.16 pixels */
    int16_t ground, tension;                    /* 8.8 along the surface, tether pull */
    uint16_t status, anim, frame, charge;
    uint8_t state, flip, angle, line, w, h;     /* w and h are the half sizes of the collision box */
    uint8_t items, hidden, character;
};
struct control {
    int8_t source;                              /* 0 or 0x10 is a pad, negative is the CPU partner */
    uint8_t map, held, pressed, prev, dir;
    uint16_t count;
    int16_t xdir, ydir;
};
struct level {
    const uint8_t *layout, *chunks, *classes[2], *across, *down, *angles;
    int16_t left, right, top, bottom;
    uint16_t xmask, ymask;
    uint8_t shift, attr[4], cover;
    int8_t conveyor;
    uint8_t belt, wraps;
};
struct tables { const uint8_t *sine, *tangent, *rope, *physics, *buttons, *dirs; };
struct world {
    struct level level;
    struct body body[2];                        /* leader, partner */
    struct control control[2];
    int16_t camx, camy, viewx, viewy;           /* before and after stage bounds */
    int16_t wrap[2][2];                         /* tether corner points, zero when unused */
    uint16_t length;
    int16_t stretch;
    uint8_t flags, ring[16], ringpos, delayed, chase, follow, tether;
    uint16_t zone, act;
    uint8_t asks, asked[ASKS];                  /* effects of this pass, numbers of the original. Not the partner's throws. */
    unsigned unported;                          /* passes that needed code outside this slice */
};
/* Inputs of one pass. The animation system owns anim, frame and the box size, so they arrive here. */
struct input { uint8_t pad[2], demo; int16_t wrap[2][2]; };

void motion_tables(struct tables *, const uint8_t *data);
int motion_state(int state);
void motion_sound(struct world *, int number);
void motion_step(struct world *, const struct tables *, const struct input *);
/* The parts of a pass, for a caller that can pause */
void motion_controls(struct world *, const struct tables *, const struct input *);
void motion_camera(struct world *, const struct tables *, const struct input *);
void motion_players(struct world *, const struct tables *, const struct input *);
#endif
