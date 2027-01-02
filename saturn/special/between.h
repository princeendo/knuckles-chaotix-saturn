/* Pictures between two steps of the game, for 60 a second. The game's own step stays as it is, 30 a second. When its picture is ready,
   another one is made from the means of this step and the one before, and shown first. Nothing here changes the game's memory. */
struct shape { int16_t depth, unused, art, corners; int16_t at[12]; };                  /* as in the original's list */
struct flat { int x, y; uint32_t flags, across, down; const int16_t *art; };
enum { OBJECTS = 64, FLATS = 128, SHAPES = 512 };
static struct { int32_t place[3]; int16_t turn[9]; const struct shape *objects; } seen;     /* what the walls were drawn from: the game moves on before its picture is done */
__attribute__((used)) volatile uint32_t special_flat;                                  /* not 0 when the flat sprites are on */
static struct step { int32_t place[3]; int16_t turn[9]; uint32_t objects, flats; struct shape object[OBJECTS]; struct flat flat[FLATS]; } steps[2];
static uint32_t step;                                   /* the one in the making is steps[step & 1] */
static struct shape shapes[SHAPES];
#define PLACE ((int32_t *)0x6007DA0)
#define TURN ((int16_t *)0x6007DCA)
#define SHAPE_LIST (*(struct shape **)0x600381C)

__attribute__((used)) void special_seen(const struct shape *objects)
{
    memcpy(seen.place, PLACE, sizeof seen.place);
    memcpy(seen.turn, TURN, sizeof seen.turn);
    seen.objects = objects;
}

static void note_sprite(int x, int y, uint32_t flags, const int16_t *art, uint32_t across, uint32_t down)
{
    struct step *s = &steps[step & 1];
    if (special_flat && s->flats < FLATS) s->flat[s->flats++] = (struct flat){x, y, flags, across, down, art};
}

/* Calls a routine of the original with r14, and returns its r14. */
struct shape *special_call(uint32_t routine, struct shape *r14);
__asm__(".text\n.align 2\n.global _special_call\n_special_call:\n"
    "mov.l r8,@-r15\nmov.l r9,@-r15\nmov.l r10,@-r15\nmov.l r11,@-r15\nmov.l r12,@-r15\nmov.l r13,@-r15\nmov.l r14,@-r15\nsts.l pr,@-r15\nstc.l gbr,@-r15\nsts.l macl,@-r15\nsts.l mach,@-r15\n"
    "jsr @r4\nmov r5,r14\nmov r14,r0\n"
    "lds.l @r15+,mach\nlds.l @r15+,macl\nldc.l @r15+,gbr\nlds.l @r15+,pr\nmov.l @r15+,r14\nmov.l @r15+,r13\nmov.l @r15+,r12\nmov.l @r15+,r11\nmov.l @r15+,r10\nmov.l @r15+,r9\nrts\nmov.l @r15+,r8\n");

void special_shrunk(int x, int y, uint32_t flags, const int16_t *art, uint32_t across, uint32_t down);
static int apart(int a, int b) { return a < b ? b - a : a - b; }

/* The step's own list is complete. Puts the lists in their order. */
static void special_between(void)
{
    struct step *now = &steps[step & 1], *before = &steps[~step & 1];
    memcpy(now->place, seen.place, sizeof now->place);
    memcpy(now->turn, seen.turn, sizeof now->turn);
    now->objects = 0;
    for (const struct shape *o = seen.objects; o && o->corners && now->objects < OBJECTS; o++) now->object[now->objects++] = *o;
    /* Not after a jump, and not when the pictures come late already. */
    int make = step && !(next == made && !pending && !drawing);
    for (int i = 0; i < 3; i++) if (apart(now->place[i], before->place[i]) > 0x10000) make = 0;
    if (make) {
        int32_t place[3], after[3];
        int16_t turned[9];
        struct shape *own = SHAPE_LIST;
        memcpy(place, (void *)0x6005924, 12);
        memcpy(after, PLACE, sizeof after);
        memcpy(turned, TURN, sizeof turned);
        for (int i = 0; i < 3; i++) PLACE[i] = (now->place[i] + before->place[i]) >> 1;
        for (int i = 0; i < 9; i++) TURN[i] = (now->turn[i] + before->turn[i]) >> 1;
        between = 1;
        side = made + 1;                                /* the step's own list is at made: they change places below */
        begin();
        SHAPE_LIST = shapes;
        uint16_t *fetch = (uint16_t *)0x60059BC;        /* makes an object of a thing in the course. Leave that to the game */
        uint16_t was = *fetch;
        *fetch = 0x89FA;
        struct shape *to = special_call(0x60057C4, shapes);
        *fetch = was;
        for (uint32_t i = 0; i < now->objects && to < shapes + SHAPES - 1; i++, to++) {
            const struct shape *a = &now->object[i], *b = &before->object[i];
            *to = *a;
            if (i >= before->objects || a->art != b->art || a->corners != b->corners || apart(a->at[0], b->at[0]) + apart(a->at[1], b->at[1]) + apart(a->at[2], b->at[2]) > 256) continue;
            to->depth = (a->depth + b->depth) >> 1;
            for (int k = 0; k < 3 * a->corners && k < 12; k++) to->at[k] = (a->at[k] + b->at[k]) >> 1;
        }
        to->corners = 0;
        special_call(0x6004B78, shapes);
        for (uint32_t i = 0; i < now->flats; i++) {
            struct flat f = now->flat[i];
            int best = 33, x = f.x, y = f.y;
            for (uint32_t k = i > 3 ? i - 3 : 0; k < i + 4 && k < before->flats; k++) {
                const struct flat *b = &before->flat[k];
                int far = apart(f.x, b->x) + apart(f.y, b->y);
                if (far < best) { best = far; x = (f.x + b->x) >> 1; y = (f.y + b->y) >> 1; }
            }
            special_shrunk(x, y, f.flags, f.art, f.across, f.down);
        }
        end();
        between = 0;
        SHAPE_LIST = own;
        memcpy((void *)0x6005924, place, 12);
        memcpy(PLACE, after, sizeof after);
        memcpy(TURN, turned, sizeof turned);
        result.between++;
    }
    step++;
    steps[step & 1].flats = 0;
    special_flat = 0;
    if (make) {
        uint8_t own = room[made % LISTS];
        room[made % LISTS] = room[(made + 1) % LISTS];
        room[(made + 1) % LISTS] = own;
        push(1);
    }
    push(0);
}
