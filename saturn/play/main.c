/* The game's own code with live pads, picture and sound: one act, from a state saved after its title card. tools/play.py makes the data.
   A pad log on the disc replaces the pads and is then compared with the host. */
#include <janus.h>
#include <string.h>
#include "../common/pack.h"
#include "../common/music.h"
#include "../common/disc.h"
#include "../engine/game.h"
#include "../engine/picture.h"

#define SECTORS(n) (((n) + PACK_SECTOR - 1) / PACK_SECTOR * PACK_SECTOR)
#define ALIGNED __attribute__((aligned(16)))
enum { OPENING = 65536 + 65536 + 256 + 512, PICTURES = 704 * 1024 };
struct test { uint32_t passes, crc; uint8_t pad[][2]; };
struct result { uint32_t magic, pal, done, status, passes, crc, worst_us, worst_at, fields, unfinished, outside, lost, lost_count, unknown, no_art, loads,
                starts, sounds, songs, pads, late; } volatile result ALIGNED;

static uint8_t pictures[PICTURES] __attribute__((aligned(16), section(".lwram.bss.pictures")));     /* also the buffer while loading */
static uint8_t opening[SECTORS(OPENING)] __attribute__((aligned(16), section(".lwram.bss.opening")));
static uint8_t song[96 * 1024] __attribute__((aligned(16), section(".lwram.bss.song")));
static uint8_t directory[PACK_SECTOR] ALIGNED, arts[SECTORS(20480)] ALIGNED, layout[PACK_SECTOR] ALIGNED, test[SECTORS(16384)] ALIGNED,
               effect[SECTORS(32768)] ALIGNED;
static struct music music;
static struct effects effects;
static volatile uint32_t fields;
static volatile uint8_t asked[16];
static volatile unsigned asked_in, asked_out;
static volatile int quiet = 1;

static int read_disc(void *context, uint32_t sector, uint32_t count, void *to)
{
    int status = disc_read(*(uint32_t *)context + sector, count, to);
    cpu_cache_purge();
    return status;
}

void game_list(u32 a, u32 v) { picture_list(a, v); }
/* Only for game_run, which this program does not use yet (E6). */
int game_ready(void) { return 1; }
void game_frame(void) {}

/* The one song loaded is this zone's. shortcut: other songs are ignored, they come with loading per zone (E6). */
void game_sound(int number)
{
    result.sounds++;
    if (number < EFFECT_FIRST) result.songs = result.songs << 8 | number;
    else if (asked_in - asked_out < sizeof asked) asked[asked_in++ % sizeof asked] = number;
}

/* In vertical blank, so that a long pass does not slow the music. */
static void field(void *unused)
{
    (void)unused;
    fields++;
    if (quiet) return;
    while (asked_out != asked_in) effects_play(&effects, asked[asked_out++ % sizeof asked]);
    music_update(&music);
    effects_update(&effects);
}

static void sample(void *unused) { (void)unused; smpc_peripheral_intback_issue(); }

/* Same bit order as the pad bytes at FFC13C: Start A C B Right Left Down Up */
static uint8_t pad(uint8_t port)
{
    smpc_peripheral_digital_t d = {0};
    smpc_peripheral_digital_port(port, &d);
    if (!d.connected) return 0;
    return d.pressed.button.start << 7 | d.pressed.button.a << 6 | d.pressed.button.c << 5 | d.pressed.button.b << 4
        | d.pressed.button.right << 3 | d.pressed.button.left << 2 | d.pressed.button.down << 1 | d.pressed.button.up;
}

static int load(struct pack *pack)
{
    uint32_t size = 0, song_size = 0;
    int status = pack_load(pack, "OPEN", opening, sizeof opening, NULL);
    if (!status) status = pack_load(pack, "ARTS", arts, sizeof arts, NULL);
    if (!status) status = pack_load(pack, "LAYO", layout, sizeof layout, NULL);
    if (!status) status = pack_load(pack, "FX_D", effect, sizeof effect, NULL);
    if (!status) status = pack_load(pack, "NOTE", song, sizeof song, &song_size);
    if (!status) status = pack_load(pack, "WAVE", pictures, sizeof pictures, &size);
    if (!status && size > EFFECT_RAM) status = PACK_SPACE;
    if (!status) music_start(&music, pictures, size, song, song_size, result.pal);
    if (!status) status = pack_load(pack, "FX_W", pictures, sizeof pictures, &size);
    if (!status) effects_start(&effects, pictures, size, effect, result.pal);
    if (!status) status = pack_load(pack, "STAY", pictures, sizeof pictures, &size);
    if (!status) picture_start((const struct layout *)layout, (const struct art *)arts, pictures, size, pictures);
    if (!status) status = pack_load(pack, "PICS", pictures, sizeof pictures, NULL);
    return status;
}

static void start(void)
{
    const uint16_t *cells = (const uint16_t *)(opening + 65536), *colours = cells + 32768, *scroll = colours + 64;
    memcpy(game_ram, opening, 65536);
    for (int a = 0; a < 32768; a++) video_put(VIDEO_TILES, 2 * a, cells[a]);
    for (int a = 0; a < 64; a++) { video_put(VIDEO_COLOURS, 2 * a, colours[a]); video_put(VIDEO_SCROLL, 2 * a, scroll[a]); }
    memcpy(game_colours, scroll + 64, sizeof game_colours);
    game_left = 0;
    result.starts++;
}

