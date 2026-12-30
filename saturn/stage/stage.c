/* Each section names the JU address it mirrors. */
#include "stage.h"
enum { TWIRL = 0x14, SKID = 0x1a, CHARGE = 0x2e };      /* animations: long idle, braking, spin charge */
static int16_t be(const uint8_t *p) { return (int16_t)(p[0]<<8 | p[1]); }
static uint16_t at(const uint8_t *ram, unsigned a) { return be(ram+(a&0xffff)); }

int stage_start(struct stage *s, const uint8_t *ram, const uint8_t *tables, const struct script *script, unsigned poses, unsigned hold) {
    motion_tables(&s->tables,tables);
    if (!snapshot_world(&s->world,ram)) return 0;
    s->world.level.down = tables+1536;
    s->world.level.across = tables+1536+4096;
    s->world.level.angles = tables+1536+8192;
    s->script = script;
    s->hold = hold;
    s->poses = script->motion+poses;
    s->pose = s->poses;
    s->x = at(ram,0xc1de); s->y = at(ram,0xc1ee); s->backy = at(ram,0xc22e);
    s->wantx = at(ram,0xdfe8); s->wanty = at(ram,0xdfea);
    for (int i=0; i<STRIPS; i++) s->strip[i] = (int32_t)((uint32_t)at(ram,0xc25e + 4*i)<<16 | at(ram,0xc260 + 4*i));
    s->pad[0] = ram[0xc13c]; s->pad[1] = ram[0xc14c]; s->paused = 0;
    s->twirl = ram[(at(ram,at(ram,0xe034))+0x2b)&0xffff];
    s->dusty = ram[(at(ram,at(ram,0xe034))+0x2d)&0xffff];
    s->random = at(ram,0xfce4);
    s->count = ram[0xe005];
    s->swell = ram[0xaf2d];
    s->halted = s->word = 0;
    for (int i=0; i<SPECKS; i++) s->speck[i].left = 0;
    s->cycle = ram[0xaa38]; s->tick = ram[0xaa39];
    for (int i=0; i<RINGS; i++) s->taken[i] = be(script->ring[i]) == -1;
    for (int i=0; i<SPARKS; i++) s->spark[i].left = 0;
    s->chime = ram[0xfce6];
    s->rings = s->clock = s->age = 0;
    s->world.asks = 0;
    return 1;
}
/* Picture and collision box, 0x928EEC, after the flip bits of 0x88F572 */
static void animate(struct stage *s, struct body *b) {
    b->flip = (b->status & 128) >> 5 | (b->flip & 3);
    const uint8_t *a = s->script->motion;
    a += be(a+b->anim);
    b->frame += a[0];
    if (b->frame>>8 > a[1]) b->frame = a[2]<<8;
    const uint8_t *p = s->poses+2*a[3+(b->frame>>8)];
    p = s->poses+(uint16_t)be(p);
    b->w = p[0]; b->h = p[1];
    s->pose = p+2;
}
/* 0x8905FA */
static uint16_t chance(struct stage *s) { return s->random = -(s->random*5+1); }
static void speck(struct stage *s, int x, int y, int vx, int vy) {
    for (int i=1; i<SPECKS; i++) s->speck[i-1] = s->speck[i];
    s->speck[SPECKS-1] = (struct speck){x*65536,y*65536,vx,vy,15};
}
/* Specks thrown back by a spin charge, 0x88CBEA, then all specks, 0x8ABCEA */
static void dust(struct stage *s) {
    const struct body *b = &s->world.body[0];
    if (b->anim == CHARGE && !(++s->dusty & 1)) {
        int left = b->status & FACING, x = (int8_t)s->pose[1]-8, y = (int8_t)s->pose[0]+14;
        x = (b->x>>16) + (b->flip & 1 ? -x : x);
        y = (b->y>>16) + (b->flip & 2 ? -y : y);
        int first = chance(s), back = (first & 7)+6, up = first>>8 & 7, vx = up*4-0x40000;
        speck(s,x + (left ? back : -back),y-up,left ? -vx : vx,2*(chance(s)-0x10000));
    }
    for (struct speck *p=s->speck; p<s->speck+SPECKS; p++) if (p->left && --p->left) p->x += p->vx, p->y += p->vy;
}
/* Every ring of every group, 0x892422 and 0x892740. The original wakes groups near the screen only, which gives the same result. */
static void collect(struct stage *s) {
    const struct body *b = &s->world.body[0];
    for (struct spark *p=s->spark; p<s->spark+SPARKS; p++) if (p->left) p->left--;
    for (int i=0; i<RINGS; i++) {
        int x = be(s->script->ring[i]), y = be(s->script->ring[i]+2), dx = (int16_t)(b->x>>16)-x, dy = (int16_t)(b->y>>16)-y;
        if (s->taken[i] || dx >= b->w+8 || -dx >= b->w+8 || dy >= b->h+8 || -dy >= b->h+8) continue;
        s->taken[i] = 1;
        s->rings++;
        s->chime = ~s->chime;
        motion_sound(&s->world,s->chime & 128 ? 0x69 : 0x2d);
        for (int k=1; k<SPARKS; k++) s->spark[k-1] = s->spark[k];
        s->spark[SPARKS-1] = (struct spark){x,y,16};
    }
}
static int16_t toward(int16_t now, int16_t want) {
    int16_t d = want-now;
    return now + (d > 16 ? 16 : d < -16 ? -16 : d);
}
static int16_t within(int16_t v, int16_t low, int16_t high) { return v <= low ? low : v > high ? high : v; }
/* 0x888E32. The planes move to where the last pass wanted them. */
static void scroll(struct stage *s) {
    struct world *w = &s->world;
    int16_t old = s->x;
    if (s->hold) s->hold--;
    else {
        s->x = toward(s->x,s->wantx);
        s->y = toward(s->y,s->wanty);
        s->backy = toward(s->backy,s->wanty/3);
    }
    /* 0x888DD0: band k moves by k parts of 32, with a few bands skipped or doubled. */
    int32_t part = (int32_t)((uint32_t)(uint16_t)(old-s->x)<<16) >> 5, d = part;
    s->strip[0] += d;
    for (int i=1; i<STRIPS; i++) {
        if (i != 18) d += part;
        if (i == 21) d += part;
        s->strip[i] += d;
    }
    s->wantx = within(w->camx,w->level.left,w->level.right);
    s->wanty = within(w->camy,w->level.top,w->level.bottom);
    w->viewx = s->x; w->viewy = s->y;
}
void stage_step(struct stage *s, const struct input *in) {
    struct body *b = &s->world.body[0];
    s->count++;
    s->word = s->halted;
    s->halted = 0;
    if (s->word) s->swell++;
    s->world.asks = 0;
    /* 0x884DAC. The pass that sees Start does no more. Paused passes read the pads and move the camera, and the one after the second press goes on. */
    if (s->paused != 2) {
        int start = ((in->pad[0] & ~s->pad[0]) | (in->pad[1] & ~s->pad[1])) & 128;
        s->pad[0] = in->pad[0]; s->pad[1] = in->pad[1];
        motion_controls(&s->world,&s->tables,in);
        if (s->paused) {
            motion_camera(&s->world,&s->tables,in);
            if (start) s->paused = 2;
            s->halted = 1;
            return;
        }
        if (start && !(s->world.flags & 32)) {
            s->paused = 1;
            return;
        }
    }
    s->paused = 0;
    if (b->state == 2 && b->anim == SKID && !(s->count & 1)) {                      /* 0x88B686 */
        int vx = (int16_t)chance(s)>>1;
        speck(s,b->x>>16,(b->y>>16)+16,vx,(chance(s) & 0x7fff)-0x10000);
    }
    motion_players(&s->world,&s->tables,in);
    animate(s,b);
    if (b->anim == TWIRL && b->frame & 0x800) s->twirl = (s->twirl+1)%12;
    dust(s);
    collect(s);
    if (s->age <= FLIGHT) s->age++;
    if (!s->hold && s->clock < 10*60*60-1) s->clock++;      /* shortcut: stops at 9'59, where the original ends the life */
    scroll(s);
    if (!s->tick || !--s->tick) s->tick = 6, s->cycle = (s->cycle+1)%CYCLES;
}
/* Score, time and rings, which fly in while they shrink. Final places measured from the original's pictures. */
static void score(const struct stage *s, struct piece out[SCORE]) {
    int seconds = s->clock/60, hundredths = s->script->hundredths[s->clock%60], n = s->rings, red = !n && !(s->clock & 32);
    struct piece p[SCORE] = {
        {112,16,256,ART_DIGIT,0,1}, {32,16,256,ART_SCORE,0,1},                  /* nothing in this stage gives points yet */
        {112,32,256,ART_DIGIT+hundredths%10,0,1}, {104,32,256,ART_DIGIT+hundredths/10,0,1}, {96,28,256,ART_SECOND,0,1},
        {88,32,256,ART_DIGIT+seconds%10,0,1}, {80,32,256,ART_DIGIT+seconds%60/10,0,1}, {72,28,256,ART_MINUTE,0,1},
        {64,32,256,ART_DIGIT+seconds/60,0,1}, {32,32,256,ART_TIME,0,1},
        {88,48,256,red ? ART_NONE : ART_DIGIT+n%10,0,1}, {32,48,256,red ? ART_RINGS : ART_RINGS+1,0,1},
        {80,48,256,ART_DIGIT+n/10%10,0,n > 9}, {72,48,256,ART_DIGIT+n/100,0,n > 99},
    };
    for (int i=0; i<SCORE; i++) out[i] = p[i];
    if (s->age > FLIGHT) return;
    for (int i=0; i<SCORE; i++) {
        out[i].shown = s->age && i < LETTERS;
        if (!out[i].shown) continue;
        const uint8_t *at = s->script->flight[s->age-1][i];
        out[i].x = be(at); out[i].y = be(at+2);
        out[i].shrink = 32+7*s->age;
        if (out[i].x >= 352) out[i].shown = 0;
    }
}
void stage_sprites(const struct stage *s, struct piece out[PIECES]) {
    const struct body *b = &s->world.body[0];
    int x = (int16_t)(b->x>>16)-s->wantx, y = (int16_t)(b->y>>16)-s->wanty;
    int dy = (int8_t)s->pose[0], dx = (int8_t)s->pose[1];
    out[0] = (struct piece){x+(b->flip & 1 ? -dx : dx),y+(b->flip & 2 ? -dy : dy),256,s->pose[2],(s->pose[3] ^ b->flip) & 7,1};
    const uint8_t *h = s->script->held[b->anim>>1][b->frame>>8 & 15];
    unsigned what = (uint16_t)be(h+4);
    if (b->anim == TWIRL && b->frame & 0x800) {                /* 0x88CBA0 spins the ring through its four pictures and back */
        int k = s->twirl>>1;
        dx -= 17; dy -= 7;
        out[1] = (struct piece){.art = ART_RING + (k < 4 ? k : 6-k), .flip = (b->flip & 6) | (k > 3), .shown = 1};
    } else {
        dx += be(h); dy += be(h+2);
        out[1] = (struct piece){.art = ART_RING + (what>>2 & 255), .flip = (what>>14 ^ b->flip) & 7, .shown = what != 0xffff};
    }
    out[1].shrink = 256;
    out[1].x = x+(b->flip & 1 ? -dx : dx);
    out[1].y = y+(b->flip & 2 ? -dy : dy);
    static const uint8_t look[] = {30,30,29,29,28,28,27,27,26,26,32,32,31,31};        /* 0x8ABDC8 */
    for (int i=0; i<SPECKS; i++) {
        const struct speck *p = &s->speck[i];
        out[2+i] = (struct piece){.shown = p->left != 0};
        if (p->left) out[2+i] = (struct piece){(p->x>>16)-s->wantx,(p->y>>16)-s->wanty,256,ART_DUST+look[p->left-1]-26,0,1};
    }
    score(s,out+3+SPECKS);
    /* The size swings between 256 and 129, 0x8BCEB8 */
    out[2+SPECKS] = (struct piece){160,112,256-(s->swell & 128 ? 255-s->swell : s->swell),ART_PAUSE,0,s->word};
}
void stage_rings(const struct stage *s, struct piece out[COINS]) {
    int turn = s->clock%60>>2 & 7, art = turn < 5 ? turn : 8-turn;      /* four passes a picture, from the start in each second */
    for (int i=0; i<RINGS; i++) {
        int x = be(s->script->ring[i])-s->x, y = be(s->script->ring[i]+2)-s->y;
        out[i] = (struct piece){x,y,256,ART_COIN+art,turn > 4,!s->taken[i] && x > -8 && x < 328 && y > -8 && y < 232};
    }
    for (int i=0; i<SPARKS; i++) {
        const struct spark *p = &s->spark[i];
        out[RINGS+i] = (struct piece){p->x-s->x,p->y-s->y,256,ART_SPARK,(16-p->left)>>2,p->left != 0};
    }
}
/* Four Genesis tile words of the 16-pixel block at a map position, and how the block is flipped (1 across, 2 down). */
const uint8_t *stage_block(const struct stage *s, const uint8_t *ram, int plane, int x, int y, int *flips) {
    (void)s;
    unsigned v = plane ? 0xc21e : 0xc1de, chunk;
    x &= at(ram,v+4); y &= at(ram,v+0x14);
    chunk = ram[(at(ram,v+0x22)+((y>>7) << ram[v+6])+(x>>7))&0xffff];
    unsigned word = at(ram,at(ram,v+0x26)+chunk*128+((x&0x70)>>3)+(y&0x70));
    *flips = word>>10 & 3;
    return ram+at(ram,v+0x2a)+8*(word&0x3ff);
}
static uint8_t *put(uint8_t *p, int v) { p[0] = v>>8; p[1] = v; return p+2; }
void stage_digest(uint8_t *out, const struct stage *s) {
    struct piece p[PIECES], c[COINS];
    stage_sprites(s,p);
    stage_rings(s,c);
    snapshot_digest(out,&s->world);
    out += DIGEST;
    out = put(out,s->x); out = put(out,s->y); out = put(out,s->backy); out = put(out,s->strip[1]>>16); out = put(out,s->world.body[0].frame);
    out = put(out,s->rings); out = put(out,s->clock);
    out = put(out,(s->world.asks ? s->world.asked[0] : 0)<<8 | (s->world.asks > 1 ? s->world.asked[1] : 0));
    for (int i=0; i<PIECES; i++) out = put(out,p[i].shown ? p[i].x : 0), out = put(out,p[i].shown ? p[i].y : 0), out = put(out,p[i].shown ? p[i].art<<8 | p[i].flip : 0),
        out = put(out,p[i].shown ? p[i].shrink : 0);
    for (int i=0; i<COINS; i++) out = put(out,c[i].shown ? c[i].x : 0), out = put(out,c[i].shown ? c[i].y : 0), out = put(out,c[i].shown ? c[i].art<<8 | c[i].flip : 0);
}
