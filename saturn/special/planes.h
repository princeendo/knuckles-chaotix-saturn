/* The two planes behind the special stage, and what the 68000 does with them for each picture. */
#include <stdint.h>
struct planes {             /* made by tools/tunnel.py */
    uint8_t cells[0xC000];
    uint32_t map[2][4096];  /* plane A, then B */
    uint16_t colours[64];   /* as at 885AA2, in the Genesis' form */
    int8_t sine[512];       /* 8F575C */
    uint8_t cycles[0x368];  /* 927B7E */
};
void planes_start(const struct planes *);
void planes_reset(void);    /* before each course */
void planes_show(void);     /* in each vertical blank, also finds the next values */
void planes_fade(int white);    /* from now on, when a course is over */
