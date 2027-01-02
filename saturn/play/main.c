/* The game's own main loop with live pads, picture and sound: all stages and the World Entrance, loaded from the disc. tools/play.py makes the data.
   A pad log on the disc replaces the pads and is then compared with the host. */
#include <janus.h>
#include <string.h>
#include "../common/pack.h"
#include "../common/music.h"
#include "../common/disc.h"
#include "../common/pad.h"
#include "../common/swap.h"
#include "../engine/game.h"
#include "../engine/picture.h"

#define SECTORS(n) (((n) + PACK_SECTOR - 1) / PACK_SECTOR * PACK_SECTOR)
#define ALIGNED __attribute__((aligned(16)))
enum { SPARE = 3360 * 12 };                /* 12 ms of the timer at clock/8 */
enum { PICTURES = 704 * 1024, PAGE = 2048, LIST = 2048, PAGES = 124, MORE = 16, BLOCK = 150 * 1024,
       BONUS_PAGES = 104 * 1024, BONUS_CODE = BONUS_PAGES + 68 * 1024 };
struct test { uint32_t passes, crc; uint8_t zone, act, who[2]; uint16_t goal[2]; uint8_t pad[][2]; };
struct result { uint32_t magic, pal, done, status, passes, crc, worst_us, worst_at, fields, unfinished, outside, lost, lost_count, unknown, no_art, loads,
                starts, sounds, songs, pads, late, wanted, streamed, song_wait, song_dropped; } volatile result ALIGNED;

static uint8_t pictures[PICTURES] __attribute__((aligned(16), section(".lwram.bss.pictures")));     /* also the buffer while loading */
static uint8_t song[90 * 1024] __attribute__((aligned(16), section(".lwram.bss.song")));
#define LOW __attribute__((aligned(16), section(".lwram.bss.small")))
static uint8_t zone_code[BLOCK] __attribute__((aligned(2048), used));                /* what only this zone runs, at the address it is linked for */
static uint8_t zone_pages[LIST + PAGES * PAGE] ALIGNED, more_pages[LIST + MORE * PAGE] LOW;    /* what does not fit goes to the slower memory */
static uint8_t rows[10240] LOW, cast_rows[2][4096] LOW;                               /* pictures of the zone and the two characters */
static struct art arts[1024] LOW;
static uint8_t directory[PACK_HEAD * PACK_SECTOR] LOW, layout[PACK_SECTOR] LOW, test[SECTORS(24576)] LOW, effect[SECTORS(28672)] LOW;
static struct layout hidden;                /* no 32X pictures, while they are not loaded */
static int loading, wanted, playing = -1;   /* loading: 1 before a title card, 2 after the bonus stage. Songs */
static cpu_perf_t perf;
static uint32_t frame, crc;                 /* passes, and a CRC over every 64th memory */
static uint32_t last;                       /* field and time a pass began at */
static uint16_t began;
static uint8_t sector[PACK_SECTOR] LOW;
static struct { int part, tries, silent, started; uint32_t asked, at, first[2], bytes[2], crc[2], sum; } stream;     /* part: 0 nothing, 1 to begin, 2 notes, 3 samples */
static int here = -1, cast[2] = {-1, -1}, count[3];     /* zone, characters, their pictures */
static uint32_t place[2];                               /* where the characters' pictures lie in pictures */
static uint32_t heads[SECTORS(168) / 4] LOW;     /* how much of a song's samples must be there when it starts */
static uint32_t notes;                      /* bytes of the song in memory */
static const struct test *log;
static uint32_t pads;                       /* passes the log has buttons for, none are held after that */
static struct pack pack;
const uint8_t *game_page[0x300];
const struct block *game_block;
static struct music music;
static struct effects effects;
static volatile uint32_t fields;
static volatile uint8_t asked[16];
static volatile unsigned asked_in, asked_out;
static volatile int quiet = 1, paused;

#define RARE __attribute__((noinline, section(".lwram.text.loading")))      /* what only runs while the disc is read: high work RAM is full */
RARE static void report(void), gather(void);

static int read_disc(void *context, uint32_t sector, uint32_t count, void *to)
{
    int status = disc_read(*(uint32_t *)context + sector, count, to);
    cpu_cache_purge();
    return status;
}

