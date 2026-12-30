/* Addresses are documented in docs/state.md. */
#include "snapshot.h"
static unsigned word(const uint8_t *r, unsigned a) { return r[a&0xffff]<<8 | r[(a+1)&0xffff]; }
static uint32_t dword(const uint8_t *r, unsigned a) { return (uint32_t)word(r,a)<<16 | word(r,a+2); }

int snapshot_world(struct world *w, const uint8_t *r) {
    struct level *l = &w->level;
    uint32_t layout = dword(r,0xc1fe), chunks = dword(r,0xc202);
    if (layout>>16 != 0xff || chunks>>16 != 0xff) return 0;
    l->layout = r+(layout&0xffff);
    l->chunks = r+(chunks&0xffff);
    l->classes[0] = r+0x200;
    l->classes[1] = r+0x600;
    l->xmask = word(r,0xc1e2); l->ymask = word(r,0xc1f2); l->shift = r[0xc1e4];
    /* Reject maps that would index past the checkpoint. */
    if (l->shift > 7 || ((l->ymask>>7) << l->shift) + (l->xmask>>7) + (layout&0xffff) > 0xffff) return 0;
    if ((chunks&0xffff) > 0x8000) return 0;
    l->right = word(r,0xc1e6); l->left = word(r,0xc1e8); l->bottom = word(r,0xc1ea); l->top = word(r,0xc1ec);
    for (int i=0; i<4; i++) l->attr[i] = r[0xe1aa+i];
    l->cover = r[0xfce9]; l->conveyor = r[0xfcce]; l->belt = r[0xc21d] & 32; l->wraps = r[0xc21c] & 0xc0;
    for (int i=0; i<2; i++) {
        unsigned o = word(r,0xe034+2*i), a = 0xe04c+16*i;
        if (o < 0x8000 || o > 0xff00 || o & 1) return 0;
        unsigned extra = word(r,o+0x3a);
        w->body[i] = (struct body){
            .x = dword(r,o+8), .y = dword(r,o+12), .vx = dword(r,o+0x18), .vy = dword(r,o+0x1c),
            .ground = word(r,o+0x2c), .tension = word(r,o+0x2e), .status = word(r,o+0x24),
            .anim = word(r,o+0x26), .frame = word(r,o+0x28), .state = r[o+7], .flip = r[o+0x21],
            .angle = r[o+0x2a], .line = r[o+0x2b], .w = r[o+0x22], .h = r[o+0x23],
            .items = (word(r,extra+0x34) ? SPEED : 0) | (word(r,extra+0x38) ? POWER : 0) | (r[(extra+0x30)&0xffff] & 8 ? SMALL : 0),
            .charge = word(r,o+0x34), .hidden = r[o+5] & 32, .character = word(r,0xe038+2*i)};
        w->control[i] = (struct control){
            .source = r[a], .map = r[a+1], .held = r[a+2], .pressed = r[a+3], .prev = r[a+4], .dir = r[a+5],
            .count = word(r,a+6), .xdir = word(r,a+8), .ydir = word(r,a+10)};
        if (w->control[i].map > 56) return 0;
    }
    w->camx = word(r,0xdfec); w->camy = word(r,0xdfee); w->viewx = word(r,0xc1de); w->viewy = word(r,0xc1ee);
    w->wrap[0][0] = word(r,0xfcf0); w->wrap[0][1] = word(r,0xfcf2);
    w->wrap[1][0] = word(r,0xfcf6); w->wrap[1][1] = word(r,0xfcf8);
    w->length = word(r,0xfce0); w->stretch = word(r,0xfce2); w->flags = r[0xfcea];
    for (int i=0; i<16; i++) w->ring[i] = r[0xfd00+i];
    w->ringpos = r[0xfcff]; w->delayed = r[0xfcfe]; w->chase = r[0xfcfd];
    w->follow = r[0xfdc0]; w->tether = r[0xfccf]; w->zone = word(r,0xdff2); w->act = word(r,0xdff4);
    w->unported = 0;
    return 1;
}
void snapshot_input(struct input *in, const uint8_t *r) {
    in->pad[0] = r[0xc13c]; in->pad[1] = r[0xc14c]; in->demo = r[0xfd29];
    for (int i=0; i<4; i++) in->wrap[i/2][i%2] = word(r,0xfcf0+6*(i/2)+2*(i%2));
}
static uint8_t *put(uint8_t *p, uint32_t v, int n) { while (n--) *p++ = v >> 8*n; return p; }
void snapshot_digest(uint8_t *p, const struct world *w) {
    p = put(p,(uint16_t)w->camx,2); p = put(p,(uint16_t)w->camy,2);
    p = put(p,w->flags & 1 ? w->length : 0,2); p = put(p,w->flags & 1 ? (uint16_t)w->stretch : 0,2);
    p = put(p,w->flags,1); p = put(p,w->chase,1); p = put(p,w->delayed,1); p = put(p,w->ringpos,1);
    for (int i=0; i<2; i++) {
        /* In solo play slot 1 is a hidden object, not a player. */
        if (i && !(w->flags & 1)) { for (int k=0; k<32; k++) p[k] = 0; break; }
        const struct body *b = &w->body[i];
        const struct control *c = &w->control[i];
        p = put(p,b->x,4); p = put(p,b->y,4); p = put(p,b->vx,4); p = put(p,b->vy,4);
        p = put(p,(uint16_t)b->ground,2); p = put(p,(uint16_t)b->tension,2);
        p = put(p,b->status,2); p = put(p,b->state,1); p = put(p,b->angle,1);
        p = put(p,b->line,1); p = put(p,b->anim,1); p = put(p,c->held,1); p = put(p,c->pressed,1);
        p = put(p,c->count,2); p = put(p,(uint8_t)c->xdir,1); p = put(p,(uint8_t)c->ydir,1);
    }
}