static void mirror(void)    /* for emulators that dump video memory only */
{
    for (unsigned i = 0; i < sizeof result / 2; i++)
        ((volatile uint16_t *)VDP2_VRAM_ADDR(3, 0x1F000))[i] = ((volatile uint16_t *)&result)[i];
}

/* For a photo: after a failed load, or with L, R and Start. Ends the game. */
static void report(void)
{
    quiet = 1;
    music_mute(1);
    vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NONE);
    vdp2_vram_cycp_clear();
    *(volatile uint16_t *)0x25C00000 = 0x8000;          /* no sprites */
    vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1FFFE), RGB1555(1, 2, 4, 9));
    dbgio_init();
    dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
    dbgio_dev_font_load();
    for (;;) {
        smpc_peripheral_process();
        dbgio_printf("\x1b[4;5HKC PLAY REPORT  %s\x1b[7;5HSTATUS %u  %s\x1b[9;5HPASSES %u  LATE %u\x1b[11;5HWORST %u US AT %u"
            "\x1b[13;5HUNFINISHED %u  OUTSIDE %u\x1b[15;5HLOST %X TIMES %u\x1b[17;5HLIST %u  ART %u  LOADS %u\x1b[19;5HDISC FAULTS %u WAITS %u\x1b[22;5HPAD 1 %02X  PAD 2 %02X ",
            result.pal ? "PAL" : "NTSC", (unsigned)result.status, result.status ? "DID NOT LOAD" : "OK", (unsigned)result.passes, (unsigned)result.late,
            (unsigned)result.worst_us, (unsigned)result.worst_at, (unsigned)result.unfinished, (unsigned)result.outside, (unsigned)result.lost,
            (unsigned)result.lost_count, (unsigned)result.unknown, (unsigned)result.no_art, (unsigned)result.loads,
            (unsigned)disc_faults.faults, (unsigned)disc_faults.waits, pad(1), pad(2));
        dbgio_flush();
        mirror();
        vdp2_sync();
        vdp2_sync_wait();
    }
}

static int leaving(void)
{
    smpc_peripheral_digital_t d = {0};
    smpc_peripheral_digital_port(1, &d);
    return d.connected && d.pressed.button.l && d.pressed.button.r && d.pressed.button.start;
}

void user_init(void)
{
    smpc_peripheral_init();
    vdp_sync_vblank_out_set(sample, NULL);
    vdp_sync_vblank_in_set(field, NULL);
    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
    vdp2_cram_mode_set(VDP2_CRAM_MODE_1);
    vdp2_vram_control_set(&(vdp2_vram_ctl_t){.vram_mode = VDP2_VRAM_CTL_MODE_PART_BANK_BOTH});
    vdp2_tvmd_display_set();
}

void main(void)
{
    static struct pack pack;
    static uint32_t fad;
    uint32_t bytes;
    const struct test *log = NULL;
    result.magic = 0x4B43504C;
    result.pal = *(volatile uint16_t *)VDP2(TVSTAT) & 1;
    result.status = PACK_IO;
    disc_init();
    cpu_perf_init();
    music_init();
    if (!disc_find("PLAY.PAK", &fad, &bytes)) {
        result.status = pack_open(&pack, read_disc, &fad, bytes, directory);
        if (!result.status) result.status = load(&pack);
        if (!result.status && !pack_load(&pack, "TEST", test, sizeof test, NULL)) log = (const struct test *)test;
    }
    if (result.status) report();
    start();
    quiet = 0;
    fields = 0;
    int paused = 0, before = 0;
    uint32_t passes = 0, crc = 0, last = 0;
    for (;;) {
        vdp2_tvmd_vblank_in_next_wait(1);
        if (log && passes == log->passes) { quiet = 1; result.crc = crc; result.done = 1; mirror(); continue; }
        if (passes && !paused && (!log || passes & 63)) result.late += fields - last - 1;       /* fields that showed the picture before again, without the test's own time */
        last = fields;
        cpu_perf_t perf;
        cpu_perf_clear(&perf);
        cpu_perf_start(&perf);
        smpc_peripheral_process();
        int one = pad(1), two = pad(2), start_pressed = (one | two) & 128;
        result.pads |= one << 8 | two;
        if (log) one = log->pad[passes][0], two = log->pad[passes][1];
        else {
            if (leaving()) report();
            if (start_pressed && !before) { paused = !paused; quiet = paused; music_mute(paused); }     /* the original's pause waits for its interrupts */
            before = start_pressed;
            if (paused) continue;
        }
        game_held[0] = one & 127;
        game_held[1] = two & 127;
        if (passes && !(*(volatile uint16_t *)0x25D00010 & 2)) result.unfinished++;
        game_interrupt();
        picture_planes();
        if (!(*(volatile uint16_t *)VDP2(TVSTAT) & 8)) result.outside++;
        game_players();
        game_objects();
        if (game_left) start();                     /* shortcut: the act begins again, the next act comes with E6 */
        picture_sprites();
        cpu_perf_stop(&perf);
        uint32_t us = cpu_perf_us_get(&perf);
        if (us > result.worst_us) { result.worst_us = us; result.worst_at = passes; }
        passes++;
        if (log && !(passes & 63)) { game_ram[0xffd1] &= 0x7f; crc = pack_crc(crc, game_ram + STACK, 65536 - STACK); }
        result.passes = passes;
        result.fields = fields;
        result.lost = game_lost;
        result.lost_count = game_lost_count;
        result.unknown = picture_unknown;
        result.no_art = picture_no_art;
        result.loads = picture_loads;
        mirror();
    }
}
