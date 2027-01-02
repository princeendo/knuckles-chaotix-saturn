/* Runs the C made by tools/m68c.py from the memory saved after the players moved, up to the end of the pass, and compares
   all 64 KiB of work RAM with the original's. Usage: m68c_check rom mid.bin ram.bin [passes to print [first step count]]
   The last three print the CRC of all memory after chosen passes, for tools/objects.py. */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "../saturn/engine/video.c"
#define GAME_MISSING
#include "../saturn/engine/game.c"
enum { RECORD = 65540 };
#define ram game_ram
static u8 want[65536], start[65536], *image;
const u8 *game_rom;
static int phase = 2;                                       /* 4: the bonus stage's own part. 8: the way back from it. 1: a stage is loading, before its title card's second part. For tools/cover.py */
static u32 tell[64]; static int told, busy_passes;
/* The SH-2 was late (game_late) where the recording shows that the interrupt at 8831AE skipped its work: no count at FFE006. */
/* Cells and maps, colours, scroll values, as in capture-trace's video.bin */
enum { VIDEO = 65536 + 256 };
static u16 shown[VIDEO/2], *seen;
void video_put(int kind, u32 at, u32 v) { shown[(kind == VIDEO_TILES ? 0 : kind == VIDEO_COLOURS ? 65536 : 65536+128)/2 + at/2] = v; }
/* Display lists, walked as saturn/engine/picture.c does, to find commands that it does not know. */
static u8 list[2048]; static u32 list_size, other[256]; static u8 icons[3];
static u8 groups[256];                                      /* pictures the lists name: 1 in a stage, 2 in the World Entrance, 4 in the bonus stage, 8 outside the stages. For tools/cover.py */
static u8 poses[16][256];                                   /* and the pictures of characters in the last of them: too many to have whole groups there */
static void list_end(void) {
    for (u32 p=0; p<list_size && list[p];) {
        int c = list[p];
        static const u8 size[32] = {[1]=12,[7]=10,[9]=10,[21]=4,[6]=6,[10]=4,[11]=4,[12]=14,[13]=8,[14]=8,[16]=24,[17]=10,[18]=16,[20]=10,[23]=12,[25]=2,[26]=4};
        if (c == 1 || c == 23 || c == 13 || c == 14 || c == 16 || c == 18) groups[list[p+1]] |= phase == 16 ? 8 : phase == 4 ? 4 : game_ram[0xdff3] == 7 ? 2 : 1;
        if (phase == 16 && (c == 1 || c == 23) && list[p+1] < 16) poses[list[p+1]][list[p+2]] = 1;
        if (!other[c]++ && getenv("LISTS")) { printf("list command %d:",c); for (int i=0; i<28; i++) printf(" %02x",list[p+i]); puts(""); }
        if (c == 25) groups[81] |= 3;                       /* the round opening, which goes on into the World Entrance */
        if (c == 19) { for (p++; p<list_size && list[p]!=0xff; p+=2) groups[list[p]] |= phase == 16 ? 8 : game_ram[0xdff3] == 7 ? 2 : 1; p += 2-(p&1); continue; }
        if (c != 15 && (c > 26 || !size[c])) break;
        if (c == 26) for (int i=1; i<4; i++) icons[i-1] |= list[p+i];
        p += c == 15 ? 2+4*list[p+1] : c == 10 ? 4+4*list[p+3] : c == 11 ? 4+6*list[p+3] : c == 17 && list[p+1] ? 8 : size[c];
    }
    list_size = 0;
}
void game_list(u32 a, u32 v) {
    if (a == 0xa15110) list_end();
    else if (list_size < sizeof list) { list[list_size++] = v>>8; list[list_size++] = v; }        /* words */
}
static u32 asked[256];
static unsigned pauses, resumes; void game_pause(int on) { if (on) pauses++; else resumes++; }
void game_sound(int n) { if (getenv("SONGS") && n < 0x2a) printf("song %02x\n",n); asked[n & 255]++; }
void video_mode(u32 reg, u32 v) { (void)reg; (void)v; }
void video_copy(u32 at, const u8 *from, u32 words) { while (words--) shown[at/2] = get16(from), at += 2, from += 2; }
void missing(u32 a) { game_lost = a; game_lost_count++; for (int i=0; i<told; i++) if (tell[i] == a) return; if (told < 64) tell[told++] = a, printf("missing %x\n",a); }
static u32 crc_more(u32 c, const u8 *p, u32 n) { c = ~c; while (n--) { c ^= *p++; for (int i=0; i<8; i++) c = c>>1 ^ (c&1 ? 0xedb88320u : 0); } return ~c; }
static u32 crc32(const u8 *p, u32 n) { return crc_more(0,p,n); }
static u32 load(const u8 *r, u8 *to) { for (int i=0; i<65536; i++) to[i] = r[4+(i^1)]; return r[0] | r[1]<<8 | r[2]<<16 | (u32)r[3]<<24; }
static u8 *file(const char *p, size_t *n) {
    FILE *f = fopen(p,"rb"); u8 *b;
    if (!f || fseek(f,0,SEEK_END)) { perror(p); exit(2); }
    *n = ftell(f); rewind(f); b = malloc(*n + 1);
    if (!b || fread(b,1,*n,f) != *n) exit(2);
    fclose(f); return b;
}
static void late(int sig) { (void)sig; printf("endless loop near return address %x, a7 %x\n",(unsigned)(ram[cpu.a[7]&0xffff]<<24|ram[(cpu.a[7]+1)&0xffff]<<16|ram[(cpu.a[7]+2)&0xffff]<<8|ram[(cpu.a[7]+3)&0xffff]),cpu.a[7]); for (u32 a=cpu.a[7]; a<0xff0200; a+=2) printf("%02x%02x ",ram[a&0xffff],ram[(a+1)&0xffff]); puts(""); exit(3); }
/* FREE=pass: memory is loaded once and the code then runs on alone. Only the held buttons, the busy bit and the frame of the
   interrupt come from the recording. Stops at the first difference. */
