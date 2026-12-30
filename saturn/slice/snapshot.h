/* Reads a big-endian 64 KiB work RAM checkpoint into the slice state. Used by the host check and the Saturn replay. */
#ifndef SNAPSHOT_H
#define SNAPSHOT_H
#include "motion.h"
/* Field bytes compared after each pass: camera, tether, then both players. */
enum { DIGEST = 12+2*32 };
int snapshot_world(struct world *, const uint8_t *ram);     /* 0 when no stage is running */
void snapshot_input(struct input *, const uint8_t *ram);    /* from the checkpoint taken after the players moved */
void snapshot_digest(uint8_t *out, const struct world *);
#endif
