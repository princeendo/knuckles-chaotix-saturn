/* Host checks for saturn/common/pack.c. Reads a pack made by tools/pack.py with entries AAAA, BBBB and CCCC. */
#include "../saturn/common/pack.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *file;
static uint32_t size, reads;
static int fail, corrupt;               /* the next n reads fail, or return one wrong byte */
static int from_file(void *context, uint32_t sector, uint32_t count, void *to) {
    (void)context;
    reads++;
    assert(count && sector < size/PACK_SECTOR && count <= size/PACK_SECTOR-sector);     /* never past the file */
    if (fail) { fail--; memset(to,0xee,PACK_SECTOR); return -1; }
    memcpy(to,file+sector*PACK_SECTOR,count*PACK_SECTOR);
    if (corrupt) corrupt--, ((uint8_t *)to)[3] ^= 1;
    return 0;
}
static void be(uint8_t *p, uint32_t v) { p[0] = v>>24; p[1] = v>>16; p[2] = v>>8; p[3] = v; }
/* A wrong index with a matching checksum, as a broken writer would make it */
static void seal(uint8_t *h) { be(h+12,pack_crc(pack_crc(0,h,12),h+16,PACK_SECTOR-16)); }

int main(int argc, char **argv) {
    assert(argc == 2);
    FILE *f = fopen(argv[1],"rb");
    assert(f && !fseek(f,0,SEEK_END));
    size = ftell(f);
    rewind(f);
    file = malloc(size);
    assert(fread(file,1,size,f) == size);
    fclose(f);
    enum { SLOT = 3*PACK_SECTOR };
    uint8_t *index = aligned_alloc(16,PACK_SECTOR), *a = aligned_alloc(16,SLOT), *b = aligned_alloc(16,SLOT);
    struct pack p;
    uint32_t n;
    assert(pack_crc(0,"123456789",9) == 0xcbf43926);
    assert(pack_open(&p,from_file,NULL,size,index) == PACK_OK && p.count == 3);

    /* Bounds, alignment and sector rounding */
    assert(pack_load(&p,"ZZZZ",a,SLOT,&n) == PACK_MISSING);
    assert(pack_load(&p,"AAAA",a+2,SLOT-16,&n) == PACK_ALIGN);
    assert(pack_open(&p,from_file,NULL,size,index+4) == PACK_ALIGN);
    assert(pack_open(&p,from_file,NULL,size,index) == PACK_OK);
    reads = 0;
    assert(pack_load(&p,"BBBB",a,2*PACK_SECTOR-1,&n) == PACK_SPACE && !reads);       /* 2,049 bytes need two sectors */
    memset(a,0x5a,SLOT);
    assert(pack_load(&p,"BBBB",a,2*PACK_SECTOR,&n) == PACK_OK && n == PACK_SECTOR+1);
    for (uint32_t i=2*PACK_SECTOR; i<SLOT; i++) assert(a[i] == 0x5a);

    /* Any flipped index bit is refused */
    uint8_t *good = malloc(PACK_SECTOR);
    memcpy(good,file,PACK_SECTOR);
    for (uint32_t bit=0; bit<8*PACK_SECTOR; bit++) {
        file[bit/8] ^= 1<<bit%8;
        assert(pack_open(&p,from_file,NULL,size,index) == PACK_FORMAT && !p.count);
        file[bit/8] ^= 1<<bit%8;
    }
    /* Wrong fields under a valid checksum: count, sizes, overlap, gap, duplicate and wrap-around */
    static const struct { int at; uint32_t value; } bad[] = {{4,0},{4,127},{4,2},{4,0xffffffff},{8,3},{8,0xffffffff},
        {20,0},{20,2},{36,1},{36,3},{24,0},{24,PACK_SECTOR+1},{40,0xffffffff},{40,0x80000000},{56,PACK_SECTOR*9},{32,0x41414141}};
    for (unsigned i=0; i<sizeof bad/sizeof *bad; i++) {
        be(file+bad[i].at,bad[i].value);
        seal(file);
        assert(pack_open(&p,from_file,NULL,size,index) == PACK_FORMAT);
        memcpy(file,good,PACK_SECTOR);
    }
    assert(pack_open(&p,from_file,NULL,size-1,index) == PACK_FORMAT);
    assert(pack_open(&p,from_file,NULL,size-PACK_SECTOR,index) == PACK_FORMAT);
    assert(pack_open(&p,from_file,NULL,0,index) == PACK_FORMAT);

    /* Retry, then a transition that fails for good keeps the old scene */
    fail = 1; corrupt = 1;
    assert(pack_open(&p,from_file,NULL,size,index) == PACK_OK && p.retries == 2);
    struct scene s = {.slot = {a,b}, .capacity = SLOT, .live = -1};
    corrupt = 1;
    assert(scene_load(&s,&p,"AAAA") == PACK_OK && s.live == 0 && p.retries == 3);
    uint32_t old = pack_crc(0,a,SLOT);
    corrupt = PACK_TRIES;
    assert(scene_load(&s,&p,"BBBB") == PACK_DATA && s.live == 0 && s.size == 5 && pack_crc(0,a,SLOT) == old);
    fail = PACK_TRIES;
    assert(scene_load(&s,&p,"BBBB") == PACK_IO && s.live == 0 && pack_crc(0,a,SLOT) == old);
    assert(scene_load(&s,&p,"BBBB") == PACK_OK && s.live == 1 && pack_crc(0,a,SLOT) == old);
    assert(scene_load(&s,&p,"CCCC") == PACK_OK && s.live == 0 && s.size == SLOT);
    free(index); free(a); free(b); free(good); free(file);
    puts("pack ok");
}
