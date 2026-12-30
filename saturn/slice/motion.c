/* Order and widths follow the 68000 code; each section names the JU address it mirrors. */
#include "motion.h"

#define ANGLE(a) ((uint8_t)(a))
static int16_t be(const uint8_t *p) { return (int16_t)(p[0]<<8 | p[1]); }
static int abs16(int v) { return v < 0 ? -v : v; }
static int16_t hi(int32_t v) { return v >> 16; }
static void move(int32_t *v, int pixels) { *v = (int32_t)((uint32_t)*v + ((uint32_t)pixels << 16)); }
static int32_t place(int pixels, int32_t old) { return (int32_t)((uint32_t)pixels << 16 | (old & 0xffff)); }

/* Private pack layout, written by tools/pack.py */
void motion_tables(struct tables *t, const uint8_t *p) {
    t->sine = p; t->tangent = p + 640; t->rope = p + 768; t->dirs = p + 864; t->buttons = p + 880; t->physics = p + 944;
}
static int sine(const struct tables *t, int a) { return be(t->sine + 2*ANGLE(a)); }
static int cosine(const struct tables *t, int a) { return be(t->sine + 2*ANGLE(a) + 128); }
static int phys(const struct tables *t, const struct body *b, int at) { return be(t->physics + (b->character & 28)/4*74 + at); }
static int ability(const struct tables *t, const struct body *b, int at) { return t->physics[(b->character & 28)/4*74 + at]; }

/* Map lookup, 0x8F5380 */
struct tile { int attr, xflip, yflip, across, down; uint8_t angle; };
static struct tile look(const struct level *l, int plane, int px, int py) {
    unsigned x = px & l->xmask, y = py & l->ymask;
    unsigned chunk = l->layout[((y>>7) << l->shift) + (x>>7)];
    unsigned word = (uint16_t)be(l->chunks + chunk*128 + ((x&0x70)>>3) + (y&0x70));
    unsigned index = l->classes[plane][word & 0x3ff];
    struct tile t = {.attr = l->attr[plane ? word>>12&3 : word>>14], .angle = l->angles[index]};
    if (index >= 0xf0) word ^= index & 1 ? 0x800 : 0x400;
    t.xflip = !!(word & 0x400);
    t.yflip = !!(word & 0x800);
    int fx = px & 15, fy = py & 15;
    if (t.xflip) fx = 15-fx, t.angle = -t.angle;
    if (t.yflip) fy = 15-fy, t.angle = 128-t.angle;
    t.across = l->across[index*16 + fx];
    t.down = l->down[index*16 + fy];
    return t;
}
/* Four surface sensors, 0x88EC78 floor, 0x88ED46 right wall, 0x88EE1A ceiling, 0x88EEE4 left wall */
enum side { FLOOR, LEFT, CEILING, RIGHT };
struct hit { int distance, attr; uint8_t angle; };
struct face { struct tile tile; int size, flip, solid; };
static struct face face(const struct level *l, int plane, enum side s, int x, int y, int mask) {
    struct face f = {.tile = look(l,plane,x,y)};
    int upright = s == FLOOR || s == CEILING;
    if (!(f.tile.angle & 63)) f.tile.angle = s*64;
    f.size = upright ? f.tile.across : f.tile.down;
    f.flip = upright ? f.tile.yflip : f.tile.xflip;
    f.solid = mask >> (f.tile.attr & 7) & 1;
    return f;
}
static struct hit sense(const struct level *l, int plane, enum side s, int x, int y, int mask) {
    int upright = s == FLOOR || s == CEILING, low = s == FLOOR || s == RIGHT;
    int at = (upright ? y : x) & 15, step = low ? 16 : -16, none = low ? -128 : 127;
    int dx = upright ? 0 : step, dy = upright ? step : 0;
    struct face f = face(l,plane,s,x,y,mask);
    struct hit h = {none, f.tile.attr, f.tile.angle};
    if (!f.solid || f.size == 16) {
        f = face(l,plane,s,x+dx,y+dy,mask);
        h.attr = f.tile.attr;
        h.angle = f.tile.angle;
        if (!f.solid || f.size == 16) return h;
        if (low) {
            if (f.flip) f.size = 0, h.angle = s*64;
            h.distance = at-f.size < 0 ? none : at-f.size-15;
        } else {
            if (!f.flip) f.size = 0, h.angle = s*64;
            h.distance = at+f.size;
        }
        return h;
    }
    if (f.size && f.flip != low) {
        h.distance = low ? at-f.size+1 : at-16+f.size;
        return h;
    }
    if (f.size) h.angle = s*64;
    f = face(l,plane,s,x-dx,y-dy,l->cover);
    if (!f.solid || f.size == 16) {
        h.distance = low ? at+1 : at-16;
        return h;
    }
    h.attr = f.tile.attr;
    h.angle = f.tile.angle;
    h.distance = low ? at-f.size+17 : -16;
    if (low && h.distance > 16) h.distance = 16;
    return h;
}
static int plane(const struct body *b) { return b->status >> 1 & 1; }
static int px(const struct body *b) { return hi(b->x); }
static int py(const struct body *b) { return hi(b->y); }
static int quadrant(int angle) { return ANGLE(angle == 0x20 ? angle : angle+0x20) >> 6; }

