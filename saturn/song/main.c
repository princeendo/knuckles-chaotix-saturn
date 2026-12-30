/* Plays every song on the SCSP. Left and right choose a song, up and down a sound effect, A plays it over the song and B stops it.
   Untouched, it moves on 5 seconds after a song ends or repeats. A disc with a TEST entry plays each effect alone instead,
   then the first song with effects over it.
   tools/bank.py makes the data, records it and reads `result`. */
#include <janus.h>
#include <fs/cd/cdfs.h>
#include "../common/pack.h"
#include "../common/music.h"

enum { SLOT = 512*1024, SONGS = 41, REST = 5*60 };
struct result { uint32_t magic, pal, done, status, worst_us, start[SONGS + EFFECT_COUNT]; } volatile result __attribute__((aligned(16)));
static uint8_t waves[SLOT] __attribute__((aligned(16), section(".lwram.bss.waves")));
static uint8_t notes[256*1024] __attribute__((aligned(16)));
static uint8_t directory[PACK_SECTOR] __attribute__((aligned(16)));
static uint8_t effect_test[PACK_SECTOR] __attribute__((aligned(16)));
static uint8_t effect_data[64*1024] __attribute__((aligned(16)));
static volatile uint32_t blanks;
static struct pack pack;
static struct music music;
static struct effects effects;

static int read_disc(void *context, uint32_t sector, uint32_t count, void *to)
{
    int status = cd_block_sectors_read(*(fad_t *)context + sector, to, count * PACK_SECTOR);
    cpu_cache_purge();
    return status;
}

static void blank(void *unused)
{
    (void)unused;
    blanks++;
    smpc_peripheral_intback_issue();
}

/* Buttons that went down since the last call */
static smpc_peripheral_digital_t pressed(void)
{
    static uint16_t before;
    smpc_peripheral_digital_t d = {0};
    smpc_peripheral_process();
    smpc_peripheral_digital_port(1, &d);
    uint16_t now = d.connected ? d.pressed.raw : 0;
    d.pressed.raw = now & ~before;
    before = now;
    return d;
}

/* Waits for the next vertical blank, then runs the players. A late caller catches up. */
static void tick(void)
{
    static uint32_t last;
    cpu_perf_t perf;
    if (blanks - last > 30) last = blanks;      /* after loading */
    while (blanks == last) ;
    last++;
    cpu_perf_clear(&perf);
    cpu_perf_start(&perf);
    if (music.playing) music_update(&music);
    effects_update(&effects);
    cpu_perf_stop(&perf);
    uint32_t us = cpu_perf_us_get(&perf);
    if (us > result.worst_us) result.worst_us = us;
}

static int load_effects(void)
{
    uint32_t bytes;
    int status = pack_load(&pack, "FX_D", effect_data, sizeof effect_data, &bytes);
    if (!status) status = pack_load(&pack, "FX_W", waves, sizeof waves, &bytes);
    if (!status) effects_start(&effects, waves, bytes, effect_data, result.pal);
    return status;
}

static void test_effects(uint32_t wave_bytes, uint32_t note_bytes)
{
    music_stop(&music);
    for (int i = 0; i < EFFECT_COUNT; i++) {
        for (int t = 0; t < 30; t++) tick();
        result.start[SONGS + i] = blanks;
        effects_play(&effects, EFFECT_FIRST + i);
        for (int t = 0; t < 300; t++) tick();
        effects_stop(&effects, EFFECT_FIRST + i);
    }
    result.start[0] = blanks;
    music_start(&music, waves, wave_bytes, notes, note_bytes, result.pal);
    for (int t = 0; t < 60*30; t++) {
        if (t % 20 == 10) effects_play(&effects, EFFECT_FIRST + t / 20 % EFFECT_COUNT);
        tick();
    }
    result.done = 1;
}

