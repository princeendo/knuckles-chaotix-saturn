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
enum { RECORD = 65540 };
struct cpu cpu; M68C_MEMORY
static u8 ram[65536], want[65536], start[65536], *image;
u8 *work_ram = ram; const u8 *game_rom;
static u32 lost, tell[64]; static int told; static unsigned lost_count;
/* 32X colours read back what was written, because the game checks. The pads are three-button pads that hold the recorded
   buttons. The SH-2 is busy where the recording shows that the interrupt at 8831AE skipped its work (no count at FFE006).
   Everything else reads 0: buses granted. */
static int busy, busy_passes;
static u8 colours[512], held[2], select_line[2];
u32 io_read(u32 a, int size)
{
    if (a - 0xa15200 < 512) return size == 1 ? colours[a & 511] : get16(colours + (a & 511));
    if (size == 1 && (a == 0xa10003 || a == 0xa10005)) {
        int p = a == 0xa10005, b = ~held[p];                      /* held: Start A C B Right Left Down Up */
        return select_line[p] ? 0x40 | (b & 0x3f) : (b >> 2 & 0x30) | (b & 3);
    }
    return a == 0xa15120 ? busy : 0;
}
/* Cells and maps, colours, scroll values, as in capture-trace's video.bin */
enum { VIDEO = 65536 + 256 };
static u16 shown[VIDEO/2], *seen;
void video_put(int kind, u32 at, u32 v) { shown[(kind == VIDEO_TILES ? 0 : kind == VIDEO_COLOURS ? 65536 : 65536+128)/2 + at/2] = v; }
void io_write(u32 a, u32 v, int size)
{
    if (a - 0xc00000 < 8) video_port(a,v,size);
    if (a - 0xa15200 < 512) { if (size == 1) colours[a & 511] = v; else put16(colours + (a & 511),v); }
    if (size == 1 && (a == 0xa10003 || a == 0xa10005)) select_line[a == 0xa10005] = v >> 6 & 1;
}
void missing(u32 a) { lost = a; lost_count++; for (int i=0; i<told; i++) if (tell[i] == a) return; if (told < 64) tell[told++] = a, printf("missing %x\n",a); }
static u32 crc32(const u8 *p, u32 n) { u32 c = ~0u; while (n--) { c ^= *p++; for (int i=0; i<8; i++) c = c>>1 ^ (c&1 ? 0xedb88320u : 0); } return ~c; }
static u32 load(const u8 *r, u8 *to) { for (int i=0; i<65536; i++) to[i] = r[4+(i^1)]; return r[0] | r[1]<<8 | r[2]<<16 | (u32)r[3]<<24; }
static u8 *file(const char *p, size_t *n) {
    FILE *f = fopen(p,"rb"); u8 *b;
    if (!f || fseek(f,0,SEEK_END)) { perror(p); exit(2); }
    *n = ftell(f); rewind(f); b = malloc(*n + 1);
    if (!b || fread(b,1,*n,f) != *n) exit(2);
    fclose(f); return b;
}
static void late(int sig) { (void)sig; printf("endless loop near return address %x, a7 %x\n",(unsigned)(ram[cpu.a[7]&0xffff]<<24|ram[(cpu.a[7]+1)&0xffff]<<16|ram[(cpu.a[7]+2)&0xffff]<<8|ram[(cpu.a[7]+3)&0xffff]),cpu.a[7]); for (u32 a=cpu.a[7]; a<0xff0200; a+=2) printf("%02x%02x ",ram[a&0xffff],ram[(a+1)&0xffff]); puts(""); exit(3); }
static u32 top;
static void run(const u32 *c) {
    for (; *c; c++) {
        if (*c == 0x884dac && (ram[0xc13d] | ram[0xc14d]) & 0x80) continue;        /* Start pressed: the pause waits for interrupts */
        cpu.a[7] = top; dispatch(*c);
        busy = 0;                                                   /* idle again by the time the main loop needs it */
    }
}
static const u32 objects[] = {0x891d2a, 0x8aab82, 0x880e18, 0x8f4b5c, 0}, players[] = {0x884d58, 0x890438, 0x884dac, 0x8910ba, 0x889c10, 0x88804a, 0x8b167c, 0};
/* FREE=pass: memory is loaded once and the code then runs on alone. Only the held buttons, the busy bit and the frame of the
   interrupt come from the recording. Stops at the first difference. */
