/* Loads a private replay from CD, runs the movement slice on the master SH-2 and compares every pass.
   Results stay in `result`, read from emulator memory by tools/slice.py. */
#include <janus.h>
#include <string.h>
#include "../common/pack.h"
#include "../common/disc.h"
#include "snapshot.h"

enum { SLOT = 256*1024, TABLES = 1536+8448, RECORD = 128, PASS_BASE = 65536, RUNS = 3 };
struct result {
    uint32_t magic, pal, done, status, load_us, retries, recovered, pads;
    struct run { uint32_t passes, exact, first_bad, worst_us, total_us, digest; } run[RUNS];
} volatile result __attribute__((aligned(16)));

/* Both scene slots are static, so the linker map shows the peak of a transition. */
static uint8_t slots[2][SLOT] __attribute__((aligned(16), section(".lwram.bss.slots")));
static uint8_t tables[(TABLES+PACK_SECTOR-1)/PACK_SECTOR*PACK_SECTOR] __attribute__((aligned(16)));
static uint8_t directory[PACK_SECTOR] __attribute__((aligned(16)));
static uint8_t snapshot[65536] __attribute__((aligned(16)));
static struct world world;
static unsigned damage;

static int read_disc(void *context, uint32_t sector, uint32_t count, void *to)
{
    int status = disc_read(*(uint32_t *)context + sector, count, to);
    cpu_cache_purge();
    if (damage) { damage--; ((uint8_t *)to)[0] ^= 1; }
    return status;
}

static void sample(void *unused)
{
    (void)unused;
    smpc_peripheral_intback_issue();
}

/* Same bit order as the Mega Drive pad byte at FFC13C: Start A C B Right Left Down Up */
static uint8_t pad(uint8_t port)
{
    smpc_peripheral_digital_t d = {0};
    smpc_peripheral_digital_port(port, &d);
    if (!d.connected) return 0;
    return d.pressed.button.start << 7 | d.pressed.button.a << 6 | d.pressed.button.c << 5 | d.pressed.button.b << 4
        | d.pressed.button.right << 3 | d.pressed.button.left << 2 | d.pressed.button.down << 1 | d.pressed.button.up;
}

static uint32_t replay(const struct scene *scene, const struct tables *t, volatile struct run *out)
{
    const uint8_t *data = scene->slot[scene->live];
    uint32_t passes = (scene->size - PASS_BASE) / RECORD, exact = 0, total = 0, worst = 0, crc = 0;
    /* The map lives in the checkpoint. Keep it in the faster bank. */
    memcpy(snapshot, data, sizeof snapshot);
    if (!snapshot_world(&world, snapshot)) return 0;
    world.level.down = tables + 1536;
    world.level.across = tables + 1536 + 4096;
    world.level.angles = tables + 1536 + 8192;
    out->first_bad = 0xffffffff;
    for (uint32_t i = 0; i < passes; i++) {
        const uint8_t *r = data + PASS_BASE + RECORD * i;
        struct input in = {.pad = {r[0], r[1]}, .demo = r[2]};
        for (int k = 0; k < 4; k++) in.wrap[k/2][k%2] = r[4+2*k] << 8 | r[5+2*k];
        for (int s = 0; s < 2; s++) {
            const uint8_t *p = r + 12 + 16*s;
            struct body *b = &world.body[s];
            b->anim = p[0]; b->frame = p[1] << 8 | p[2]; b->w = p[3]; b->h = p[4];
            b->items = p[5]; b->hidden = p[6]; b->flip = p[7]; b->character = p[8];
        }
        cpu_perf_t perf;
        cpu_perf_clear(&perf);
        cpu_perf_start(&perf);
        motion_step(&world, t, &in);
        cpu_perf_stop(&perf);
        uint32_t us = cpu_perf_us_get(&perf);
        total += us;
        if (us > worst) worst = us;
        uint8_t got[DIGEST];
        snapshot_digest(got, &world);
        crc = pack_crc(crc, got, DIGEST);
        if (!world.unported && !memcmp(got, r + 48, DIGEST)) exact++;
        else if (out->first_bad == 0xffffffff) out->first_bad = i;
    }
    out->passes = passes;
    out->exact = exact;
    out->total_us = total;
    out->worst_us = worst;
    out->digest = crc;
    return passes;
}

