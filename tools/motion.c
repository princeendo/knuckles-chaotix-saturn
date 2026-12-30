/* Replays saturn/slice/motion.c against checkpoints from trace.sh with MID=1. Tolerance is zero for every field.
   Usage: motion tables.bin capture-dir ... [-e first count out.bin]   (-e writes a private Saturn replay) */
#include "../saturn/slice/snapshot.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const struct { const char *name; int at, size; } fields[] = {
    {"camera x",0,2},{"camera y",2,2},{"tether length",4,2},{"tether stretch",6,2},{"flags",8,1},{"chase",9,1},{"delay",10,2},
    {"x",12,4},{"y",16,4},{"vx",20,4},{"vy",24,4},{"ground",28,2},{"tension",30,2},{"status",32,2},{"state",34,1},
    {"angle",35,1},{"line",36,1},{"anim",37,1},{"held",38,1},{"pressed",39,1},{"count",40,2},{"direction",42,2}};
enum { FIELDS = sizeof fields/sizeof *fields };

static uint8_t *load(const char *dir, const char *name, size_t *n) {
    char path[512];
    snprintf(path,sizeof path,"%s%s%s",dir,*dir ? "/" : "",name);
    FILE *f = fopen(path,"rb");
    if (!f || fseek(f,0,SEEK_END)) { perror(path); exit(2); }
    *n = ftell(f);
    rewind(f);
    uint8_t *p = malloc(*n);
    if (!p || fread(p,1,*n,f) != *n) exit(2);
    fclose(f);
    return p;
}
static uint32_t tag(const uint8_t *p) { return p[0] | p[1]<<8 | p[2]<<16 | (uint32_t)p[3]<<24; }
/* PicoDrive keeps work RAM as host little-endian words */
static void order(uint8_t *p, size_t n) {
    for (size_t r=0; r<n; r+=65540) for (size_t i=4; i<65540; i+=2) {
        uint8_t t = p[r+i]; p[r+i] = p[r+i+1]; p[r+i+1] = t;
    }
}
static int stage(const uint8_t *r) { int m = r[0xdfde]<<8 | r[0xdfdf]; return m == 0x18 || m == 0x38 || m == 0x58; }
static int compare(const uint8_t *a, const uint8_t *b, unsigned *miss, char *first) {
    int bad = 0;
    for (int f=0; f<FIELDS; f++) for (int s=0; s<(f<7 ? 1 : 2); s++) {
        int at = fields[f].at + 32*s;
        if (!memcmp(a+at,b+at,fields[f].size)) continue;
        if (!bad++ && first) snprintf(first,64,"%s[%d]",fields[f].name,s);
        if (miss) miss[f]++;
    }
    return bad;
}
int main(int argc, char **argv) {
    if (argc < 3) return 2;
    size_t n, m;
    struct tables t;
    uint8_t *data = load("",argv[1],&n);
    if (n != 1536+8448) { fprintf(stderr,"bad table file\n"); return 2; }
    motion_tables(&t,data);
    int failed = 0;
    for (int arg=2; arg<argc && argv[arg][0] != '-'; arg++) {
        uint8_t *ram = load(argv[arg],"ram.bin",&n), *mid = load(argv[arg],"mid.bin",&m);
        if (n%65540 || m%65540) { fprintf(stderr,"truncated capture\n"); return 2; }
        order(ram,n); order(mid,m);
        unsigned total[16][2] = {{0}}, miss[FIELDS] = {0}, touched[FIELDS] = {0}, outside = 0, passes = 0, skipped = 0, cards = 0;
        int shown = 0;
        unsigned run = 0, longest = 0, begin = 0, runs = 0, moved = 0;
        struct world live = {0};
        FILE *out = NULL;
        unsigned start = 0, count = 0;
        if (arg+4 < argc && !strcmp(argv[arg+1],"-e")) {
            start = atoi(argv[arg+2]); count = atoi(argv[arg+3]);
            out = fopen(argv[arg+4],"wb");
            if (!out) return 2;
        }
        for (size_t i=0; i<m; i+=65540) {
            size_t at = tag(mid+i);
            if (at >= n/65540) return 2;
            const uint8_t *before = ram+at*65540+4, *after = mid+i+4;
            struct world w, want;
            struct input in;
            if (!stage(before) || memcmp(before+0xe034,after+0xe034,4) || !snapshot_world(&w,before) || !snapshot_world(&want,after)) { skipped++; run = 0; continue; }
            snapshot_input(&in,after);
            w.level.down = data+1536; w.level.across = data+1536+4096; w.level.angles = data+1536+8192;
            int solo = !(w.flags & 1), a = w.body[0].state, b = solo ? 2 : w.body[1].state;
            uint8_t got[DIGEST], goal[DIGEST], old[DIGEST], own[DIGEST];
            passes++;
            /* Continue from our own previous result unless a stage object or unported code touched the players. */
            snapshot_digest(old,&w);
            struct world carry = w;
            if (run) {
                snapshot_digest(own,&live);
                if (compare(own,old,touched,NULL)) { run = 0; moved++; }
                else {
                    /* Take motion from the slice; animation, box, items and level from the checkpoint. */
                    for (int s=0; s<2; s++) {
                        struct body *d = &carry.body[s], *q = &live.body[s];
                        d->x = q->x; d->y = q->y; d->vx = q->vx; d->vy = q->vy; d->ground = q->ground; d->tension = q->tension;
                        d->status = q->status; d->state = q->state; d->angle = q->angle; d->line = q->line;
                        carry.control[s] = live.control[s];
                    }
                    carry.camx = live.camx; carry.camy = live.camy; carry.length = live.length; carry.stretch = live.stretch;
                    carry.flags = live.flags; memcpy(carry.ring,live.ring,16); carry.ringpos = live.ringpos;
                    carry.delayed = live.delayed; carry.chase = live.chase; carry.tether = live.tether;
                }
            }
            /* The title card script moves the players itself and clears both hold counters, which input never leaves at zero. */
            if (!(after[0xe052] | after[0xe053] | after[0xe062] | after[0xe063])) { cards++; run = 0; continue; }
            if (!motion_state(a) || !motion_state(b)) { outside++; run = 0; continue; }
            motion_step(&w,&t,&in);
            snapshot_digest(goal,&want);
            if (w.unported) { outside++; run = 0; continue; }
            snapshot_digest(got,&w);
            char first[64] = "";
            int bad = compare(got,goal,miss,first);
            total[a][0]++; total[a][1] += !bad;
            if (bad) {
                failed = 1;
                if (shown++ < (getenv("SHOW") ? atoi(getenv("SHOW")) : 3)) {
                    printf("  frame %u state %x/%x first %s\n",tag(ram+at*65540),a,b,first);
                    if (getenv("SHOW")) for (int k=0; k<3; k++) {
                        for (int z=0; z<DIGEST; z++) printf("%02x%s",(k == 0 ? old : k == 1 ? goal : got)[z],z==11||z==43 ? " | " : z%2 ? " " : "");
                        puts(k == 0 ? " before" : k == 1 ? " expected" : " slice");
                    }
                }
            }
            if (out && at >= start && at < start+count) {
                uint8_t rec[128] = {in.pad[0],in.pad[1],in.demo};
                for (int k=0; k<4; k++) rec[4+2*k] = in.wrap[k/2][k%2]>>8, rec[5+2*k] = in.wrap[k/2][k%2];
                for (int s=0; s<2; s++) {
                    uint8_t *p = rec+12+16*s;
                    const struct body *q = &carry.body[s];
                    p[0] = q->anim; p[1] = q->frame>>8; p[2] = q->frame; p[3] = q->w; p[4] = q->h; p[5] = q->items; p[6] = q->hidden; p[7] = q->flip;
                    p[8] = q->character;
                }
                memcpy(rec+48,goal,DIGEST);
                if (at == start) fwrite(before,1,65536,out);
                else if (!run) { fprintf(stderr,"replay window is not continuous at %zu\n",at); return 3; }
                fwrite(rec,1,sizeof rec,out);
            }
            motion_step(&carry,&t,&in);
            snapshot_digest(own,&carry);
            if (compare(own,goal,NULL,NULL)) run = 0;
            else { if (!run++) runs++; if (run > longest) longest = run, begin = at+1-run; live = carry; }
        }
        printf("%s: %u passes, %u title card, %u outside the slice, %u other modes\n",argv[arg],passes,cards,outside,skipped);
        for (int s=0; s<16; s++) if (total[s][0]) printf("  leader state %x: %u/%u exact\n",s,total[s][1],total[s][0]);
        for (int f=0; f<FIELDS; f++) if (miss[f]) printf("  mismatched %s: %u\n",fields[f].name,miss[f]);
        printf("  free running: longest %u passes from record %u, %u runs, %u ended by stage objects\n",longest,begin,runs,moved);
        for (int f=0; f<FIELDS; f++) if (touched[f]) printf("    objects changed %s: %u\n",fields[f].name,touched[f]);
        if (out) { fclose(out); arg += 4; }
        free(ram); free(mid);
    }
    return failed;
}