void game_list(u32 a, u32 v) { picture_list(a, v); }
static void ask_song(void)
{
    memset(&stream, 0, sizeof stream);
    stream.part = 1;
    stream.asked = fields;
}

/* Every song comes from the disc while the game goes on. It starts when enough is there, after some 0.3 to 1.2 seconds. */
void game_sound(int number)
{
    result.sounds++;
    if (number < EFFECT_FIRST) { 
        result.songs = result.songs << 8 | number;
        wanted = number;
        if (stream.part) result.song_dropped++;
        ask_song();
    }
    else if (asked_in - asked_out < sizeof asked) asked[asked_in++ % sizeof asked] = number;
}

/* In vertical blank, so that a long pass does not slow the music. */
static void field(void *unused)
{
    (void)unused;
    fields++;
    if (quiet || paused) return;
    while (asked_out != asked_in) effects_play(&effects, asked[asked_out++ % sizeof asked]);
    music_update(&music);
    effects_update(&effects);
}

void game_pause(int on) { paused = on; music_mute(on); }

static void sample(void *unused) { (void)unused; smpc_peripheral_intback_issue(); }

static int get(const char *name, int number, void *to, uint32_t space, uint32_t *size)
{
    char id[5] = {name[0], name[1], name[2], name[3], 0};
    if (number >= 0) { id[2] = "0123456789ABCDEF"[number >> 4]; id[3] = "0123456789ABCDEF"[number & 15]; }
    return pack_load(&pack, id, to, space, size);
}

static void start_song(void)
{
    result.streamed++;
    if (fields - stream.asked > result.song_wait) result.song_wait = fields - stream.asked;
    quiet = 1;
    music_start(&music, NULL, 0, song, notes, result.pal);
    quiet = 0;
}

/* Once per pass. Notes first, then the samples straight to sound memory. After three failures the song stays out. */
static void song_part(void)
{
    if (!stream.part) return;
    if (stream.part == 1) {
        char w[5] = {'W', '_', "0123456789ABCDEF"[wanted >> 4], "0123456789ABCDEF"[wanted & 15]}, n[5] = {'N', '_', w[2], w[3]};
        int again = playing == wanted;
        quiet = 1;
        music_stop(&music);
        quiet = 0;
        if (again) { stream.part = 0; start_song(); return; }
        playing = -1;
        stream.part = stream.started = 0;
        if (stream.tries++ == 3 || !pack_find(&pack, n, stream.first, stream.bytes, stream.crc)
            || !pack_find(&pack, w, stream.first + 1, stream.bytes + 1, stream.crc + 1) || stream.bytes[0] > sizeof song || stream.bytes[1] > EFFECT_RAM) return;
        stream.part = 1;
        if (!disc_begin(*(uint32_t *)pack.context + stream.first[0], SECTORS(stream.bytes[0]) / PACK_SECTOR)) return;
        stream.part = 2;
        stream.at = stream.sum = stream.silent = 0;
        return;
    }
    /* One sector takes 2.7 ms. More than one only in the time a pass leaves. The timer wraps after 19 ms, so the fields count too. */
    for (int i = 0; i < 6; i++) {
        if (i && (fields != last || (uint16_t)(cpu_frt_count_get() - began) > SPARE)) return;
        int k = stream.part - 2, came = disc_next(sector);
        if (came < 0 || (!came && stream.silent++ > 300)) { stream.part = 1; return; }
        if (!came) return;
        stream.silent = 0;
        uint32_t n = stream.bytes[k] - stream.at;
        if (n > PACK_SECTOR) n = PACK_SECTOR;
        stream.sum = pack_crc(stream.sum, sector, n);
        if (k) music_copy(stream.at, sector, n); else memcpy(song + stream.at, sector, n);
        stream.at += n;
        if (k && !stream.started && stream.at >= heads[wanted]) {
            stream.started = 1;
            notes = stream.bytes[0];
            start_song();
        }
        if (stream.at < stream.bytes[k]) continue;
        if (stream.sum != stream.crc[k]) { stream.part = 1; return; }
        stream.at = stream.sum = 0;
        if (!k) {
            stream.part = disc_begin(*(uint32_t *)pack.context + stream.first[1], SECTORS(stream.bytes[1]) / PACK_SECTOR) ? 3 : 1;
            return;
        }
        playing = wanted;
        stream.part = 0;
        return;
    }
}

static void need(int status) { if (status) { result.status = status; report(); } }

