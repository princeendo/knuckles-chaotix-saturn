/* Reader for tools/pack.py files. Nothing in the file is trusted: every offset, size and checksum is checked.
   Reads are synchronous whole sectors, so a destination is never in flight after a call returns. */
#ifndef PACK_H
#define PACK_H
#include <stdint.h>

#define PACK_SECTOR 2048u
#ifndef PACK_HEAD
#define PACK_HEAD 1u             /* sectors of the index, `head` in tools/pack.py */
#endif
#define PACK_ENTRIES (128u*PACK_HEAD - 2)
#define PACK_TRIES 3
enum pack_status { PACK_OK, PACK_IO, PACK_FORMAT, PACK_MISSING, PACK_SPACE, PACK_ALIGN, PACK_DATA };

/* Returns 0 on success. sector counts from the start of the pack. */
typedef int (*pack_read)(void *context, uint32_t sector, uint32_t count, void *destination);
struct pack {
    pack_read read;
    void *context;
    const uint8_t *index;       /* caller's PACK_HEAD*PACK_SECTOR bytes, 16-byte aligned */
    uint32_t count;
    unsigned retries;           /* reads repeated after a failure or a bad checksum */
};
enum pack_status pack_open(struct pack *, pack_read, void *context, uint32_t file_bytes, void *index);
/* destination must be 16-byte aligned and hold the entry rounded up to whole sectors. */
enum pack_status pack_load(struct pack *, const char id[4], void *destination, uint32_t capacity, uint32_t *size);

/* Where an entry is, for a caller that reads it by itself. That caller must compare the CRC. Returns 0 if it is missing. */
int pack_find(const struct pack *, const char id[4], uint32_t *sector, uint32_t *size, uint32_t *crc);

/* Two equal slots. The live scene stays valid until its replacement is loaded and checked. */
struct scene { uint8_t *slot[2]; uint32_t capacity, size; int live; };   /* live is -1 before the first load */
enum pack_status scene_load(struct scene *, struct pack *, const char id[4]);
uint32_t pack_crc(uint32_t crc, const void *data, uint32_t size);
#endif
