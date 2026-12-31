/* Whole-sector disc reads that a console accepts. See disc.c. */
#ifndef DISC_H
#define DISC_H
#include <stdint.h>

/* Every filter and the drive as after power on. Call once, before the first read. */
void disc_init(void);
/* Finds a file in the root directory. Returns 0 on success. */
int disc_find(const char *name, uint32_t *fad, uint32_t *bytes);
/* Returns 0 on success. Tries 4 times, and gives up on a try after 5 seconds without a sector. */
int disc_read(uint32_t fad, uint32_t sectors, void *to);
/* The same without waiting: begin, then ask until all sectors came. disc_next gives 1 with a sector, 0 when none is there yet, -1 on a fault.
   A disc_read or another disc_begin in between ends it. */
int disc_begin(uint32_t fad, uint32_t sectors);
int disc_next(void *to);

/* For the report screen: a photo of it must be enough to see what failed. */
struct disc_fault { uint8_t step; uint16_t answer, flags; uint32_t fad; };
extern struct disc_faults { uint32_t faults, waits, late; struct disc_fault first, last; } disc_faults;
#endif