/* A list of pages: how many, their numbers, then from LIST on the pages. */
static void map(const uint8_t *from, int on)
{
    const uint32_t *page = (const uint32_t *)from;
    for (uint32_t i = 0; i < page[0]; i++) game_page[page[1 + i]] = on ? from + LIST + PAGE * i : NULL;
}

/* The SEGA screen, title and menus: all pictures are unpacked before they show anything. */
static int outside(void)
{
    int mode = game_ram[0xdfdf] & 0x78;
    return mode < 0x10 || mode == 0x28 || mode == 0x40 || mode == 0x48 || mode == 0x60 || mode == 0x68;
}

/* What the disc has for the mode that runs or comes next: a zone, or 0x10 and the mode / 8 for what is not a stage. A demo and a new game take their zone later. */
static int set(void)
{
    static const uint8_t demo[] = {4, 3, 0, 6, 2};          /* as at 0x9275FA */
    int mode = game_ram[0xdfdf] & 0x78, next = game_ram[0xffd0] + 1;
    return mode == 0x18 ? game_ram[0xdff3] : mode == 0x58 ? 6 : mode == 0x38 ? demo[next < 5 ? next : 0] : mode == 0x40 ? 0x11 : 0x10 + mode / 8;      /* the options lie over the title */
}

/* Before a mode starts: the game's data that only its loading reads goes where the pictures were. */
RARE void game_enter(void)
{
    uint32_t size;
    quiet = 1;
    music_mute(1);
    game_keep(-1);
    loading = 1;
    if (stream.part) stream.part = 0, playing = -1;
    result.starts++;
    hidden = *(const struct layout *)layout;
    hidden.count = 0;
    picture_art(&hidden, arts, NULL, 0);
    if (here == 0x10 || outside()) picture_show(0);     /* only an act that ends by itself has closed the picture */
    int zone = set();
    if (zone > 0x10) zone = 0x10;               /* one code for all of them */
    if (zone == 7 && here >= 0x10) zone = 0;    /* which has not the World Entrance's */
    if (zone != 7 && zone != here) {            /* a zone's code and data hold what the World Entrance needs too */
        here = zone;
        game_block = NULL;
        need(get("B_00", zone, zone_code, sizeof zone_code, &size));
        game_block = (const struct block *)zone_code;
        memset(game_page, 0, sizeof game_page);
        need(get("G_00", zone, zone_pages, sizeof zone_pages, &size));
        map(zone_pages, 1);
        need(get("E_00", zone, more_pages, sizeof more_pages, &size));
        map(more_pages, 1);
    }
    cast[0] = cast[1] = -1;
    need(get("O_00", here, pictures, sizeof pictures, &size));
    map(pictures, 1);
}

/* The bonus stage runs inside an act. Its pictures, data and code go below the characters, where the act's pictures were. So what the act
   runs, and the characters, need not be read again after it. */
RARE void game_bonus(int on)
{
    uint32_t size;
    quiet = 1;
    music_mute(1);
    if (stream.part) stream.part = 0, playing = -1;
    hidden = *(const struct layout *)layout;
    hidden.count = 0;
    picture_art(&hidden, arts, NULL, 0);
    if (!on) {
        for (int i = 0; i < 0x300; i++) if (game_page[i] - pictures < PICTURES && game_page[i] >= pictures) game_page[i] = NULL;
        game_block = (const struct block *)zone_code;
        need(get("R_00", here, pictures, place[1], &size));
        map(pictures, 1);
        loading = 2;
        return;
    }
    need(get("A_0B", -1, rows, sizeof rows, &size));
    count[0] = size / sizeof(struct art);
    need(get("L_0B", -1, layout, sizeof layout, NULL));
    need(get("S_0B", -1, pictures, place[1], &size));
    picture_art((const struct layout *)layout, arts, pictures, size);
    gather();
    need(get("P_0B", -1, pictures, BONUS_PAGES, NULL));
    need(get("G_0B", -1, pictures + BONUS_PAGES, BONUS_CODE - BONUS_PAGES, NULL));
    const uint32_t *page = (const uint32_t *)(pictures + BONUS_PAGES);
    for (uint32_t i = 0; i < page[0]; i++) if (!game_page[page[1 + i]]) game_page[page[1 + i]] = pictures + BONUS_PAGES + LIST + PAGE * i;
    need(get("B_0B", -1, pictures + BONUS_CODE, place[1] - BONUS_CODE, NULL));
    game_block = (const struct block *)(pictures + BONUS_CODE);
    music_mute(0);
    quiet = 0;
}

