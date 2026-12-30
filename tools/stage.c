/* Runs saturn/stage/stage.c from one captured state with only the captured pads, and compares every later pass.
   Usage: stage pack-folder capture-dir first count [log]   (log gets the pads and the digest that the Saturn program must reach) */
#include "../saturn/stage/stage.h"
#include "../saturn/common/pack.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint8_t *load(const char *dir, const char *name, size_t *n) {
    char path[512];
    snprintf(path,sizeof path,"%s/%s",dir,name);
    FILE *f = fopen(path,"rb");
    if (!f || fseek(f,0,SEEK_END)) { perror(path); exit(2); }
    *n = ftell(f);
    rewind(f);
    uint8_t *p = malloc(*n);
    if (!p || fread(p,1,*n,f) != *n) exit(2);
    fclose(f);
    return p;
}
/* Sound effects the original asked for, from events.csv, in order */
static struct { unsigned frame, number; } asked[4096];
static unsigned asks(const char *dir) {
    char path[512], line[128];
    unsigned n = 0, f, v;
    snprintf(path,sizeof path,"%s/events.csv",dir);
    FILE *in = fopen(path,"r");
    if (!in) { perror(path); exit(2); }
    while (fgets(line,sizeof line,in)) if (sscanf(line,"%u,w,0,%*x,a01c0%*c,%x",&f,&v) == 2 && v >= 0x2a && v < 0x80) {
        if (n == 4096) exit(2);
        asked[n].frame = f; asked[n++].number = v;
    }
    fclose(in);
    return n;
}
static unsigned frame(const uint8_t *r) { return r[-4] | r[-3]<<8 | r[-2]<<16 | (unsigned)r[-1]<<24; }
static unsigned word(const uint8_t *r, unsigned a) { return r[a]<<8 | r[a+1]; }
int main(int argc, char **argv) {
    if (argc != 5 && argc != 6) return 2;
    size_t n, m;
    uint8_t *ram = load(argv[2],"ram.bin",&n), *anim = load(argv[1],"ANIM",&m), *tables = load(argv[1],"TABL",&m), *poses = load(argv[1],"POSE",&m);
    unsigned first = atoi(argv[3]), count = atoi(argv[4]);
    if (n%65540 || n/65540 < first+count+1) return 2;
    for (size_t r=0; r<n; r+=65540) for (size_t i=4; i<65540; i+=2) { uint8_t t = ram[r+i]; ram[r+i] = ram[r+i+1]; ram[r+i+1] = t; }
    static struct stage s;
    if (!stage_start(&s,ram+first*65540+4,tables,(void *)anim,word(poses,0),word(poses,4))) { puts("bad start"); return 1; }
    unsigned shown = 0, bad = 0, crc = 0, sounds = asks(argv[2]), next = 0, heard = 0;
    while (next < sounds && asked[next].frame < frame(ram+first*65540+4)) next++;
    uint8_t pads[4096] = {count>>8,count}, digest[STAGE_DIGEST];
    if (count > sizeof pads-8) return 2;
    for (unsigned i=1; i<=count; i++) {
        const uint8_t *r = ram+(first+i)*65540+4, *o = r+word(r,0xe034);
        struct input in;
        snapshot_input(&in,r);
        stage_step(&s,&in);
        pads[7+i] = in.pad[0];
        stage_digest(digest,&s);
        crc = pack_crc(crc,digest,sizeof digest);
        struct world want;
        uint8_t got[DIGEST], goal[DIGEST];
        if (!snapshot_world(&want,r)) return 1;
        snapshot_digest(got,&s.world); snapshot_digest(goal,&want);
        const struct body *b = &s.world.body[0], *g = &want.body[0];
        char why[512] = "";
        #define SAME(name,a,b) if ((int)(a) != (int)(b)) snprintf(why+strlen(why),sizeof why-strlen(why)," %s %d not %d",name,(int)(a),(int)(b))
        if (memcmp(got,goal,DIGEST)) strcat(why," movement");
        SAME("anim",b->anim,g->anim); SAME("frame",b->frame,g->frame); SAME("w",b->w,g->w); SAME("h",b->h,g->h); SAME("flip",b->flip,g->flip);
        SAME("scroll x",s.x,(int16_t)word(r,0xc1de)); SAME("scroll y",s.y,(int16_t)word(r,0xc1ee)); SAME("back y",s.backy,(int16_t)word(r,0xc22e));
        for (int y=0; y<224; y++) {
            int have = (int16_t)(s.strip[s.script->strips[(s.backy+y)>>3 & 63]]>>16), need = (int16_t)word(r,0xc360+4*y);
            if (have != need) { SAME("line",have,need); break; }
        }
        SAME("colour step",s.cycle,r[0xaa38]);
        struct piece p[PIECES];
        stage_sprites(&s,p);
        const uint8_t *h = r+word(o,0);
        SAME("ring shown",p[1].shown,h[5]>>7);
        if (p[1].shown) {
            SAME("ring x",p[1].x,(int16_t)(word(h,8)-word(r,0xdfe8))); SAME("ring y",p[1].y,(int16_t)(word(h,12)-word(r,0xdfea)));
            SAME("ring picture",p[1].art-ART_RING,word(h,0x26)>>2 & 255); SAME("ring flip",p[1].flip,h[0x21]);
        }
        unsigned speck = 2;
        for (unsigned q = word(r,0xe02e); q; q = word(r,q)) if (word(r,q+6) == 0x2000 && r[q+5] & 128) {
            while (speck < 2+SPECKS && !p[speck].shown) speck++;
            if (speck == 2+SPECKS) { strcat(why," missing dust"); break; }
            SAME("dust x",p[speck].x,(int16_t)(word(r,q+8)-word(r,0xdfe8))); SAME("dust y",p[speck].y,(int16_t)(word(r,q+12)-word(r,0xdfea)));
            SAME("dust picture",p[speck].art-ART_DUST+26,r[q+0x20]);
            speck++;
        }
        SAME("rings",s.rings,word(r,0xe008));
        SAME("clock",s.clock,(word(r,0xe010)>>12)*3600+(word(r,0xe010)>>6 & 63)*60+(word(r,0xe010) & 63));
        /* A pass starts in the video frame in which the last one ended, so its sounds may carry either number. */
        for (int k=0; k<s.world.asks; k++, heard++) {
            int fits = next < sounds && asked[next].frame >= frame(r-65540) && asked[next].frame <= frame(r);
            SAME("sound",s.world.asked[k],fits ? asked[next].number : 0);
            next += fits;
        }
        while (next < sounds && asked[next].frame < frame(r)) SAME("missing sound",0,asked[next++].number);
        /* The original's rings and sparkles are in its sprite table. */
        struct piece c[COINS];
        stage_rings(&s,c);
        for (unsigned k=0, n=0; n<80; n++) {
            const uint8_t *e = r + 0xca9e + 8*k;
            unsigned tile = word(e,4), t = tile & 0x7ff, spark = t == 0x794;
            int wide = e[2]>>2 & 3 ? 8 : 4, x = (word(e,6) & 0x1ff)-128+wide, y = (int)(word(e,0) & 0x3ff)-128+8, found = 0;
            if ((spark || (t >= 0x798 && t <= 0x7a6)) && x > -8 && x < 328 && y > -8 && y < 232) {
                int art = spark ? ART_SPARK : ART_COIN+(t < 0x7a4 ? (t-0x798)/4 : 3+(t-0x7a4)/2);
                for (int j=0; j<COINS; j++) if (c[j].shown && c[j].x == x && c[j].y == y && c[j].art == art && c[j].flip == (tile>>11 & 3)) { c[j].shown = 0; found = 1; break; }
                if (!found) SAME("missing coin at",x,-9999);
            }
            if (!(k = e[3] & 127)) break;
        }
        for (int j=0; j<COINS; j++) if (c[j].shown && c[j].x > -8 && c[j].x < 328 && c[j].y > -8 && c[j].y < 232) { SAME("extra coin at",c[j].x,-9999); break; }
        SAME("PAUSE",p[2+SPECKS].shown ? p[2+SPECKS].shrink : 0,r[0xaf0d] & 128 ? word(r,0xaf44) : 0);
        while (speck < 2+SPECKS) if (p[speck++].shown) strcat(why," extra dust");
        if (s.world.unported) strcat(why," unported");
        if (*why) { bad++; if (shown++ < 6) printf("  pass %u:%s\n",i,why); if (memcmp(got,goal,DIGEST)) { printf("  stopped at pass %u\n",i); return 1; } }
    }
    printf("%s: %u of %u passes exact with pads only, %u rings, %u sounds\n",argv[2],count-bad,count,s.rings,heard);
    if (argc == 6) {
        for (int i=0; i<4; i++) pads[4+i] = crc >> (24-8*i);
        FILE *f = fopen(argv[5],"wb");
        if (!f || fwrite(pads,8+count,1,f) != 1 || fclose(f)) return 2;
    }
    return bad != 0;
}
