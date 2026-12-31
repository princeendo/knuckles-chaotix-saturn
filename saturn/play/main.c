/* The game's own main loop with live pads, picture and sound: zone 0 and the World Entrance, loaded from the disc. tools/play.py makes the data.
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
enum { PICTURES = 704 * 1024, PAGE = 4096 };
struct test { uint32_t passes, crc; uint8_t pad[][2]; };
struct result { uint32_t magic, pal, done, status, passes, crc, worst_us, worst_at, fields, unfinished, outside, lost, lost_count, unknown, no_art, loads,
                starts, sounds, songs, pads, late; } volatile result ALIGNED;

static uint8_t pictures[PICTURES] __attribute__((aligned(16), section(".lwram.bss.pictures")));     /* also the buffer while loading */
static uint8_t song[96 * 1024] __attribute__((aligned(16), section(".lwram.bss.song")));
#define LOW __attribute__((aligned(16), section(".lwram.bss.small")))
static uint8_t directory[PACK_SECTOR] LOW, arts[SECTORS(20480)] LOW, layout[PACK_SECTOR] LOW, test[SECTORS(65536)] LOW, effect[SECTORS(32768)] LOW;
static struct layout hidden;                /* no 32X pictures, while they are not loaded */
static int loading, wanted, playing = -1;   /* songs */
static const struct test *log;
static struct pack pack;
static struct music music;
static struct effects effects;
static volatile uint32_t fields;
static volatile uint8_t asked[16];
static volatile unsigned asked_in, asked_out;
static volatile int quiet = 1;

static void report(void);

static int read_disc(void *context, uint32_t sector, uint32_t count, void *to)
{
    int status = disc_read(*(uint32_t *)context + sector, count, to);
    cpu_cache_purge();
    return status;
}

void game_list(u32 a, u32 v) { picture_list(a, v); }
/* shortcut: a song starts once the stage is loaded, and short ones within a stage are left out (S). */
void game_sound(int number)
{
    result.sounds++;
    if (number < EFFECT_FIRST) { result.songs = result.songs << 8 | number; if (loading) wanted = number; }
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

static int get(const char *name, int number, void *to, uint32_t space, uint32_t *size)
{
    char id[5] = {name[0], name[1], name[2], name[3], 0};
    if (number >= 0) { id[2] = "0123456789ABCDEF"[number >> 4]; id[3] = "0123456789ABCDEF"[number & 15]; }
    return pack_load(&pack, id, to, space, size);
}

static void need(int status) { if (status) { result.status = status; report(); } }

/* Before a mode starts: the game's data that only its loading reads goes where the pictures were. */
void game_enter(void)
{
    uint32_t size;
    quiet = 1;
    music_mute(1);
    game_zone0();
    loading = 1;
    result.starts++;
    hidden = *(const struct layout *)layout;
    hidden.count = 0;
    picture_art(&hidden, (const struct art *)arts, NULL, 0);
    need(get("LOAD", -1, pictures, sizeof pictures, &size));
    const uint32_t *page = (const uint32_t *)pictures;              /* how many, their numbers, then from 4 KB on the pages */
    for (uint32_t i = 0; i < page[0]; i++) game_page[page[1 + i]] = pictures + PAGE * (i + 1);
}

/* The game has unpacked its stage. The title card stands still for this. */
static void loaded(void)
{
    uint32_t size, notes;
    int zone = game_ram[0xdff3], known = 0;
    const uint32_t *page = (const uint32_t *)pictures;
    for (uint32_t i = 0; i < page[0]; i++) game_page[page[1 + i]] = NULL;
    if (wanted != playing) {
        known = !get("W_00", wanted, pictures, sizeof pictures, &size);
        if (known) {
            need(get("N_00", wanted, song, sizeof song, &notes));
            music_start(&music, pictures, size, song, notes, result.pal);
            playing = wanted;
        }
    } else known = 1;
    need(get("A_00", zone, arts, sizeof arts, NULL));
    need(get("L_00", zone, layout, sizeof layout, NULL));
    need(get("S_00", zone, pictures, sizeof pictures, &size));
    picture_art((const struct layout *)layout, (const struct art *)arts, pictures, size);
    need(get("P_00", zone, pictures, sizeof pictures, NULL));
    if (known) music_mute(0);
    asked_out = asked_in;
    quiet = 0;
    loading = 0;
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

static cpu_perf_t perf;
static uint32_t last;

/* The game has made a picture and its display list. */
void game_frame(void)
{
    static uint32_t frame, crc;
    uint32_t handler = (uint32_t)game_ram[0xc033] << 16 | game_ram[0xc034] << 8 | game_ram[0xc035];
    int fresh = loading && (handler == CARD || handler == PLAY);
    if (fresh) loaded();
    picture_sprites();
    cpu_perf_stop(&perf);
    uint32_t us = cpu_perf_us_get(&perf), test_time = log && !(frame & 63);
    if (handler == PLAY && !fresh && !test_time && us > result.worst_us) { result.worst_us = us; result.worst_at = frame; }
    if (test_time && frame) crc = pack_crc(crc, game_ram + STACK, 65536 - STACK);
    result.passes = frame;
    result.fields = fields;
    result.lost = game_lost;
    result.lost_count = game_lost_count;
    result.unknown = picture_unknown;
    result.no_art = picture_no_art;
    result.loads = picture_loads;
    if (log && frame == log->passes) { quiet = 1; result.crc = crc; result.done = 1; for (;;) { mirror(); vdp2_tvmd_vblank_in_next_wait(1); } }
    mirror();
    if (handler == PLAY && !fresh && !test_time) result.late += fields - last;      /* fields that showed the picture before again */
    vdp2_tvmd_vblank_in_next_wait(1);
    last = fields;
    cpu_perf_clear(&perf);
    cpu_perf_start(&perf);
    smpc_peripheral_process();
    int one = pad(1), two = pad(2);
    result.pads |= one << 8 | two;
    if (leaving()) report();
    game_held[0] = log ? log->pad[frame][0] : one;
    game_held[1] = log ? log->pad[frame][1] : two;
    if (frame && !(*(volatile uint16_t *)0x25D00010 & 2)) result.unfinished++;
    frame++;
}

void game_planes(void)
{
    picture_planes();
    if (!(*(volatile uint16_t *)VDP2(TVSTAT) & 8)) result.outside++;
}

void main(void)
{
    static uint32_t fad;
    uint32_t bytes, size = 0;
    result.magic = 0x4B43504C;
    result.pal = *(volatile uint16_t *)VDP2(TVSTAT) & 1;
    result.status = PACK_IO;
    disc_init();
    cpu_perf_init();
    music_init();
    if (disc_find("PLAY.PAK", &fad, &bytes)) report();
    need(pack_open(&pack, read_disc, &fad, bytes, directory));
    result.status = 0;
    if (!get("TEST", -1, test, sizeof test, NULL)) log = (const struct test *)test;
    need(get("FX_D", -1, effect, sizeof effect, NULL));
    need(get("FX_W", -1, pictures, sizeof pictures, &size));
    effects_start(&effects, pictures, size, effect, result.pal);
    need(get("L_00", 0, layout, sizeof layout, NULL));
    hidden = *(const struct layout *)layout;
    picture_start(&hidden, (const struct art *)arts, NULL, 0, pictures);
    game_new(0x18, 0, 1);
    game_run();
}