static volatile struct kept kept __attribute__((section(".data.kept")));
/* The special stage is a program of its own, saturn/special. It comes back through main. */
RARE void game_special(const struct special *s)
{
    struct handover *h = HANDOVER;
    uint32_t size;
    quiet = 1;
    music_mute(1);
    vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NONE);
    *(volatile uint16_t *)0x25C00000 = 0x8000;          /* no sprites */
    vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1FFFE), RGB1555(1, 31, 31, 31));
    vdp2_sync();
    vdp2_sync_wait();
    need(get("SPEC", -1, pictures, (uint8_t *)h - pictures, &size));
    struct kept *k = &h->kept;
    k->magic = TO_SPECIAL;
    k->special = *s;
    k->tiles = game_tiles;
    k->frame = frame;
    k->crc = crc;
    memcpy(k->result, (void *)&result, sizeof result);
    memcpy(k->saved, game_saved, sizeof k->saved);
    memcpy(k->colours, game_colours, sizeof k->colours);
    memcpy(k->held, game_held, sizeof game_held);
    memcpy(h->ram, game_ram, sizeof h->ram);
    h->kept_at = (uint32_t)&kept;
    h->kept_bytes = sizeof kept;
    h->ram_at = (uint32_t)game_ram;
    h->ram_bytes = sizeof h->ram;
    h->end[0] = h->end[1] = 0;
    swap_run(pictures, 0);
}

RARE static int returned(void)
{
    if (kept.magic != TO_GAME) return 0;
    game_tiles = kept.tiles;
    frame = kept.frame;
    crc = kept.crc;
    memcpy((void *)&result, (void *)kept.result, sizeof result);
    memcpy(game_saved, (void *)kept.saved, sizeof kept.saved);
    memcpy(game_colours, (void *)kept.colours, sizeof kept.colours);
    memcpy(game_held, (void *)kept.held, sizeof game_held);
    game_back(kept.passed);
    return 1;
}

/* The list of all pictures in memory, sorted by group and number. */
RARE static void gather(void)
{
    int n = 0;
    for (int k = 0; k < 3; k++) for (int i = 0; i < count[k]; i++) {
        struct art a = ((const struct art *)(k ? cast_rows[k - 1] : rows))[i];
        if (!k && a.group < 16 && ((a.group & 7) == cast[0] || (a.group & 7) == cast[1])) continue;
        if (k && a.kind & LOADED) a.texture += place[k - 1];
        int at = n++;
        for (; at && (arts[at - 1].group << 8 | arts[at - 1].number) > (a.group << 8 | a.number); at--) arts[at] = arts[at - 1];
        arts[at] = a;
    }
    ((struct layout *)layout)->count = n;
}

/* The two characters. shortcut: a new partner in the World Entrance stops the picture for a second while the disc is read */
static int characters(void)
{
    int changed = 0;
    for (int k = 0; k < 2; k++) {
        int who = game_ram[k ? 0xe03b : 0xe039] >> 2 & 7;
        uint32_t size;
        if (who == cast[k]) continue;
        cast[k] = who;
        if (!k) cast[1] = -1;                               /* it lies below the first */
        if (stream.part) stream.part = 1, stream.tries = 0;    /* the disc is needed: the song begins again after it */
        need(get("K_00", who, cast_rows[k], sizeof *cast_rows, &size));
        count[k + 1] = size / sizeof(struct art);
        char name[5] = {'T', '_', '0', "01234567"[who], 0};
        uint32_t at, crc, end = k ? place[0] : PICTURES, room = pack_find(&pack, name, &at, &size, &crc) ? SECTORS(size) : 0;
        place[k] = end - (room < end ? room : end);
        uint8_t *dot = pictures + place[k];
        need(get("T_00", who, dot, end - place[k], &size));
        for (uint32_t i = 0; i < size; i++) if (dot[i]) dot[i] += 18 * (k + 1);      /* each has 18 colours of its own */
        changed = 1;
    }
    return changed;
}

