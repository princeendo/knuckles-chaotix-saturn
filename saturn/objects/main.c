/* Times the object code made by tools/m68c.py on the master SH-2, for docs/porting.md. Each saved state runs one pass of the
   object lists. The CRC of all 64 KiB afterwards must equal the host's. Results are read by tools/objects.py. */
#include <janus.h>
#include <string.h>
#include "../engine/video.c"

enum { STATES = 4, CALLS = 4 };
struct result {
    uint32_t magic, pal, done, missing;
    struct { uint32_t crc, us, part[CALLS]; } run[STATES];
} volatile result __attribute__((aligned(16)));
extern const u8 states[STATES][65536];
struct cpu cpu; M68C_MEMORY
#define ram work_ram
u8 work_ram[65536] __attribute__((aligned(16)));
static u8 colours[512] __attribute__((aligned(4)));

u32 io_read(u32 a, int size) { return a - 0xa15200 < 512 ? size == 1 ? colours[a & 511] : get16(colours + (a & 511)) : 0; }
void io_write(u32 a, u32 v, int size) { if (a - 0xa15200 < 512) { if (size == 1) colours[a & 511] = v; else put16(colours + (a & 511),v); } }
void video_put(int kind, u32 at, u32 value) { (void)kind; (void)at; (void)value; }       /* no picture here */
void video_copy(u32 at, const u8 *from, u32 words) { (void)at; (void)from; (void)words; }
void missing(u32 a) { result.missing = a; }

static uint32_t crc32(const u8 *p, uint32_t n)
{
    uint32_t crc = ~0u;
    while (n--) { crc ^= *p++; for (int i = 0; i < 8; i++) crc = crc >> 1 ^ (crc & 1 ? 0xedb88320u : 0); }
    return ~crc;
}

void user_init(void) { }

void main(void)
{
    static const u32 calls[CALLS] = {0x891d2a, 0x8aab82, 0x880e18, 0x8f4b5c};
    result.magic = 0x4B434F42;
    result.pal = *(volatile uint16_t *)VDP2(TVSTAT) & 1;
    cpu_perf_init();
    for (int s = 0; s < STATES; s++) {
        memcpy(ram, states[s], sizeof ram);
        memset(&cpu, 0, sizeof cpu);
        for (int c = 0; c < CALLS; c++) {
            cpu_perf_t perf;
            cpu.a[7] = 0xff0200;
            cpu_perf_clear(&perf);
            cpu_perf_start(&perf);
            dispatch(calls[c]);
            cpu_perf_stop(&perf);
            result.run[s].part[c] = cpu_perf_us_get(&perf);
            result.run[s].us += result.run[s].part[c];
        }
        result.run[s].crc = crc32(ram, sizeof ram);
    }
    result.done = 1;
    for (;;) {
        for (unsigned i = 0; i < sizeof result / 2; i++)
            ((volatile uint16_t *)VDP2_VRAM_ADDR(3, 0x1F000))[i] = ((volatile uint16_t *)&result)[i];
        vdp2_sync();
        vdp2_sync_wait();
    }
}
