#include <dlfcn.h>
#include <libretro.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static unsigned frame, keys[2], samples, video_crc, audio_crc;
static bool env(unsigned cmd, void *p) {
    if (cmd == RETRO_ENVIRONMENT_SET_PIXEL_FORMAT)
        return *(enum retro_pixel_format *)p == RETRO_PIXEL_FORMAT_RGB565;
    return false;
}
/* SOUND=first,end saves the output (sound.pcm, 16-bit stereo) and all FM and PSG writes of the Z80 up to the end (sound.csv).
   PARTS=mask keeps only FM (1), PSG (2) and 32X drums (200000) in the output. The core must be the traced one. */
static FILE *pcm, *chip;
static unsigned sound_from, sound_to;
static const char *song;
static void poll(void) {}
static int16_t button(unsigned port, unsigned device, unsigned index, unsigned id) {
    return port < 2 && id < 16 && (keys[port] & (1u << id));
}
static size_t audio(const int16_t *p, size_t n) {
    samples += n;
    if (pcm && frame >= sound_from && frame < sound_to && fwrite(p,4,n,pcm) != n) exit(8);
    audio_crc = crc32(audio_crc, (const Bytef *)p, 4*n);
    return n;
}
static unsigned scene;  /* SCENE=frame saves its picture (scene.rgb) and the state that made it (scene.state) */
static void video(const void *p, unsigned w, unsigned h, size_t stride) {
    if (!p) return;
    FILE *out = NULL;
    if ((frame % 120 == 119 && !song) || (scene && frame == scene)) {
        char name[64];
        snprintf(name, sizeof name, scene && frame == scene ? "scene.rgb" : "%04u.rgb", frame);
        out = fopen(name, "wb");
        if (!out) exit(2);
        fprintf(out, "%u %u\n", w, h);
    }
    video_crc = 0;
    for (unsigned y=0; y<h; y++) {
        const Bytef *row = (const Bytef *)p + y*stride;
        video_crc = crc32(video_crc, row, w*2);
        if (out) fwrite(row, 2, w, out);
    }
    if (out) fclose(out);
}
/* Write ownership: one row per CPU, PC, 256-byte page and size. Needs the traced core. */
struct owner { unsigned used, cpu, pc, page, size, low, high, count, first, last; };
static struct owner owners[1<<18];
static FILE *events, *ram, *mid, *vdp, *cells;
static unsigned char *pico;
static unsigned from = 1, to, dumped;
/* VIDEO=1 with DUMP also saves cells and maps, 64 colours and 64 scroll values with every ram.bin record, to video.bin. */
static void dump_video(void) {
    if (fwrite(pico+0x10000,65536,1,cells) != 1 || fwrite(pico+0x22010,128,1,cells) != 1 || fwrite(pico+0x22100,128,1,cells) != 1) exit(8);
}
static void dump(FILE *f, unsigned tag) {
    if (fwrite(&tag,4,1,f) != 1 || fwrite(retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM),65536,1,f) != 1) exit(8);
}
/* draw.csv has one row per 32X picture. COUNT=pc also counts one writing SH-2 instruction, such as one run once per polygon. */
static FILE *draw;
static unsigned count_pc, counted, spans, filled, cleared, direct, fill, page = 2;
/* POLYGONS=1 writes the special stage's polygons to polygons.csv, clipped, in drawing order: frame, colour, then x and y of each corner.
   SDRAM 6004654 stores the first corner and 600465E the others and the first again, the first fill after that has the colour. */
