#include <libretro.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static unsigned frame, keys, samples, video_crc, audio_crc;
static bool env(unsigned cmd, void *p) {
    if (cmd == RETRO_ENVIRONMENT_SET_PIXEL_FORMAT)
        return *(enum retro_pixel_format *)p == RETRO_PIXEL_FORMAT_RGB565;
    return false;
}
static void poll(void) {}
static int16_t button(unsigned port, unsigned device, unsigned index, unsigned id) {
    return !port && id < 16 && (keys & (1u << id));
}
static size_t audio(const int16_t *p, size_t n) {
    samples += n;
    audio_crc = crc32(audio_crc, (const Bytef *)p, 4*n);
    return n;
}
static void video(const void *p, unsigned w, unsigned h, size_t stride) {
    if (!p) return;
    FILE *out = NULL;
    if (frame % 120 == 119) {
        char name[64];
        snprintf(name, sizeof name, "%04u.rgb", frame);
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
    unsigned at, mask;
    int pending = fscanf(route,"%u %x",&at,&mask);
    fprintf(log,"frame,keys,video,samples,audio,m68k,ram,vram,z80,master,slave,sys,sdram,dram\n");
    for (frame=0; frame<atoi(argv[3]); frame++) {
        if (pending == 2 && frame == at) {
            keys = mask;
            pending = fscanf(route,"%u %x",&at,&mask);
        }
        audio_crc = samples = 0;
        retro_run();
        fprintf(log,"%u,%x,%08x,%u,%08x",frame,keys,video_crc,samples,audio_crc);
        if (frame%30 == 29) {
            unsigned hash[256] = {0};
            memset(buf,0,size);
            if (!retro_serialize(buf,size) || memcmp(buf,"PicoSEXT",8)) return 5;
            for (size_t i=12; i+5<=size && buf[i]; ) {
                unsigned len;
                memcpy(&len,buf+i+1,4);
                if (len>size-i-5) return 6;
                hash[buf[i]]=crc32(0,buf+i+5,len);
                i+=5+len;
            }
            int ids[]={1,2,3,9,26,29,32,36,37};
            for (int i=0;i<9;i++) fprintf(log,",%08x",hash[ids[i]]);
        }
        fputc('\n',log);
    }
    retro_unload_game();
    retro_deinit();
    return pending != EOF || fclose(log);
}