static int run_free(const u8 *end, size_t n, size_t first) {
    size_t i = first;
    load(end+i*RECORD,ram);
    unsigned mode = get16(ram+0xdfde), video = 0;
    FILE *log = getenv("LOG") ? fopen(getenv("LOG"),"wb") : NULL;
    if (seen) memcpy(shown,(u8 *)seen+i*VIDEO,VIDEO);
    for (; i+1 < n; i++) {
        load(end+(i+1)*RECORD,want);
        if (get16(want+0xdfde) != mode) break;
        game_held[0] = want[0xc13c]; game_held[1] = want[0xc14c];
        game_late = get16(ram+0xe006) == get16(want+0xe006);
        int late = game_late;
        memset(&cpu,0,sizeof cpu);
        alarm(20);
        game_interrupt(); game_players(); game_objects();
        int wrong = 0;
        for (int a=STACK; a<65536; a++) if (ram[a] != want[a] && !(a == 0xffd1 && !((ram[a] ^ want[a]) & 0x7f))) { if (wrong++ < 12) printf("pass %zu: %04x %02x/%02x\n",i,a,ram[a],want[a]); }
        if (log) {              /* for tools/engine.py: pads, late, 0, CRC of work RAM, CRC of cells and maps */
            static u8 cells[65536];
            u8 kept = ram[0xffd1], row[12] = {game_held[0],game_held[1],late};
            ram[0xffd1] &= 0x7f;
            for (int a=0; a<65536; a += 2) put16(cells+a,shown[a/2]);
            u32 crc[2] = {crc32(ram+STACK,65536-STACK),crc32(cells,65536)};
            ram[0xffd1] = kept;
            for (int k=0; k<8; k++) row[4+k] = crc[k/4] >> (24-8*(k&3));
            fwrite(row,12,1,log);
        }
        if (seen) {
            const u16 *w = seen + (i+1)*(VIDEO/2);
            for (int a=0; a<VIDEO/2; a++) if (shown[a] != w[a] && video++ < 12) printf("pass %zu: video %05x %04x/%04x\n",i,2*a,shown[a],w[a]);
            if (video) { printf("%zu passes, then the video memory differs in %u words\n",i-first,video); return 1; }
        }
        if (wrong || game_lost_count) { printf("%zu passes alone, then %d bytes differ, %u missing\n",i-first,wrong,game_lost_count); return 1; }
    }
    if (log) fclose(log);
    printf("%zu passes alone, all exact%s\n",i-first,seen ? ", video memory too" : "");
    return 0;
}
static void press(unsigned seed) {
    if (getenv("IDLE")) return;
    static unsigned left[2];
    for (int p=0; p<2; p++) if (!left[p]--) {                   /* Start A C B Right Left Down Up: mostly to one side, often a button */
        static const u8 ways[] = {8,8,8,8,8,4,4,4,0,2,1,9,10,6}, buttons[] = {0,0,0,16,16,32,64,48};
        game_held[p] = (random() % 5 && seed & 1 ? 8 : ways[random() % sizeof ways]) | buttons[random() % sizeof buttons];
        left[p] = 2 + random() % 60;
    }
    static unsigned n;                                      /* START=N: Start every N passes, so every second N is a pause */
    unsigned every = getenv("START") ? atoi(getenv("START")) : 0, p = every && n / every & 2 ? 1 : 0;      /* each pad ends its own pause */
    game_held[0] &= 0x7f; game_held[1] &= 0x7f;
    if (every && ++n % every == 0) game_held[p] |= 0x80;
}
/* ROAM=seed,passes with FREE: buttons are made up and nothing is compared. Finds routines that no recording reached. SAVE=file: the last memory. */
static int roam(const u8 *end, size_t first) {
    unsigned seed = 0, passes = 0;
    sscanf(getenv("ROAM"),"%u,%u",&seed,&passes);
    load(end+first*RECORD,ram);
    unsigned mode = get16(ram+0xdfde), i = 0, starts = 0;
    srandom(seed);
    FILE *log = getenv("LOG") ? fopen(getenv("LOG"),"wb") : NULL;    /* for tools/play.py: two pad bytes for each pass, then a CRC over every 64th memory */
    u32 crc = 0;
    for (; i < passes && !game_lost_count; i++) {
        press(seed);
        memset(&cpu,0,sizeof cpu);
        alarm(20);
        game_interrupt(); game_players(); game_objects();
        if (log) fwrite(game_held,2,1,log);
        if (game_left) { printf("left at pass %u, mode %04x\n",i,get16(ram+0xdfde)); load(end+first*RECORD,ram); game_left = 0; starts++; }
        if (!(i + 1 & 63)) { ram[0xffd1] &= 0x7f; crc = crc_more(crc,ram+STACK,65536-STACK); }
    }
    FILE *save = getenv("SAVE") ? fopen(getenv("SAVE"),"wb") : NULL;
    if (save) { fwrite(ram,65536,1,save); fclose(save); }
    if (log) { u8 c[4] = {crc>>24,crc>>16,crc>>8,crc}; fwrite(c,4,1,log); fclose(log); }
    for (int n=0; n<256; n++) if (asked[n]) printf("sound %02x\n",n);
    for (int c=0; c<256; c++) if (other[c]) printf("list command %d: %u\n",c,other[c]);
    printf("icons %02x %02x %02x\n",icons[0],icons[1],icons[2]);
    printf("roamed %u passes, %u starts, mode %04x to %04x, player at %d %d\n",i,starts,mode,get16(ram+0xdfde),get16(ram+get16(ram+0xe034)+8),get16(ram+get16(ram+0xe034)+12));
    return game_lost_count != 0;
}
/* BOOT=mode,zone,act: the game's own main loop from empty memory, so the stage loads and shows its title card before it starts.
   Compared are the passes of stages and of the title card's second part. The recording begins with one of them (tools/starts.py). How far the
   first part of a title card gets depends on the speed of the original's loading, so the original's memory is taken over once at the first pass
   and again at each title card. Every other pass must be equal.
   With ROAM=seed,frames nothing is compared: made-up buttons play on through all stages that follow. LOG as with FREE, for each frame. */