static FILE *polygons;
static unsigned corner[64], corners;
static void polygon(unsigned pc, unsigned reg, unsigned d) {
    if (pc == 0x6004654) corners = 0;
    if ((pc == 0x6004654 || pc == 0x600465e) && corners < 64) corner[corners++] = d;
    if (reg != 0x4108 || !corners) return;
    fprintf(polygons,"%u,%u",frame,d & 255);
    for (unsigned i=0; i+1<corners; i++) fprintf(polygons,",%d,%d",(short)(corner[i]>>16),(short)corner[i]);
    fprintf(polygons,"\n");
    corners = 0;
}
static void drawn(int cpu, unsigned pc, unsigned a, unsigned d, int size) {
    unsigned reg = a & 0x1fffffff;
    if (cpu == 0 ? a == 0xa1518a || a == 0xa1518b : reg == 0x410a || reg == 0x410b) {
        if ((a & 1) == (size == 2) || (d & 1) == page) return;
        page = d & 1;
        if (polygons) fprintf(polygons,"%u,shown\n",frame);
        fprintf(draw,"%u,%u,%u,%u,%u,%u\n",frame,counted,spans,filled,cleared,direct);
        counted = spans = filled = cleared = direct = 0;
    }
    if (cpu != 1) return;
    if (count_pc && pc == count_pc) counted++;
    if (polygons) polygon(pc,reg,d);
    if (reg == 0x4104) fill = 2*((d & 255)+1);
    else if (reg == 0x4108) { if (d & 0xffff) spans++, filled += fill; else cleared += fill; }
    else if (reg >= 0x4000000 && reg < 0x4040000) direct += size;
}
static void trace(int kind, int cpu, unsigned pc, unsigned a, unsigned d, int size) {
    if (kind == 'w') drawn(cpu,pc,a,d,size);
    /* A song capture also logs the Z80's drum mailbox, and nothing else, to stay small. */
    if (chip && kind == 'w' && cpu == 4 && ((a & 0xe000) == 0x4000 || a == 0x7f11 || (song && a >= 0x1bf7 && a <= 0x1bff)) && frame < sound_to)
        fprintf(chip,"%u,%x,%x\n",frame,(a & 0xe000) == 0x4000 ? a & 0x4003 : a,d);
    if (song) return;
    if (kind == 'w' || kind == 'r') {
        unsigned tag = kind << 8 | cpu, high = a>>8;
        unsigned h = (pc*2654435761u ^ high*40503u ^ tag*97u ^ size) & 0x3ffff;
        unsigned tries = 0;
        while (owners[h].used && (owners[h].cpu != tag || owners[h].pc != pc || owners[h].page != high || owners[h].size != size)) {
            if (++tries > 0x3ffff) exit(7);
            h = (h+1) & 0x3ffff;
        }
        struct owner *o = owners+h;
        if (!o->used) *o = (struct owner){1,tag,pc,high,size,a,a,0,frame,frame};
        if (a < o->low) o->low = a;
        if (a > o->high) o->high = a;
        o->count++;
        o->last = frame;
        /* The main loop clears FFFFD1 bit 7 when its pass is complete, then waits for VBlank.
           The bonus stage's interrupt sets it to 1. Sampling here avoids the half-updated objects visible at the end of retro_run. */
        if (ram && kind == 'w' && cpu == 0 && a == 0xffffd1 && !(d & 0x80) && d != 1 && frame >= from && frame < to)
        { dump(ram, frame); dumped++; if (cells) dump_video(); }
        /* 0x891D2A clears FFFEC3 after the players moved and before stage objects can push them.
           The tag is the index of the ram.bin record that started this pass. */
        if (mid && dumped && kind == 'w' && cpu == 0 && a == 0xfffec3 && frame >= from && frame < to)
            dump(mid, dumped-1);
        /* Individually log 32X control, bank and COMM writes, and the 68000's song and effect requests. PWM and VDP stay aggregated. */
        unsigned reg = a & 0x1fffffff;
        bool control = cpu == 0 || cpu == 3 ? (a >= 0xa15100 && a < 0xa15130) || (a >= 0xa130ec && a < 0xa13100) || (cpu == 0 && a >= 0xa01c0a && a <= 0xa01c0c)
            : cpu < 3 && reg >= 0x4000 && reg < 0x4030;
        if (kind == 'r' || !control) return;
    }
    fprintf(events,"%u,%c,%d,%x,%x,%x,%d\n",frame,kind,cpu,pc,a,d,size);
}
static void owners_write(void) {
    FILE *out = fopen("owners.csv","w");
    if (!out) exit(2);
    fprintf(out,"kind,cpu,pc,low,high,size,count,first,last\n");
    for (unsigned i=0; i<1u<<18; i++) if (owners[i].used) {
        struct owner *o = owners+i;
        fprintf(out,"%c,%u,%x,%x,%x,%u,%u,%u,%u\n",o->cpu>>8,o->cpu&255,o->pc,o->low,o->high,o->size,o->count,o->first,o->last);
    }
    if (fclose(out) || fclose(events)) exit(2);
}
/* POKE="frame:address=value first-last:address=value ..." writes 68000 work RAM bytes before a frame. Synthetic states only. */
static void poke(void) {
    unsigned at, to, a, d;
    int n;
    for (const char *p = getenv("POKE"); p && ((sscanf(p," %u-%u:%x=%x%n",&at,&to,&a,&d,&n) == 4)
            || (sscanf(p," %u:%x=%x%n",&at,&a,&d,&n) == 3 && (to = at, 1))); p += n)
        if (at <= frame && frame <= to) ((unsigned char *)retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM))[(a&0xffff)^1] = d;
}
/* SONG="frame number [frame number ...]" asks the sound driver for songs or effects before those frames, as the game's routine at 0x8F6E76 does. */
static int request(void) {
    unsigned at, n;
    int used;
    const char *p = song;
    if (!p) return 1;
    unsigned char *memory = dlsym(RTLD_DEFAULT,"PicoMem");
    if (!memory) return 0;
    unsigned char *z80 = memory + 0x20000;      /* struct PicoMem: 64 KiB RAM, 64 KiB VRAM, then Z80 RAM */
    for (; sscanf(p,"%u %x%n",&at,&n,&used) == 2; p += used) {
        if (at == frame && n < 0x2a) z80[0x3f] = 0x80, z80[0x1c0a] = z80[0x1c0b] = z80[0x1c0c] = n;
        else if (at == frame) z80[0x1c0a] = n;     /* an effect takes one free place */
    }
    return p != song;
}
/* "frame p1 [p2]" with hexadecimal masks */
static int event(FILE *route, unsigned *at, unsigned *mask) {
    char line[64];
    mask[1] = 0;
    return fgets(line,sizeof line,route) ? sscanf(line,"%u %x %x",at,mask,mask+1) : EOF;
}
int main(int argc, char **argv) {
    if (argc != 4) return 2;
    retro_set_environment(env);
    retro_set_input_poll(poll);
    retro_set_input_state(button);
    retro_set_video_refresh(video);
    retro_set_audio_sample_batch(audio);
    retro_init();
    struct retro_game_info game = {.path=argv[1]};
    if (!retro_load_game(&game)) return 3;
    size_t size = retro_serialize_size();
    unsigned char *buf = calloc(1,size);
    FILE *log = fopen("trace.csv","w"), *route = fopen(argv[2],"r");
    if (!log || !route || !buf) return 4;
    unsigned at, mask[2];
    int pending = event(route,&at,mask);
    if (getenv("SCENE")) scene = strtoul(getenv("SCENE"),NULL,10);
    unsigned *parts = NULL, part_mask = 0;     /* PicoIn.opt, its first member */
    if (getenv("PARTS")) {
        part_mask = strtoul(getenv("PARTS"),NULL,16) & 0x200003;
        if (!(parts = dlsym(RTLD_DEFAULT,"PicoIn"))) return 4;
    }
    song = getenv("SONG");
    if (getenv("SOUND")) {
        if (sscanf(getenv("SOUND"),"%u,%u",&sound_from,&sound_to) != 2) return 2;
        pcm = fopen("sound.pcm","wb");
        chip = fopen("sound.csv","w");
        if (!pcm || !chip) return 4;
    }
    if (getenv("DUMP")) {
        if (sscanf(getenv("DUMP"),"%u,%u",&from,&to) != 2) return 2;
        ram = fopen("ram.bin","wb");
        mid = getenv("MID") ? fopen("mid.bin","wb") : NULL;
        cells = getenv("VIDEO") ? fopen("video.bin","wb") : NULL;
        pico = dlsym(RTLD_DEFAULT,"PicoMem");
        if (!ram || !pico || (getenv("MID") && !mid) || (getenv("VIDEO") && !cells)) return 4;
    }
    void (**hook)(int, int, unsigned, unsigned, unsigned, int) = dlsym(RTLD_DEFAULT,"trace_hook");
    if (hook) {
        events = fopen("events.csv","w");
        if (!events) return 4;
        fprintf(events,"frame,kind,cpu,pc,address,value,size\n");
        draw = fopen("draw.csv","w");
        if (!draw) return 4;
        fprintf(draw,"frame,counted,spans,filled,cleared,direct\n");
        if (getenv("POLYGONS")) polygons = fopen("polygons.csv","w");
        if (getenv("COUNT")) count_pc = strtoul(getenv("COUNT"),NULL,16);
        *hook = trace;
        /* Bits 0 to 4 hide plane A, plane B, low sprites, high sprites and the 32X. */
        if (getenv("HIDE")) *(int *)dlsym(RTLD_DEFAULT,"trace_kill") = strtol(getenv("HIDE"),NULL,16);
        vdp = fopen("vdp.csv","w");
        if (!vdp) return 4;
        fprintf(vdp,"frame,genesis,mars,flagged,palette\n");
    }
    fprintf(log,"frame,keys,video,samples,audio,m68k,ram,vram,z80,master,slave,sys,sdram,dram\n");
    for (frame=0; frame<atoi(argv[3]); frame++) {
        if (pending >= 2 && frame == at) {
            memcpy(keys,mask,sizeof keys);
            pending = event(route,&at,mask);
        }
        audio_crc = samples = 0;
        poke();
        if (!request()) return 4;
        if (parts) *parts = (*parts & ~0x200003u) | part_mask;
        retro_run();
        fprintf(log,"%u,%x",frame,keys[0]);
        if (keys[1]) fprintf(log,":%x",keys[1]);
        fprintf(log,",%08x,%u,%08x",video_crc,samples,audio_crc);
        if (frame%30 == 29) {
            unsigned hash[256] = {0};
            memset(buf,0,size);
            if (!retro_serialize(buf,size) || memcmp(buf,"PicoSEXT",8)) return 5;
            for (size_t i=12; i+5<=size && buf[i]; ) {
                unsigned len;
                memcpy(&len,buf+i+1,4);
                if (len>size-i-5) return 6;
                hash[buf[i]]=crc32(0,buf+i+5,len);
                unsigned char *data = buf+i+5;
                if (vdp && buf[i] == 8) {
                    fprintf(vdp,"%u,",frame);
                    for (int r=0; r<24; r++) fprintf(vdp,"%02x",data[r]);
                }
                if (vdp && buf[i] == 32) {
                    fputc(',',vdp);
                    for (int r=0; r<8; r++) fprintf(vdp,"%02x%02x",data[0x41+2*r],data[0x40+2*r]);
                }
                if (vdp && buf[i] == 38) {
                    /* 32X palette entries with bit 15, then all nonzero entries. Mode bit 7 set means bit 15 is behind. */
                    int flagged = 0, used = 0;
                    for (int c=0; c<256; c++) flagged += data[2*c+1]>>7, used += (data[2*c+1]&0x7f) || data[2*c];
                    fprintf(vdp,",%d,%d\n",flagged,used);
                }
                i+=5+len;
            }
            int ids[]={1,2,3,9,26,29,32,36,37};
            for (int i=0;i<9;i++) fprintf(log,",%08x",hash[ids[i]]);
        }
        fputc('\n',log);
        if (scene && frame+1 == scene) {
            memset(buf,0,size);
            FILE *out = fopen("scene.state","wb");
            if (!out || !retro_serialize(buf,size) || fwrite(buf,1,size,out) != size || fclose(out)) return 9;
        }
    }
    if (hook) owners_write();
    if ((ram && fclose(ram)) || (mid && fclose(mid)) || (cells && fclose(cells)) || (vdp && fclose(vdp)) || (draw && fclose(draw)) || (pcm && fclose(pcm)) || (chip && fclose(chip))) return 8;
    retro_unload_game();
    retro_deinit();
    return pending != EOF || fclose(log);
}
