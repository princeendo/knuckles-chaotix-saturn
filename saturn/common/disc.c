/* Reduced from src/common/sat_cd.c of sor_collection_saturn, MIT License, Copyright (c) 2026 Colin.
   That project's first console run failed on the library's read of several sectors (its EXP-0102), and this one worked.
   A command to a filter or the buffer is waited for, and every command is sent again while the CD block answers "wait". */
#include <janus.h>
#include <string.h>
#include "disc.h"

#define REG(a) (*(volatile uint16_t *)(0x25890000 + (a)))
enum { CD_FLAGS = 8, CD_ANSWER = 0x18, CD_READY = 1, CD_DATA = 2, CD_DONE = 0x40, CD_WAIT = 0x80, CD_SECOND = 3360000 /* FRT ticks at clock/8 */ };
enum { CD_PAUSE, CD_RANGE, CD_MODE, CD_EMPTY, CD_CONNECT, CD_PLAY, CD_COUNT, CD_GET, CD_SILENT, CD_RESET };      /* steps, as on the report screen */

struct disc_faults disc_faults;
static uint32_t place;
struct wait { uint32_t ticks; uint16_t last; };

static struct wait begin(void) { return (struct wait){0, cpu_frt_count_get()}; }

static int over(struct wait *w, uint32_t limit)
{
    uint16_t now = cpu_frt_count_get();
    w->ticks += (uint16_t)(now - w->last);
    w->last = now;
    return w->ticks > limit;
}

static int flag(uint16_t f, uint32_t limit)
{
    struct wait w = begin();
    while (!(REG(CD_FLAGS) & f)) if (over(&w, limit)) return 0;
    return 1;
}

static int fault(int step, uint16_t answer)
{
    disc_faults.last = (struct disc_fault){step, answer, REG(CD_FLAGS), place};
    if (!disc_faults.faults++) disc_faults.first = disc_faults.last;
    return 0;
}

/* done: the flag that says the command took effect, cleared before and waited for after. Returns 1 if it was taken. */
static int command(int step, uint16_t done, uint16_t a, uint16_t b, uint16_t c, uint16_t d, uint16_t *last)
{
    struct wait w = begin();
    uint16_t answer;
    do {
        if (!flag(CD_READY, CD_SECOND / 2)) {
            answer = REG(CD_ANSWER);
            break;
        }
        REG(CD_FLAGS) = ~(CD_READY | done);
        REG(CD_ANSWER) = a;
        REG(CD_ANSWER + 4) = b;
        REG(CD_ANSWER + 8) = c;
        REG(CD_ANSWER + 12) = d;
        int answered = flag(CD_READY, CD_SECOND / 2);
        answer = REG(CD_ANSWER);
        uint16_t word = REG(CD_ANSWER + 12);
        if (answered && !(answer >> 8 & CD_WAIT)) {
            if (last) *last = word;
            if (done == CD_DATA) {
                if (flag(done, CD_SECOND / 2)) return 1;
                break;
            }
            if (done && !flag(done, CD_SECOND / 20)) disc_faults.late++;
            return 1;
        }
        disc_faults.waits++;
    } while (!over(&w, CD_SECOND / 2));
    return fault(step, answer);
}

void disc_init(void)
{
    cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
    cd_block_init();                                    /* a failure here shows in the first read */
    command(CD_RESET, 0, 0x7500, 0, 0, 0, NULL);           /* abort a file */
    command(CD_RESET, 0, 0x0600, 0, 0, 0, NULL);           /* end a transfer */
    command(CD_RESET, CD_DONE, 0x48FC, 0, 0, 0, NULL);
    command(CD_RESET, CD_DONE, 0x6000, 0, 0, 0, NULL);        /* 2,048-byte sectors */
    memset(&disc_faults, 0, sizeof disc_faults);
}

/* The last two tries go without the filter's range, which the first console run failed on. */
static int play(uint32_t fad, uint32_t n, int range)
{
    place = fad;
    return command(CD_PAUSE, 0, 0x11FF, 0xFFFF, 0, 0, NULL)
        && (!range || (command(CD_RANGE, CD_DONE, 0x4000 | fad >> 16, fad, n >> 16, n, NULL) && command(CD_MODE, CD_DONE, 0x4440, 0, 0, 0, NULL)))
        && command(CD_EMPTY, CD_DONE, 0x4800, 0, 0, 0, NULL)
        && command(CD_CONNECT, CD_DONE, 0x3000, 0, 0, 0, NULL)
        && command(CD_PLAY, 0, 0x1080 | fad >> 16, fad, 0x80 | n >> 16, n, NULL);
}

int disc_begin(uint32_t fad, uint32_t sectors) { return play(fad, sectors, 1); }

int disc_next(void *to)
{
    uint16_t *out = to, ready = 0;
    if (!command(CD_COUNT, 0, 0x5100, 0, 0, 0, &ready)) return -1;
    if (!ready) return 0;
    if (!command(CD_GET, CD_DATA, 0x6300, 0, 0, 1, NULL)) return -1;          /* get and delete one */
    for (int i = 0; i < 1024; i++) out[i] = REG(0);
    command(CD_GET, 0, 0x0600, 0, 0, 0, NULL);
    return 1;
}

int disc_read(uint32_t fad, uint32_t sectors, void *to)
{
    uint16_t *out = to;
    for (int tries = 0; sectors && tries < 4; tries++) {
        if (tries) {
            command(CD_RESET, 0, 0x0600, 0, 0, 0, NULL);
            command(CD_RESET, CD_DONE, 0x48FC, 0, 0, 0, NULL);
            command(CD_RESET, CD_DONE, 0x6000, 0, 0, 0, NULL);
        }
        if (!play(fad, sectors, tries < 2)) continue;
        struct wait silent = begin();
        while (sectors) {
            int came = disc_next(out);
            if (came < 0) break;
            if (!came) {
                if (!over(&silent, 5 * CD_SECOND)) continue;
                fault(CD_SILENT, REG(CD_ANSWER));
                break;
            }
            out += 1024;
            fad++;
            sectors--;
            silent = begin();
        }
    }
    return sectors != 0;
}

/* shortcut: reads the root directory's first sector only, enough for some 40 files. */
int disc_find(const char *name, uint32_t *fad, uint32_t *bytes)
{
    static uint8_t s[2048] __attribute__((aligned(16)));
    unsigned length = strlen(name);
    if (disc_read(150 + 16, 1, s)) return 1;
#define LONG(p) ((uint32_t)(p)[0] << 24 | (p)[1] << 16 | (p)[2] << 8 | (p)[3])
    if (memcmp(s + 1, "CD001", 5) || disc_read(150 + LONG(s + 156 + 6), 1, s)) return 1;
    for (unsigned i = 0; i < 2048 - 34 && s[i] >= 34; i += s[i]) {
        const uint8_t *r = s + i;
        if (r[32] < length || i + 33 + length > 2048 || memcmp(r + 33, name, length) || (r[32] > length && r[33 + length] != ';')) continue;
        *fad = 150 + LONG(r + 6);
        *bytes = LONG(r + 14);
        return 0;
    }
    return 1;
}