/* The game has unpacked its stage. The title card stands still for this. */
RARE static void loaded(void)
{
    uint32_t size;
    int front = outside(), zone = front ? set() : game_ram[0xdff3];
    map(pictures, 0);
    need(get("A_00", zone, rows, sizeof rows, &size));
    count[0] = size / sizeof(struct art);
    need(get("L_00", zone, layout, sizeof layout, NULL));
    need(get("S_00", zone, pictures, sizeof pictures, &size));      /* passes through to VDP1 memory */
    picture_art((const struct layout *)layout, arts, pictures, size);
    if (front) count[1] = count[2] = 0, place[0] = place[1] = PICTURES;
    else characters();
    gather();
    uint32_t at = 0, crc;
    for (const char *name = "P_00\0C_00\0X_00"; *name; name += 5) {   /* one after the other: pictures of all acts, title card, boss */
        char id[5] = {name[0], '_', '0' + (zone >> 4), "0123456789ABCDEF"[zone & 15], 0};
        if (!pack_find(&pack, id, &(uint32_t){0}, &size, &crc)) continue;
        if (*name == 'P' || *name == 'C' && loading == 1 || *name == 'X' && game_ram[0xdff5] == 5) need(get(id, -1, pictures + at, place[1] - at, NULL));
        at += size;
    }
    music_mute(0);
    if (stream.part || wanted != playing) ask_song();       /* the picture need not wait for it. The same song starts anew if the game asks */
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
RARE static void report(void)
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


/* The game has made a picture and its display list. */
void game_frame(void)
{
    uint32_t handler = (uint32_t)game_ram[0xc033] << 16 | game_ram[0xc034] << 8 | game_ram[0xc035];
    int front = outside();
    int fresh = loading && (handler == CARD || handler == PLAY || front);
    if (fresh) loaded();
    else if (!loading && handler != BONUS && !front && characters()) { gather(); picture_recast(); fresh = 1; }
    picture_sprites();
    if (here == 0x10 || fresh) picture_show(1);
    if (!loading) song_part();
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
    result.wanted = picture_wanted;
    result.loads = picture_loads;
    if (log && frame == log->passes) { quiet = 1; result.crc = crc; result.done = 1; for (;;) { mirror(); vdp2_tvmd_vblank_in_next_wait(1); } }
    mirror();
    if (handler == PLAY && !fresh && !test_time) result.late += fields - last;      /* fields that showed the picture before again */
    vdp2_tvmd_vblank_in_next_wait(1);
    last = fields;
    began = cpu_frt_count_get();
    cpu_perf_clear(&perf);
    cpu_perf_start(&perf);
    smpc_peripheral_process();
    int one = pad(1), two = pad(2);
    result.pads |= one << 8 | two;
    if (leaving()) report();
    game_held[0] = log ? frame < pads ? log->pad[frame][0] : 0 : one;
    game_held[1] = log ? frame < pads ? log->pad[frame][1] : 0 : two;
    if (log) game_goal(frame, log->goal[0], log->goal[1]);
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
    int back = returned();
    result.magic = 0x4B43504C;
    result.pal = *(volatile uint16_t *)VDP2(TVSTAT) & 1;
    result.status = PACK_IO;
    disc_init();
    cpu_perf_init();
    music_init();
    if (disc_find("PLAY.PAK", &fad, &bytes)) report();
    need(pack_open(&pack, read_disc, &fad, bytes, directory));
    result.status = 0;
    int found = get("TEST", -1, test, sizeof test, &size);
    if (found != PACK_MISSING) need(found), log = (const struct test *)test, pads = (size - sizeof *log) / 2;
    need(get("HEAD", -1, heads, sizeof heads, NULL));
    need(get("FX_D", -1, effect, sizeof effect, NULL));
    need(get("FX_W", -1, pictures, sizeof pictures, &size));
    effects_start(&effects, pictures, size, effect, result.pal);
    need(get("L_00", 0, layout, sizeof layout, NULL));
    hidden = *(const struct layout *)layout;
    picture_start(&hidden, arts, NULL, 0, pictures);
    if (!back) {                                /* from the SEGA screen on. A log may ask for a stage or another mode */
        if (!log || log->act == 255) game_new(log ? log->who[0] : 0, 7, log && log->who[0] ? 2 : 5);
        else game_new(0x18, log->zone, log->act);
    }
    if (log && !back && log->act != 255) { game_ram[0xe039] = log->who[0]; game_ram[0xe03b] = log->who[1]; }
    game_run();
}