static const u8 *recording; static size_t recorded, at; static unsigned frames, compared, equal, copied, roam_seed, roam_frames; static jmp_buf boot_end;
/* WON=1: the special stage was won, by itself with every second seed. */
void game_special(const struct special *s) {
    printf("special stage: course %d, character %d, %d rings, pad %d\n",s->course,s->who,s->rings,s->pad);
    game_back(getenv("WON") ? atoi(getenv("WON")) : roam_seed & 1);
    F_883262();
}
void game_bonus(int on) { phase = on ? 4 : 8; }
static void bonus(void); static void compare(u32 handler, u32 was);
/* The SEGA screen clears the frame flag after the interrupt, so its records are made there. */
void game_planes(void) {
    static u32 was;
    u32 handler = R32(0xffc032);
    bonus();
    if (handler == 0x8836d2 && recorded && !roam_frames) compare(handler,was);
    was = handler;
}
void game_enter(void) {
    if (getenv("KEEP")) game_keep(atoi(getenv("KEEP")));
    unsigned mode = get16(ram+0xdfde) & 0x78;
    phase = mode == 0x18 || mode == 0x20 || mode == 0x38 || mode == 0x50 || mode == 0x58 ? 1 : 16;      /* 16: what is not a stage */
}
/* BONUS=recording/ram.bin with ROAM and GOAL: the bonus stage against the original's, from its first pass (after 32 that fade the act) to its end.
   The record is made after the interrupt here. The first pass is copied, and so are the pads. */