static int run_free(const u8 *end, size_t n, size_t first) {
    size_t i = first;
    load(end+i*RECORD,ram);
    unsigned mode = get16(ram+0xdfde), video = 0;
    if (seen) memcpy(shown,(u8 *)seen+i*VIDEO,VIDEO);
    for (; i+1 < n; i++) {
        load(end+(i+1)*RECORD,want);
        if (get16(want+0xdfde) != mode) break;
        ram[0xffd1] &= 0x7f;
        held[0] = want[0xc13c]; held[1] = want[0xc14c];
        busy = get16(ram+0xe006) == get16(want+0xe006);
        memset(&cpu,0,sizeof cpu);
        alarm(20);
        run(players); run(objects);
        int wrong = 0;
        for (int a=top & 0xffff; a<65536; a++) if (ram[a] != want[a] && !(a == 0xffd1 && !((ram[a] ^ want[a]) & 0x7f))) { if (wrong++ < 12) printf("pass %zu: %04x %02x/%02x\n",i,a,ram[a],want[a]); }
        if (seen) {
            const u16 *w = seen + (i+1)*(VIDEO/2);
            for (int a=0; a<VIDEO/2; a++) if (shown[a] != w[a] && video++ < 12) printf("pass %zu: video %05x %04x/%04x\n",i,2*a,shown[a],w[a]);
            if (video) { printf("%zu passes, then the video memory differs in %u words\n",i-first,video); return 1; }
        }
        if (wrong || lost_count) { printf("%zu passes alone, then %d bytes differ, %u missing\n",i-first,wrong,lost_count); return 1; }
    }
    printf("%zu passes alone, all exact%s\n",i-first,seen ? ", video memory too" : "");
    return 0;
}
int main(int argc, char **argv) {
    size_t n, m, k;
    if (argc < 4) return 2; setvbuf(stdout,0,_IOLBF,0);
    signal(SIGALRM,late); alarm(20);                          /* a wait for an interrupt would never end */
    image = file(argv[1],&n); game_rom = image;
    u8 *mid = file(argv[2],&m), *end = file(argv[3],&k);
    top = image[0]<<24 | image[1]<<16 | image[2]<<8 | image[3];
    if (getenv("VIDEO")) { size_t v; seen = (u16 *)file(getenv("VIDEO"),&v); if (v/VIDEO < k/RECORD) return 2; }       /* with FREE */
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
            held[0] = want[0xc13c]; held[1] = want[0xc14c];
        } else load(end+next*RECORD,want);
        /* The routines below are the stage's main loop. Once the game changes its mode, another loop runs. */
        if (!i) mode = get16(start+0xdfde);
        if (get16(start+0xdfde) != mode || get16(want+0xdfde) != mode) { other++; continue; }
        busy = before_objects && get16(start+0xe006) == get16(want+0xe006); busy_passes += busy;
        memcpy(ram,start,65536);
        memset(&cpu,0,sizeof cpu); cpu.a[7] = top;
        unsigned before = lost_count; clock_t t = clock();
        run(before_objects ? players : objects);
        spent += clock() - t;
        if (argc > 7 && i/RECORD >= (size_t)atoi(argv[5]) && (i/RECORD - atoi(argv[5])) % atoi(argv[6]) == 0 && (i/RECORD - atoi(argv[5])) / atoi(argv[6]) < (size_t)atoi(argv[7])) printf("crc %08x\n",crc32(ram,65536));

        for (int a=0; a<65536; a++) if (ram[a] != want[a] && !(a < (int)(top & 0xffff) && a >= (int)(top & 0xffff) - 512)) bad[a]++, wrong++;
        /* Differences by object kind and field, for the objects alive before the pass. */
        same += !memcmp(start+0xad00,want+0xad00,0x400);
        for (int list=0xe02c; list<=0xe02e; list += 2) for (u32 o=get16(start+list), c=0; o && c<200; o=get16(start+o), c++) {
            int kind = list == 0xe02c ? get16(start+o+6) >> 2 & 255 : 220 + (start[o+6] >> 2);
            runs[kind]++;
            for (int f=0; f<64; f++) kinds[kind][f] += ram[(o+f)&0xffff] != want[(o+f)&0xffff];
        }
        passes++; exact += !wrong && lost_count == before;
        if (wrong && shown < show) { shown++; printf("pass %zu:",next-1); for (int a=0, c=0; a<65536 && c<24; a++) if (ram[a] != want[a] && a >= (int)(top & 0xffff)) printf(" %04x %02x>%02x/%02x",a,start[a],ram[a],want[a]), c++; puts(""); }
    }
    printf("%u passes, %u exact in all memory, %u missing (last %x), %.1f us per pass on the host\n",passes,exact,lost_count,lost,1e6*spent/CLOCKS_PER_SEC/(passes?passes:1));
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