void user_init(void)
{
    smpc_peripheral_init();
    vdp_sync_vblank_out_set(sample, NULL);
    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
    vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1fffe), RGB1555(1, 2, 4, 9));
    vdp2_tvmd_display_set();
}

void main(void)
{
    static struct pack pack;
    static uint32_t start;
    uint32_t bytes;
    struct scene scene = {.slot = {slots[0], slots[1]}, .capacity = SLOT, .live = -1};
    static const char runs[RUNS][5] = {"RUN0", "RUN1", "RUN2"};
    struct tables t;
    cpu_perf_t perf;
    result.magic = 0x4B43534C;
    result.pal = *(volatile uint16_t *)VDP2(TVSTAT) & 1;
    disc_init();
    cpu_perf_init();
    dbgio_init();
    dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
    dbgio_dev_font_load();
    enum pack_status status = PACK_IO;
    cpu_perf_clear(&perf);
    cpu_perf_start(&perf);
    if (!disc_find("SLICE.PAK", &start, &bytes)) {
        status = pack_open(&pack, read_disc, &start, bytes, directory);
        if (!status) status = pack_load(&pack, "TABL", tables, sizeof tables, NULL);
        if (!status) status = scene_load(&scene, &pack, runs[0]);
    }
    cpu_perf_stop(&perf);
    result.load_us = cpu_perf_us_get(&perf);
    motion_tables(&t, tables);
    for (int i = 0; !status; ) {
        replay(&scene, &t, &result.run[i]);
        if (++i == RUNS) break;
        status = scene_load(&scene, &pack, runs[i]);
    }
    if (!status) {
        /* A transition whose reads all arrive damaged must leave the live scene playable. */
        struct run again;
        int live = scene.live;
        damage = PACK_TRIES;
        bool refused = scene_load(&scene, &pack, runs[0]) == PACK_DATA && scene.live == live;
        replay(&scene, &t, &again);
        bool kept = again.digest == result.run[RUNS-1].digest;
        damage = 1;
        bool reloaded = scene_load(&scene, &pack, runs[0]) == PACK_OK && scene.live != live;
        replay(&scene, &t, &again);
        result.recovered = refused && kept && reloaded && again.digest == result.run[0].digest;
    }
    result.status = status;
    result.retries = pack.retries;
    result.done = 1;
    for (;;) {
        smpc_peripheral_process();
        uint8_t one = pad(1), two = pad(2);
        result.pads |= one << 8 | two;
        dbgio_printf("\x1b[5;7HKC    /    MOVEMENT SLICE\x1b[8;7HPASSES %u EXACT %u   \x1b[10;7HWORST %u US  LOAD %u US   "
            "\x1b[12;7HPACK %u  RECOVERED %u   \x1b[15;7HPAD 1 %02X  PAD 2 %02X \x1b[18;7HRUN 2 %u  RUN 3 %u\x1b[20;7HDISC %u %u %u  FIRST %u %04X %04X", (unsigned)result.run[0].passes, (unsigned)result.run[0].exact,
            (unsigned)result.run[0].worst_us, (unsigned)result.load_us, (unsigned)status, (unsigned)result.recovered, one, two,
            (unsigned)result.run[1].exact, (unsigned)result.run[2].exact, (unsigned)disc_faults.faults, (unsigned)disc_faults.waits, (unsigned)disc_faults.late,
            disc_faults.first.step, disc_faults.first.answer, disc_faults.first.flags);
        dbgio_flush();
        /* Mirror for emulators that dump video memory only */
        for (unsigned i = 0; i < sizeof result / 2; i++)
            ((volatile uint16_t *)VDP2_VRAM_ADDR(3, 0x1F000))[i] = ((volatile uint16_t *)&result)[i];
        vdp2_sync();
        vdp2_sync_wait();
    }
}