static void bonus(void) {
    static u8 *all; static size_t n, i; static unsigned same, all_passes, waits;
    if (!getenv("BONUS") || R32(0xffc032) != 0x8be27a) { if (all_passes) printf("bonus stage: %u of %u passes equal\n",same,all_passes), all_passes = 0, i = n; return; }
    if (!all) { all = file(getenv("BONUS"),&n); n /= RECORD; while (i < n && (load(all + i * RECORD,want), get16(want+0xc034) != 0xe27a)) i++; }
    i += waits == 32;                                       /* one without a wait, at 8BCDD0 */
    if (i >= n) return;
    load(all + i++ * RECORD,want); want[0xffd1] = ram[0xffd1]; memcpy(want+0xdfde,ram+0xdfde,4);       /* the recording's stage runs as another mode */
    if (i < n) { u8 *next = all + i * RECORD; game_held[0] = next[4+(0xc13c^1)]; game_held[1] = next[4+(0xc14c^1)]; }
    if (waits++ < 32) return;
    if (waits == 33) { memcpy(ram+STACK,want+STACK,65536-STACK); return; }
    unsigned wrong = 0, first = 0;
    for (int a=STACK; a<65536; a++) if (ram[a] != want[a] && a != 0xe005 && a != 0xe007 && !wrong++) first = a;      /* not the counts of fields and pictures: the original is late at times */
    if (!wrong) same++; else if (all_passes - same < 12) printf("bonus pass %u: %u bytes differ from %04x\n",waits,wrong,first);
    all_passes++;
}
static u32 handler_at(size_t i) { load(recording + i * RECORD,want); return get16(want+0xc032) << 16 | get16(want+0xc034); }
static void compare(u32 handler, u32 was) {
    if (!compared && handler != handler_at(0)) return;
    int logo = handler == 0x8836d2 && !get16(ram+0xdfde);   /* the SEGA screen */
    if (handler != CARD && handler != PLAY && !logo) return;
    int copy = !compared || (handler != PLAY && was != handler);
    if (copy) while (at < recorded && handler_at(at) != handler) at++;
    if (at == recorded) longjmp(boot_end,1);
    load(recording + at * RECORD,want);
    u8 flag = ram[0xffd1]; want[0xffd1] = flag;             /* being written while the record is made */
    unsigned wrong = 0, first = 0;
    for (int a=STACK; a<65536; a++) if (ram[a] != want[a] && !(logo && (a >= 0xe004 && a < 0xe008 || a == 0xfce7)) && !wrong++) first = a;     /* the original is late with the large logo: not the counts of fields and pictures, and whether one waits */
    if (copy) { printf("copied at pass %zu, zone %u act %u: %u bytes\n",at,get16(want+0xdff2),get16(want+0xdff4),wrong); memcpy(ram+STACK,want+STACK,65536-STACK); copied++; wrong = 0; }
    if (!wrong) equal++; else if (compared - equal < 5) printf("frame %u, pass %zu: %u bytes differ from %04x\n",frames,at,wrong,first);
    compared++;
    unsigned shown = get16(want+0xe006);                    /* 32X pictures that were ready in time, from the recording */
    if (++at < recorded) { load(recording + at * RECORD,want); game_held[0] = want[0xc13c]; game_held[1] = want[0xc14c]; game_late = handler == PLAY && get16(want+0xe006) == shown; }
}
static u32 before;
void game_frame(void) {
    u32 handler = R32(0xffc032), was = before;
    if (handler == CARD || handler == PLAY) phase = 2;
    alarm(20);
    if (roam_frames) {
        static unsigned stage = ~0u; static u32 crc; static FILE *log;
        unsigned now = get16(ram+0xdfde) << 16 | get16(ram+0xdff2) << 8 | get16(ram+0xdff4);
        if (now != stage) printf("frame %u: mode %02x zone %u act %u\n",frames,now>>16,now>>8&255,now&255);
        stage = now;
        if (getenv("HANDLERS") && handler != was) printf("frame %u: handler %x\n",frames,handler);
        before = handler;
        if (!log && getenv("LOG")) log = fopen(getenv("LOG"),"wb");
        if (frames && !(frames & 63)) crc = crc_more(crc,ram+STACK,65536-STACK);
        if (frames == roam_frames || game_lost_count) { if (log) { u8 c[4] = {crc>>24,crc>>16,crc>>8,crc}; fwrite(c,4,1,log); fclose(log); } longjmp(boot_end,1); }
        press(roam_seed);
        { unsigned x = 0, y = 0; if (getenv("GOAL")) sscanf(getenv("GOAL"),"%u,%u",&x,&y); game_goal(frames,x,y); }
        if (log) fwrite(game_held,2,1,log);
        frames++; return;
    }
    if (++frames > 24000) longjmp(boot_end,1);
    before = handler;
    if (handler != 0x8836d2) compare(handler,was);
}
static int boot(const u8 *records, size_t n) {
    unsigned mode, zone, act;
    if (sscanf(getenv("BOOT"),"%x,%u,%u",&mode,&zone,&act) != 3) return 2;
    game_new(mode,zone,act); if (getenv("PAIR")) { unsigned a,b; sscanf(getenv("PAIR"),"%x,%x",&a,&b); put16(ram+0xe038,a); put16(ram+0xe03a,b); }
    if (getenv("DEMO")) ram[0xffd0] = atoi(getenv("DEMO")) - 1;       /* which of the five comes next, 0 to 4 */
    recording = records; recorded = n;
    if (getenv("ROAM") && sscanf(getenv("ROAM"),"%u,%u",&roam_seed,&roam_frames) == 2) srandom(roam_seed);
    if (!setjmp(boot_end)) game_run();
    FILE *save = getenv("SAVE") ? fopen(getenv("SAVE"),"wb") : NULL;
    if (save) { fwrite(ram,65536,1,save); fclose(save); }
    if (pauses) printf("%u pauses, %u ended\n",pauses,resumes);
    printf("%u frames, %u of %u passes equal, %zu recorded, %u copied, %u missing\n",frames,equal,compared,recorded,copied,game_lost_count);
    return at != recorded || equal != compared || game_lost_count;
}