void motion_sound(struct world *w, int number) { if (w->asks < ASKS) w->asked[w->asks++] = number; }

/* Side probes, 0x88F1F6 on the ground and 0x88F424 in the air */
static void stop_x(struct body *b, int d) { move(&b->x,-d); b->ground = 0; b->vx = 0; }
static void walls(struct body *b, const struct level *l) {
    int p = plane(b), x = px(b), y = py(b), d;
    if (quadrant(b->angle) & 1) {
        d = sense(l,p,CEILING,x,y-b->h-1,8).distance;
        if (d >= 0) d = sense(l,p,FLOOR,x,y+b->h+1,8).distance, d = d > 0 ? d : 0;
        if (d) move(&b->y,-d), b->ground = 0, b->vy = 0;
        return;
    }
    d = sense(l,p,LEFT,x-b->w-1,y,8).distance;
    if (d >= 0) d = sense(l,p,RIGHT,x+b->w+1,y,8).distance, d = d > 0 ? d : 0;
    if (d) stop_x(b,d);
}
static void air_walls(struct body *b, const struct level *l) {
    int left = sense(l,plane(b),LEFT,px(b)-b->w-1,py(b),8).distance;
    int right = sense(l,plane(b),RIGHT,px(b)+b->w+1,py(b),8).distance;
    if (left < 0 && right <= 0) stop_x(b,left);
    else if (left >= 0 && right > 0) stop_x(b,right);
}
/* Keep to the surface, 0x88EFAE. Returns nonzero while supported, including the first unsupported pass. */
static int stick(struct body *b, const struct level *l, int *attr) {
    int q = quadrant(b->angle), p = plane(b), mask = q & 1 && b->angle == q*64 ? 8 : 0x7a;
    int w = b->w, h = b->h, x = px(b), y = py(b), found = 1, low = q == FLOOR || q == RIGHT;
    static const int8_t first[4][2] = {{1,1},{-1,1},{-1,-1},{1,-1}}, second[4][2] = {{-1,1},{-1,-1},{1,-1},{1,1}};
    struct hit one = sense(l,p,q,x+first[q][0]*w,y+first[q][1]*h,mask);
    struct hit two = sense(l,p,q,x+second[q][0]*w,y+second[q][1]*h,mask);
    int d = two.distance;
    *attr = two.attr;
    if (low ? d < one.distance : d > one.distance) two = one, *attr = one.attr;
    else if (d == one.distance) {
        two.angle = q*64;
        found = d != (low ? -128 : 127);
    }
    if (found) {
        move(q & 1 ? &b->x : &b->y,-two.distance);
        b->angle = two.angle;
    }
    /* The two conveyor surfaces read the flip bit of the tile under the chosen foot. */
    if (*attr == 4 && l->conveyor) *attr |= 0x100;
    if (*attr == 6 && l->belt) *attr |= 0x100;
    int was = b->status & GROUNDED;
    b->status = (b->status & ~GROUNDED) | (found ? GROUNDED : 0);
    return found || was;
}
static void along(const struct tables *t, const struct body *b, int32_t *x, int32_t *y) {
    int a = b->angle + (b->status & FACING ? 128 : 0);
    *x = cosine(t,a)*b->ground >> 6;
    *y = sine(t,a)*b->ground >> 6;
}
static void launch(struct body *b, const struct tables *t) { b->state = 8; along(t,b,&b->vx,&b->vy); }
/* Slope pull, 0x88F4A2 */
static void slope(struct body *b, const struct tables *t) {
    if (b->status & 0x100) return;
    if (b->ground < 8 && b->ground > -8) {
        uint8_t a = b->angle-0x21;
        if (a >= 0xbf) return;
        if (ANGLE(a-0x20) < 0x7f) {
            b->status &= ~GROUNDED;
            launch(b,t);
            return;
        }
    }
    int pull = sine(t,b->angle) >> 9;
    b->ground += b->status & FACING ? -pull : pull;
}
/* Velocity sum, limit and position, 0x88B6C8 */
static void integrate(struct body *b, const struct tables *t) {
    if (b->status & 0x200 && (uint16_t)b->ground < 0x500) b->ground = 0x500;
    int32_t vx = b->vx, vy = b->vy, x, y, limit = phys(t,b,4)*256;
    if (b->ground) {
        along(t,b,&x,&y);
        vx += x; vy += y;
        if (vx | vy) {
            vx += cosine(t,b->line)*b->tension >> 6;
            vy += sine(t,b->line)*b->tension >> 6;
        }
    }
    vx = vx < -limit ? -limit : vx > limit ? limit : vx;
    vy = vy < -limit ? -limit : vy > limit ? limit : vy;
    b->x += vx;
    b->y += vy;
}
/* Pick up the other player, 0x88B768 */
static int grab(struct world *w, int me, const struct tables *t) {
    struct body *b = &w->body[me], *o = &w->body[!me];
    if (w->control[me].source < 0 || !(w->control[me].pressed & 16) || !(w->flags & 1) || o->hidden) return 0;
    int reach = phys(t,b,18);
    if (b->items & POWER) {
        reach *= 2;
        if (b->items & SMALL) reach /= 2, reach -= reach/4;
    }
    if (abs16((int16_t)(py(b)-py(o))) >= reach || abs16((int16_t)(px(b)-px(o))) >= reach) return 0;
    b->state = 10;
    b->status &= ~16;
    return 1;
}
/* Jump, 0x88B846 */
static int jump(struct world *w, int me, const struct tables *t) {
    struct body *b = &w->body[me];
    struct control *c = &w->control[me];
    if (ability(t,b,2) & 1) { w->unported++; return 0; }
    if (!(ability(t,b,1) & 1)) return 0;
    if (c->source < 0 && (w->control[0].held & 16 || (!w->chase && c->source & 1))) return 0;
    if (!(c->pressed & 32)) return 0;
    motion_sound(w,0x5f);
    b->state = 4;
    b->frame = 0;
    b->status &= ~GROUNDED;
    int cs = cosine(t,b->angle), sn = sine(t,b->angle), strength = phys(t,b,22);
    if (b->items & POWER) {
        strength *= 2;
        if (b->items & SMALL) strength /= 4;
    }
    b->vx = ((b->status & FACING ? -cs : cs)*b->ground + sn*strength) >> 6;
    b->vy = (sn*b->ground - cs*strength) >> 6;
    return 1;
}
/* Ground pass shared by walking and rolling, 0x88A15C and 0x88A2BE */
static void surface(struct world *w, struct body *b, const struct tables *t) {
    int attr;
    slope(b,t);
    integrate(b,t);
    walls(b,&w->level);
    if (stick(b,&w->level,&attr)) {
        if (attr & 0x100) w->unported++;
        if (attr == 5) {
            b->state = 0x18;
            b->ground = 0x800;
            b->status = (b->status & ~FACING) | (b->angle & 128 ? FACING : 0);
            b->flip = !(b->status & FACING);
        }
    } else launch(b,t);
}
/* Walking pose from speed and slope, 0x88A01E */
static void walk_pose(struct body *b) {
    int speed = abs16(b->ground), base = 10;
    if (speed < 0x400) {
        speed >>= 4;
        b->frame += speed < 16 ? 16 : speed;
        base = 2;
    }
    int facing = b->status & FACING, a = facing ? ANGLE(b->angle-0x70) : ANGLE(0x10-b->angle);
    b->anim = base + (a>>4 & 6);
    b->flip = (a & 128 ? 3 : 0) ^ (facing ? 2 : 0);
}
/* Standing poses, 0x889E86. They feed the ledge check and the spin charge of the next pass. */
static void idle(struct body *b, const struct control *c, struct level *l) {
    int facing = !!(b->status & FACING);
    b->flip = facing;
    if (!(b->status & 0x400) && ANGLE(b->angle+0x10) < 0x20) {
        int x = px(b), y = py(b)+b->h;
        if (sense(l,plane(b),FLOOR,x,y,0x7a).distance == -128) {
            b->flip = !facing;
            b->anim = sense(l,plane(b),FLOOR,x+(facing ? -b->w : b->w),y,0x7a).distance == -128 ? 0x18 : 0x16;
            return;
        }
    }
    if (c->ydir > 0) {
        unsigned f = c->pressed & 2 ? 0x200 : b->frame;
        f = (f < 0x300 ? f : 0x300)+0x20;
        b->frame = (f & 0x1e0) | 0x200;
        b->anim = 0;
    } else if (c->ydir < 0) {
        b->anim = 0;
        b->frame = 0x400;
    } else {
        if (c->prev & 3) b->frame = 0;
        if (b->anim == 0x14) return;
        if (b->anim) b->frame = 0;
        b->anim = 0;
        if (b->frame & 0x80) b->anim = 0x14, b->frame = 0;
        else b->frame &= 0x1ff;
    }
}
/* Steering on the ground, 0x889DF2 to 0x88A0E2 */
static void steer(struct world *w, int me, const struct tables *t) {
    struct body *b = &w->body[me];
    struct control *c = &w->control[me];
    int accel = phys(t,b,6), turn = phys(t,b,8), facing = b->status & FACING, add;
    b->status &= ~0x4050;
    b->vx = b->vy = 0;
    if (b->anim == 0x1a) {
        b->flip = !facing;
        if (b->ground && abs16(b->ground) >= turn) b->ground += b->ground < 0 ? turn : -turn;
        else {
            b->ground = 0;
            b->anim = b->frame = 0;
            b->status ^= FACING;
            c->count = 0;
        }
        return;
    }
    if (c->source < 0 && w->control[0].held & 16) {
        b->ground = 0;
        if (w->stretch) {
            b->status = (b->status & ~FACING) | (ANGLE(b->line-0x40) & 128 ? 0 : FACING);
            b->state = 0x16;
        }
    } else if ((b->anim || (b->frame>>8 & 0xfe) != 2) && c->xdir) {
        int other = (b->status ^ c->xdir) & FACING, back = b->ground < 0 ? FACING : 0;
        if (back && ANGLE(b->angle+0x10) > 0x20) add = c->xdir;
        else if (other == back) {
            b->status ^= other;
            if (b->ground < 0) b->ground = -b->ground;
            add = b->items & SPEED ? 2*accel : accel;
        } else {
            add = abs16(b->ground);
            if (add >= turn) {
                if (b->ground < 0) b->ground = -b->ground, b->status ^= FACING;
                b->anim = 0x1a;
                b->frame = 0;
                motion_sound(w,0x2b);
                return;
            }
            b->status ^= other;
        }
        b->ground += add;
        walk_pose(b);
        return;
    }
    if (b->ground && abs16(b->ground) >= accel) {
        b->ground += b->ground < 0 ? accel : -accel;
        walk_pose(b);
        return;
    }
    b->ground = 0;
    idle(b,c,&w->level);
}
static void walk(struct world *w, int me, const struct tables *t) {
    struct body *b = &w->body[me];
    struct control *c = &w->control[me];
    steer(w,me,t);
    int crouched = b->state == 0x16;
    if (ability(t,b,1) & 4 && !crouched && !b->anim && (b->frame>>8 & 0xfe) == 2) {
        if (c->pressed & 32) {
            b->state = 0x10;
            b->charge = phys(t,b,24);
            motion_sound(w,0x6c);
            return;
        }
        crouched = 1;
    }
    if (!crouched) {
        if (ability(t,b,2) & 64 && b->ground && c->pressed & 2 && abs16(b->ground) > phys(t,b,6)) b->state = 6;
        if (grab(w,me,t) || jump(w,me,t)) return;
    }
    surface(w,b,t);
}
/* Rolling, 0x88A1E4 */
static void roll(struct world *w, int me, const struct tables *t) {
    struct body *b = &w->body[me];
    struct control *c = &w->control[me];
    int drag = phys(t,b,54), brake = 3*phys(t,b,6), stop = 0;
    b->anim = 0x12;
    b->status = (b->status | 16) & ~0x4040;
    b->vx = b->vy = 0;
    if (c->source < 0 && w->control[0].held & 16) b->ground = 0, stop = 1;
    else if (!c->xdir) {
        if (!b->ground || abs16(b->ground) < drag) stop = 1;
        else b->ground += b->ground < 0 ? drag : -drag, b->flip &= 4;
    } else if (abs16(b->ground) < brake) stop = 1;
    else if ((b->status ^ c->xdir ^ (b->ground < 0 ? FACING : 0)) & FACING)
        b->ground += b->ground < 0 ? brake : -brake, b->flip &= 4;
    if (stop) {
        b->ground = 0;
        if (b->status & 0x100) b->ground = 0x100;
        else b->flip = !!(b->status & FACING), b->state = 2;
    }
    if (grab(w,me,t) || jump(w,me,t)) return;
    surface(w,b,t);
}
/* Ceiling, floor and landing, 0x88F334 */
static void land(struct body *b, const struct level *l, const struct tables *t) {
    int p = plane(b), x = px(b), y = py(b), up = b->vy < 0;
    struct hit h;
    for (int pass = 0; pass < 2; pass++, up = 1) {
        if (up) {
            h = sense(l,p,CEILING,x-b->w,y-b->h,8);
            if (h.distance >= 0) h = sense(l,p,CEILING,x+b->w,y-b->h,8);
            if (h.distance < 0) {
                move(&b->y,-h.distance);
                b->vy = 0;
                return;
            }
            if (hi(b->vy) != -1) return;
        }
        h = sense(l,p,FLOOR,x+b->w,y+b->h,0x7a);
        if (h.distance < 0) h = sense(l,p,FLOOR,x-b->w,y+b->h,0x7a);
        if (h.distance >= 0) break;
        if (b->vy) return;
    }
    if (h.distance < 0) return;
    move(&b->y,-h.distance);
    b->angle = h.angle;
    int along = (cosine(t,b->angle)*hi(b->vx) >> 6) + (sine(t,b->angle)*hi(b->vy) >> 6);
    b->ground = b->status & FACING ? -along : along;
    b->state = b->status & 0x100 ? 6 : 2;
    b->anim = b->frame = 0;
}
/* Jumping and falling, 0x88A5BE and 0x88A6F2 */
static void air(struct world *w, int me, const struct tables *t) {
    struct body *b = &w->body[me];
    struct control *c = &w->control[me];
    int jumping = b->state == 4;
    if (jumping && b->vy >= 0) b->state = 8;
    b->vy += phys(t,b,10)*65536 + (uint16_t)phys(t,b,12);
    b->status = (b->status | 16) & ~(GROUNDED | 64);
    b->anim = 0x12;
    b->angle = 0;
    b->ground = 0;
    b->flip &= 5;
    if (!jumping && b->vy < 0 && ability(t,b,1) & 64) b->status &= ~0x4000;
    if (c->xdir) {
        b->status ^= (b->status ^ c->xdir) & FACING;
        b->vx += c->xdir < 0 ? -0x1000 : 0x1000;
    } else if (b->vx > -0x800 && b->vx < 0x800) b->vx = 0;
    else b->vx += b->vx < 0 ? 0x1000 : -0x1000;
    if (jumping && !(c->held & 32)) {
        int32_t cap = -phys(t,b,20)*256;
        if (b->vy < cap) b->vy = cap;
    }
    integrate(b,t);
    if (grab(w,me,t)) {
        b->state = 12;
        return;
    }
    if (c->pressed & 32 && c->source >= 0) {
        if (ability(t,b,1) & 0x30 || ability(t,b,2) & 0x89) w->unported++;
        else if (ability(t,b,1) & 64) {
            int was = b->status & 0x4000;
            b->status |= 0x4000;
            if (!was) {
                b->state = 0x24;
                b->anim = 0x40;
                b->frame = 0x200;
                b->vy = 0;
                return;
            }
        }
    }
    air_walls(b,&w->level);
    land(b,&w->level,t);
}
/* Spin charge, 0x88A8D4. Jump adds to it, letting go of down releases it. */
static void charge(struct world *w, int me, const struct tables *t) {
    struct body *b = &w->body[me];
    struct control *c = &w->control[me];
    int attr, low = phys(t,b,24), high = phys(t,b,26);
    b->status &= ~16;
    b->anim = 0x2e;
    b->frame += 0x100;
    b->flip = !!(b->status & FACING);
    b->charge -= b->charge >> 7;
    if (b->charge < low) b->charge = low;
    if (c->pressed & 32) {
        b->charge = b->charge+phys(t,b,28) < high ? b->charge+phys(t,b,28) : high;
        motion_sound(w,0x6c);
    }
    if (b->ground || b->tension || !(c->held & 2)) {
        b->ground = b->charge;
        b->state = 6;
        motion_sound(w,0x3c);
        return;
    }
    b->vy += phys(t,b,10)*65536 + (uint16_t)phys(t,b,12);
    integrate(b,t);
    walls(b,&w->level);
    stick(b,&w->level,&attr);
    if (b->status & GROUNDED) b->vy = 0;
}
/* A wall ahead of a glide, 0x88BB4A */
static void cling(struct world *w, int me) {
    struct body *b = &w->body[me];
    struct control *c = &w->control[me];
    if (c->source < 0 || !(c->held & 32) || !b->vx) return;
    int left = !(c->held & 8) && (c->held & 4 || b->vx < 0);
    int d = sense(&w->level,plane(b),left ? LEFT : RIGHT,px(b)+(left ? -b->w-1 : b->w+1),py(b),8).distance;
    if (d == (left ? 127 : -128)) return;
    if (left ? d >= 0 : d <= 0) {
        b->flip = left;
        b->status = (b->status & ~FACING) | (left ? FACING : 0);
        b->anim = 0x44;
        b->frame = 0;
        return;
    }
    move(&b->x,-d);
    b->ground = 0;
    b->vx = 0;
    b->state = 0x26;
    motion_sound(w,0x45);
}
/* Glide, 0x88AD1C */
static void glide(struct world *w, int me, const struct tables *t) {
    struct body *b = &w->body[me];
    struct control *c = &w->control[me];
    b->ground = 0;
    if (b->anim != 0x40 || b->frame >= 0x300) {
        b->anim = 0x42;
        if (b->frame >= 0x300 && c->xdir && (b->status ^ c->xdir) & FACING) {
            b->status ^= FACING;
            b->frame = 0;
        }
        int left = !!(b->status & FACING), push = phys(t,b,44)*256, top = phys(t,b,42)*256;
        b->vx += left ? -push : push;
        if (left ? b->vx < -top : b->vx > top) b->vx = left ? -top : top;
        b->flip &= 5;
        if (b->frame >= 0x300) b->flip = (b->flip & ~1) | left;
        if (!(c->held & 32)) {
            b->state = 8;
            return;
        }
    }
    b->vy = phys(t,b,46)*256;
    b->x += b->vx;
    b->y += b->vy;
    cling(w,me);
    land(b,&w->level,t);
    b->ground = 0;
}
/* On a wall, 0x88ADF8 */
static void climb(struct world *w, int me, const struct tables *t) {
    static const int8_t steps[5][2] = {{0,-6},{0,-24},{16,-12},{16,0},{0,4}};
    struct body *b = &w->body[me];
    struct control *c = &w->control[me];
    int left = !!(b->status & FACING), side = left ? LEFT : RIGHT, none = left ? 127 : -128;
    b->status &= ~16;
    b->ground = 0;
    b->vx = b->vy = 0;
    b->flip = left;
    if (b->anim != 0x48) {
        b->anim = c->ydir > 0 ? 0x46 : 0x44;
        if (!c->ydir) b->frame = 0x1c0;
        else b->vy = c->ydir < 0 ? -0x10000 : 0x20000;
        int x = px(b)+(left ? -b->w : b->w), y = py(b);
        struct hit h = sense(&w->level,plane(b),side,x,y,8);
        if (h.distance != none) {
            if (ANGLE(h.angle+8) & 0x30) {
                b->state = 8;
                return;
            }
            move(&b->x,-h.distance);
            if (c->pressed & 32) {
                motion_sound(w,0x5f);
                b->status ^= FACING;
                b->flip ^= 1;
                int a = (b->status & FACING ? -0x20 : 0x20)+0xc0, strength = phys(t,b,32);
                b->vx = cosine(t,a)*strength;
                b->vy = sine(t,a)*strength;
                b->state = 8;
                return;
            }
            integrate(b,t);
            land(b,&w->level,t);
            return;
        }
        /* Past the end of the wall: only the top edge can be climbed onto. */
        if (sense(&w->level,plane(b),side,x,y-16,8).distance != none
            || sense(&w->level,plane(b),side,x,y+16,8).distance == none || b->vy >= 0) {
            b->state = 8;
            return;
        }
        b->vy = 0;
        b->y = place((py(b) & ~15)+32,b->y);
        b->anim = 0x48;
        b->frame = 0;
    }
    int step = b->frame >> 8;
    if (step == 5) {
        b->state = 2;
        return;
    }
    if (b->frame & 255) return;
    move(&b->x,left ? -steps[step][0] : steps[step][0]);
    move(&b->y,steps[step][1]);
}
/* Stage bounds and speed limits, 0x928E7C and 0x928E0A */
static void bounds(const struct world *w, struct body *b) {
    const struct level *l = &w->level;
    if ((int16_t)(l->top+16) > py(b)) b->y = place(l->top+16,b->y), b->ground = 0, b->vy = 0;
    if (!(w->zone == 7 && w->act == 0 && b->status & GROUNDED && (uint16_t)px(b) < 0x80))
        if ((uint16_t)(l->left+16) > (uint16_t)px(b)) b->x = place(l->left+16,b->x), b->ground = 0, b->vx = 0;
    if ((uint16_t)(l->right+0x130) < (uint16_t)px(b)) b->x = place(l->right+0x130,b->x), b->ground = 0, b->vx = 0;
    b->vx = b->vx < -0x100000 ? -0x100000 : b->vx > 0x100000 ? 0x100000 : b->vx;
    if (b->vy < -0x100000) { b->vy = -0x100000; return; }
    if (b->vy > 0x100000) b->vy = 0x100000;
    b->ground = b->ground < -0x1000 ? -0x1000 : b->ground > 0x1000 ? 0x1000 : b->ground;
}
int motion_state(int state) { return state == 2 || state == 4 || state == 6 || state == 8 || state == 0x10 || state == 0x24 || state == 0x26; }
static void player(struct world *w, int me, const struct tables *t) {
    struct body *b = &w->body[me];
    if (!motion_state(b->state)) { w->unported++; return; }
    if (b->state == 2) walk(w,me,t);
    else if (b->state == 6) roll(w,me,t);
    else if (b->state == 0x10) charge(w,me,t);
    else if (b->state == 0x24) glide(w,me,t);
    else if (b->state == 0x26) climb(w,me,t);
    else air(w,me,t);
    b->status &= ~0x400;
    bounds(w,b);
}
/* Button mapping, 0x890438. Pad bits are Start A C B Right Left Down Up from bit 7. */
static uint8_t mapped(const struct tables *t, const struct control *c, uint8_t pad) {
    uint8_t out = 0;
    for (int i=0; i<8; i++) if (pad & 128>>i) out |= t->buttons[c->map+i];
    return out;
}
static void press(struct control *c, const struct tables *t, uint8_t held) {
    c->prev = c->held;
    c->held = held;
    if (held != c->prev) c->count = 0;
    c->count++;
    c->pressed = held & (held ^ c->prev);
    c->dir = t->dirs[held & 15];
    c->ydir = held & 1 ? -1 : held & 2 ? 1 : 0;
    c->xdir = held & 4 ? -1 : held & 8 ? 1 : 0;
}
static void controls(struct world *w, const struct tables *t, const struct input *in) {
    struct body *a = &w->body[0], *b = &w->body[1];
    int locked = a->status & 0x2000;
    uint8_t held = mapped(t,&w->control[0],in->pad[0]);
    if (w->flags & 128) held = in->demo;
    if (held & 128 && w->flags & 128) w->flags &= ~128;     /* Start in the demo script ends the demo */
    if (!(w->flags & 128)) {
        a->status &= ~0x2000;
        if (locked) held = 0;
    }
    int at = w->ringpos & 15;
    w->delayed = w->ring[at];
    w->ring[at] = held;
    w->ringpos++;
    press(&w->control[0],t,held);
    locked = b->status & 0x2000;
    b->status &= ~0x2000;
    if (locked) held = 0;
    else if (w->control[1].source >= 0) held = mapped(t,&w->control[1],in->pad[1]);
    else {
        /* CPU partner: replay the leader 16 passes late, or run toward the leader while chasing. */
        held = w->delayed & 63;
        int16_t dx = px(a)-px(b), dy = py(a)+a->h-(py(b)+b->h)+4;
        int far = abs16(dx) & 0xffe0;
        if (!far && dy >= 0) w->chase = 0;
        if (w->chase) {
            w->chase--;
            held &= 0xd0;
            if (dy < 0 && !(w->chase & 32)) held |= 32;
            held |= dx < 0 ? 4 : 8;
        } else if (!(far & 0xffc0) && b->status & GROUNDED) held &= 0xd3;
    }
    press(&w->control[1],t,held);
}
/* Angle by table search, 0x8F59DC */
static uint8_t bearing(const struct tables *t, int x0, int y0, int x1, int y1) {
    int16_t dx = x1-x0, dy = y1-y0;
    if (!dx) return dy < 0 ? 0xc0 : 0x40;
    if (!dy) return dx < 0 ? 0x80 : 0;
    uint32_t top = (uint32_t)abs16(dy)<<8, q = top/(uint16_t)abs16(dx);
    if (q > 0xffff) q = top & 0xffff;           /* DIVU leaves the dividend on overflow */
    int low = 0, high = 63;
    while (high-low > 1) {
        int m = (low+high) >> 1;
        if (q < (uint16_t)be(t->tangent+2*m)) high = m; else low = m;
    }
    return (dx < 0 ? 128 : 0) + ((dx < 0) != (dy < 0) ? -high : high);
}
/* 0x9286D0: floor of the root, or 256 when the square needs more than 16 bits */
static int span(int x0, int y0, int x1, int y1) {
    int16_t dx = x0-x1, dy = y0-y1;
    uint32_t n = (uint32_t)(dx*dx)+(uint32_t)(dy*dy), root = 0;
    if (n >> 16) return 256;
    for (int bit = 128; bit; bit >>= 1) if ((root+bit)*(root+bit) <= n) root += bit;
    return root;
}
/* Hard limit of the tether, 0x891BDA */
static void restrain(struct world *w, const struct tables *t, int reach, const int part[3]) {
    struct body *a = &w->body[0], *b = &w->body[1];
    int free_b = a->status & GROUNDED && !(b->status & GROUNDED);
    int bend = w->wrap[0][0] ? w->wrap[1][0] ? 2 : 1 : 0;
    if (!bend) {
        int32_t dx = cosine(t,b->line)*reach*4, dy = sine(t,b->line)*reach*4;
        if (free_b) b->x = a->x-dx, b->y = a->y-dy;
        else a->x = b->x+dx, a->y = b->y+dy;
        return;
    }
    struct body *m = free_b ? b : a;
    const int16_t *from = w->wrap[free_b && bend == 2];
    /* part: middle, partner end, leader end */
    int left = reach-(bend == 2 ? part[0] : 0)-(free_b ? part[2] : part[1]);
    m->x = place(from[0]+hi(cosine(t,m->line+128)*(int16_t)(left*4)),m->x);
    m->y = place(from[1]+hi(sine(t,m->line+128)*(int16_t)(left*4)),m->y);
}
/* Pull on one end, 0x8913A4 and 0x891494 */
static void pull(struct world *w, int me, int force, const struct tables *t) {
    struct body *b = &w->body[me];
    int anchored = w->control[0].held & 16, human = w->control[1].source >= 0;
    if (me == 0) {
        int skip = w->control[0].map == 0x10 || b->state == 0x32;
        if ((!skip && w->control[0].held & 32) || w->control[0].held & 15) { b->tension = force; return; }
    } else if (human ? w->control[1].held & 15 : anchored) { b->tension = force; return; }
    if (!(b->status & GROUNDED)) {
        b->vx += cosine(t,b->line)*force >> 6;
        b->vy += sine(t,b->line)*force >> 6;
        return;
    }
    if (me == 0 && !(human ? w->control[1].held & 15 : anchored)) { b->tension = force; return; }
    uint8_t d = b->line-b->angle;
    if (d >= 0xa0 && d <= 0xe0) {
        if (w->body[0].status & 0x200) { b->tension = force; return; }     /* The original tests the leader for both */
        int a = b->angle + (b->status & FACING ? 128 : 0);
        b->state = 8;
        b->vx = (cosine(t,a)*b->ground + cosine(t,b->line)*force) >> 6;
        b->vy = (sine(t,a)*b->ground + sine(t,b->line)*force) >> 6;
        return;
    }
    int change = cosine(t,d)*force*4 >> 16;
    b->ground += b->status & FACING ? -change : change;
}
static void rope(struct world *w, const struct tables *t, const struct input *in) {
    struct body *a = &w->body[0], *b = &w->body[1];
    a->tension = b->tension = 0;
    if (b->state == 0x1a || !w->tether || !(w->flags & 4)) {
        w->wrap[0][0] = w->wrap[1][0] = 0;
        w->flags |= 4;
        return;
    }
    for (int i=0; i<4; i++) w->wrap[i/2][i%2] = in->wrap[i/2][i%2];
    const int16_t *p = w->wrap[0], *q = w->wrap[1];
    int ax = px(a), ay = py(a), bx = px(b), by = py(b), part[3] = {0,0,0};
    if (!p[0]) {
        a->line = bearing(t,ax,ay,bx,by);
        b->line = a->line+128;
        part[2] = span(ax,ay,bx,by);
    } else {
        a->line = bearing(t,ax,ay,p[0],p[1]);
        part[2] = span(ax,ay,p[0],p[1]);
        if (q[0]) part[0] = span(p[0],p[1],q[0],q[1]); else q = p;
        b->line = bearing(t,q[0],q[1],bx,by)+128;
        part[1] = span(q[0],q[1],bx,by);
    }
    int rest = be(t->rope), most = be(t->rope+2), over = part[0]+part[1]+part[2]-rest;
    w->length = rest+over;
    w->stretch = 0;
    if (over < 0) return;
    w->stretch = over;
    if (over >= most) {
        w->stretch = -1;
        over = most;
        w->length = rest+most;
        restrain(w,t,rest+most,part);
    }
    int force = t->rope[4+over]+1;
    if (w->stretch >= 0) w->stretch = force;
    pull(w,0,force*8,t);
    pull(w,1,force*8,t);
}
/* Dead zone, 0x928BAE */
static int16_t chase(int16_t now, int target) {
    int16_t d = target-now;
    return d < -8 ? target+8 : d > 8 ? target-8 : now;
}
/* Recall button, 0x891B72. The recall itself is not in the slice. */
static int recall(const struct world *w, int me) {
    const struct control *c = &w->control[me];
    int a = w->body[0].state, b = w->body[1].state;
    return !(w->zone == 7 && w->act == 0) && c->pressed & 64 && !(c->held & 48)
        && a != 0x14 && a != 0x1a && b != 0x14 && b != 0x1a;
}
static void camera(struct world *w, const struct input *in, const struct tables *t) {
    struct body *a = &w->body[0], *b = &w->body[1];
    if (w->follow && w->tether && (recall(w,0) || recall(w,1))) { w->unported++; return; }
    if (!w->follow) {
        w->camx = w->viewx;
        w->camy = w->viewy;
        w->wrap[0][0] = w->wrap[1][0] = 0;
        return;
    }
    if (!(w->flags & 1)) {
        if (a->state == 0x14) a = b;
        w->camx = chase(w->camx,px(a)-160);
        w->camy = chase(w->camy,py(a)-112);
        w->body[0].tension = w->body[1].tension = 0;
        w->length = 0xff;
        return;
    }
    int x = px(a)+((int16_t)(px(b)-px(a))>>1)-160, y = py(a)+((int16_t)(py(b)-py(a))>>1)-112;
    const struct control *c = !a->anim && w->control[0].held & 3 ? &w->control[0]
        : w->control[1].source >= 0 && !b->anim && w->control[1].held & 3 ? &w->control[1] : 0;
    if (c && (int16_t)(c->count-128) >= 0) {
        int d = c->count-128;
        d = 2*(d < 48 ? d : 47);
        y += c->held & 1 ? -d : d;
    }
    x = chase(w->camx,x);
    y = chase(w->camy,y);
    if (!(w->flags & 16)) w->camx = x, w->camy = y;
    if (w->tether) w->flags &= ~16;
    if (w->level.wraps) w->unported++;
    rope(w,t,in);
}
void motion_controls(struct world *w, const struct tables *t, const struct input *in) { controls(w,t,in); }
void motion_camera(struct world *w, const struct tables *t, const struct input *in) { camera(w,in,t); }
void motion_players(struct world *w, const struct tables *t, const struct input *in) {
    w->asks = 0;
    w->flags &= ~32;            /* The pause check at 0x884DAC consumes its one-pass block. */
    camera(w,in,t);
    w->tether = 1;
    player(w,0,t);
    if (w->flags & 1) player(w,1,t);
}
void motion_step(struct world *w, const struct tables *t, const struct input *in) {
    controls(w,t,in);
    motion_players(w,t,in);
}
