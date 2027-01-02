#include "pack.h"
#include <stddef.h>

static uint32_t word(const uint8_t *p) { return (uint32_t)p[0]<<24 | p[1]<<16 | p[2]<<8 | p[3]; }
static uint32_t sectors(uint32_t bytes) { return bytes/PACK_SECTOR + (bytes%PACK_SECTOR != 0); }

uint32_t pack_crc(uint32_t crc, const void *data, uint32_t size) {
    static uint32_t table[256];
    if (!table[1]) for (uint32_t i=0; i<256; i++) {
        uint32_t c = i;
        for (int k=0; k<8; k++) c = c>>1 ^ (c&1 ? 0xedb88320u : 0);
        table[i] = c;
    }
    const uint8_t *p = data;
    for (crc = ~crc; size--; ) crc = table[(crc ^ *p++) & 255] ^ crc>>8;
    return ~crc;
}
/* Index: "KCP1", entry count, sectors in the file, CRC of the other bytes of its sectors, then 16-byte entries
   {id, first sector, bytes, CRC}, in file order without gaps. */
static enum pack_status check(const uint8_t *h, uint32_t file_bytes) {
    uint32_t count = word(h+4), total = word(h+8), next = PACK_HEAD;
    if (word(h) != 0x4b435031 || word(h+12) != pack_crc(pack_crc(0,h,12),h+16,PACK_HEAD*PACK_SECTOR-16)) return PACK_FORMAT;
    if (!count || count > PACK_ENTRIES || total != file_bytes/PACK_SECTOR || file_bytes%PACK_SECTOR) return PACK_FORMAT;
    for (uint32_t i=0; i<count; i++) {
        const uint8_t *e = h+16+16*i;
        uint32_t size = word(e+8);
        if (word(e+4) != next || !size || sectors(size) > total-next) return PACK_FORMAT;
        next += sectors(size);
        for (uint32_t j=0; j<i; j++) if (word(h+16+16*j) == word(e)) return PACK_FORMAT;
    }
    return next == total ? PACK_OK : PACK_FORMAT;
}
enum pack_status pack_open(struct pack *p, pack_read read, void *context, uint32_t file_bytes, void *index) {
    *p = (struct pack){.read = read, .context = context, .index = index};
    if ((uintptr_t)index & 15) return PACK_ALIGN;
    enum pack_status status = PACK_IO;
    if (file_bytes < PACK_HEAD*PACK_SECTOR) return PACK_FORMAT;
    for (int i=0; i<PACK_TRIES; i++) {
        if (i) p->retries++;
        status = read(context,0,PACK_HEAD,index) ? PACK_IO : check(index,file_bytes);
        if (status == PACK_OK) {
            p->count = word(p->index+4);
            break;
        }
    }
    return status;
}
int pack_find(const struct pack *p, const char id[4], uint32_t *sector, uint32_t *size, uint32_t *crc) {
    for (uint32_t i=0; i<p->count; i++) {
        const uint8_t *e = p->index+16+16*i;
        if (word(e) == word((const uint8_t *)id)) return *sector = word(e+4), *size = word(e+8), *crc = word(e+12), 1;
    }
    return 0;
}
enum pack_status pack_load(struct pack *p, const char id[4], void *destination, uint32_t capacity, uint32_t *size) {
    uint32_t first, bytes, crc;
    if (!pack_find(p,id,&first,&bytes,&crc)) return PACK_MISSING;
    uint32_t n = sectors(bytes);
    if ((uintptr_t)destination & 15) return PACK_ALIGN;
    if (n > capacity/PACK_SECTOR) return PACK_SPACE;
    enum pack_status status = PACK_IO;
    for (int i=0; i<PACK_TRIES; i++) {
        if (i) p->retries++;
        status = p->read(p->context,first,n,destination) ? PACK_IO
            : pack_crc(0,destination,bytes) != crc ? PACK_DATA : PACK_OK;
        if (status == PACK_OK) {
            if (size) *size = bytes;
            break;
        }
    }
    return status;
}
enum pack_status scene_load(struct scene *s, struct pack *p, const char id[4]) {
    int next = s->live == 0;
    uint32_t size;
    enum pack_status status = pack_load(p,id,s->slot[next],s->capacity,&size);
    if (status == PACK_OK) s->live = next, s->size = size;
    return status;
}