int main(int argc, char **argv) {
    size_t n, m, k;
    if (argc < 4) return 2; setvbuf(stdout,0,_IOLBF,0);
    signal(SIGALRM,late); alarm(20);                          /* a wait for an interrupt would never end */
    image = file(argv[1],&n); game_rom = image;
    u8 *mid = file(argv[2],&m), *end = file(argv[3],&k);
    if (get16(image+2) != STACK) return 2;
    if (getenv("VIDEO")) { size_t v; seen = (u16 *)file(getenv("VIDEO"),&v); if (v/VIDEO < k/RECORD) return 2; }       /* with FREE */
    if (getenv("BOOT")) return boot(end,k/RECORD);
    if (getenv("FREE") && getenv("ROAM")) return roam(end,atoi(getenv("FREE")));
    if (getenv("FREE")) return run_free(end,k/RECORD,atoi(getenv("FREE")));
    unsigned passes = 0, exact = 0, other = 0, mode = 0, show = argc > 4 ? atoi(argv[4]) : 0, shown = 0;
    static unsigned bad[65536], runs[256], kinds[256][64], same;
    clock_t spent = 0;
    int before_objects = getenv("PLAYERS") != 0;      /* the first half of the pass instead, from ram.bin to mid.bin, with the interrupt between them */
    for (size_t i=0; i+RECORD <= m; i += RECORD) {
        size_t next = load(mid+i,start) + 1, wrong = 0;
        if ((next+1)*RECORD > k) break;
        if (before_objects) {
            memcpy(want,start,65536);
            load(end+(next-1)*RECORD,start);
            start[0xffd1] &= 0x7f;                              /* saved as the main loop clears it, before the write */
            game_held[0] = want[0xc13c]; game_held[1] = want[0xc14c];
        } else load(end+next*RECORD,want);
        /* The routines below are the stage's main loop. Once the game changes its mode, another loop runs. */
        if (!i) mode = get16(start+0xdfde);
        if (get16(start+0xdfde) != mode || get16(want+0xdfde) != mode) { other++; continue; }
        game_late = before_objects && get16(start+0xe006) == get16(want+0xe006); busy_passes += game_late;
        memcpy(ram,start,65536); game_left = 0;
        memset(&cpu,0,sizeof cpu);
        unsigned before = game_lost_count; clock_t t = clock();
        if (before_objects) { game_interrupt(); game_players(); } else game_objects();
        spent += clock() - t;
        if (argc > 7 && i/RECORD >= (size_t)atoi(argv[5]) && (i/RECORD - atoi(argv[5])) % atoi(argv[6]) == 0 && (i/RECORD - atoi(argv[5])) / atoi(argv[6]) < (size_t)atoi(argv[7])) printf("crc %08x\n",crc32(ram,65536));

        for (int a=0; a<65536; a++) if (ram[a] != want[a] && !(a < STACK && a >= STACK - 512)) bad[a]++, wrong++;
        /* Differences by object kind and field, for the objects alive before the pass. */
        same += !memcmp(start+0xad00,want+0xad00,0x400);
        for (int list=0xe02c; list<=0xe02e; list += 2) for (u32 o=get16(start+list), c=0; o && c<200; o=get16(start+o), c++) {
            int kind = list == 0xe02c ? get16(start+o+6) >> 2 & 255 : 220 + (start[o+6] >> 2);
            runs[kind]++;
            for (int f=0; f<64; f++) kinds[kind][f] += ram[(o+f)&0xffff] != want[(o+f)&0xffff];
        }
        passes++; exact += !wrong && game_lost_count == before;
        if (wrong && shown < show) { shown++; printf("pass %zu:",next-1); for (int a=0, c=0; a<65536 && c<24; a++) if (ram[a] != want[a] && a >= STACK) printf(" %04x %02x>%02x/%02x",a,start[a],ram[a],want[a]), c++; puts(""); }
    }
    printf("%u passes, %u exact in all memory, %u missing (last %x), %.1f us per pass on the host\n",passes,exact,game_lost_count,game_lost,1e6*spent/CLOCKS_PER_SEC/(passes?passes:1));
    for (int a=0, c=0; a<65536 && c<4000; a++) if (bad[a]) { int b = a; while (b<65535 && bad[b+1]) b++; printf("  %04x-%04x %u\n",a,b,bad[a]); a = b; c++; }
    printf("%u passes in another game mode left out\n",other);
    printf("%d passes with the SH-2 busy\n",busy_passes);
    printf("%u passes left the players' memory as it was\n",same);
    for (int k=0; k<256; k++) if (runs[k]) {
        printf("%s %3x: %6u updates",k < 220 ? "kind" : "list 2 kind",k < 220 ? k*4 : (k-220)*4,runs[k]);
        for (int f=0; f<64; f++) if (kinds[k][f]) printf(" +%02x:%u",f,kinds[k][f]);
        puts("");
    }
    return exact != passes;
}