static void mirror(void)    /* for emulators that dump video memory only */
{
    for (unsigned i = 0; i < sizeof result / 2; i++)
        ((volatile uint16_t *)VDP2_VRAM_ADDR(3, 0x1F000))[i] = ((volatile uint16_t *)&result)[i];
}

void user_init(void)
{
    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
    vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1fffe), RGB1555(1, 2, 4, 10));
    smpc_peripheral_init();
    vdp_sync_vblank_out_set(blank, NULL);
    vdp2_tvmd_display_set();
}

void main(void)
{
    static fad_t start;
    cdfs_path_entry_t file;
    int song = 0, automatic = 1, effect = EFFECT_FIRST, stale = 1;
    result.magic = 0x4B43534E;
    result.pal = *(volatile uint16_t *)VDP2(TVSTAT) & 1;
    result.status = PACK_IO;
    cpu_perf_init();
    dbgio_init();
    dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
    dbgio_dev_font_load();
    music_init();
    if (!cd_block_init() && !cdfs_path_find("/SONG.PAK", &file)) {
        start = file.starting_fad;
        result.status = pack_open(&pack, read_disc, &start, file.size, directory);
    }
    while (!result.status) {
        static const char hex[] = "0123456789ABCDEF";
        char id[4] = {'W', '_', hex[(song + 1) >> 4], hex[(song + 1) & 15]};
        uint32_t wave_bytes = 0, note_bytes = 0, rest = 0;
        int turn = 0;
        dbgio_printf("\x1b[8;7HKC    /    SONG %c%c\x1b[11;7HLEFT AND RIGHT CHOOSE\x1b[13;7HA PLAYS AND B STOPS\x1b[15;7HEFFECT %c%c  UP AND DOWN", id[2], id[3],
            hex[effect >> 4], hex[effect & 15]);
        dbgio_flush();
        vdp2_sync();
        vdp2_sync_wait();
        result.status = pack_load(&pack, id, waves, sizeof waves, &wave_bytes);
        id[0] = 'N';
        if (!result.status) result.status = pack_load(&pack, id, notes, sizeof notes, &note_bytes);
        if (result.status == PACK_MISSING && song) {        /* a short test disc: start again */
            result.status = PACK_OK;
            song = 0;
            result.done++;
            mirror();
            continue;
        }
        if (result.status) break;
        music_start(&music, waves, wave_bytes, notes, note_bytes, result.pal);
        if (stale) {
            result.status = load_effects();     /* reuses the buffer the song's samples have left */
            if (result.status) break;
        }
        stale = wave_bytes > EFFECT_RAM;        /* this song has overwritten the effects */
        if (pack_load(&pack, "TEST", effect_test, sizeof effect_test, &(uint32_t){0}) == PACK_OK) {
            result.status = pack_load(&pack, "W_01", waves, sizeof waves, &wave_bytes);
            if (result.status) break;
            test_effects(wave_bytes, note_bytes);
            break;
        }
        if (!result.done) result.start[song] = blanks;
        while (!turn) {
            tick();
            smpc_peripheral_digital_t d = pressed();
            turn = d.pressed.button.right - d.pressed.button.left;
            int step = d.pressed.button.up - d.pressed.button.down;
            if (step) {
                effect = EFFECT_FIRST + (effect - EFFECT_FIRST + step + EFFECT_COUNT) % EFFECT_COUNT;
                dbgio_printf("\x1b[15;14H%c%c", hex[effect >> 4], hex[effect & 15]);
                dbgio_flush();
            }
            if (d.pressed.button.a && !stale) effects_play(&effects, effect);
            if (d.pressed.button.b) effects_stop(&effects, effect);
            if (d.pressed.raw) automatic = 0;
            else if (!turn && automatic && (music.loops || !music.playing) && ++rest > REST) turn = 1;
        }
        music_stop(&music);
        song = (song + turn + SONGS) % SONGS;
        if (!song && turn > 0) result.done++;
        mirror();
    }
    mirror();
    for (;;) ;
}
