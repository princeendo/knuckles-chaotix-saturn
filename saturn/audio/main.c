/* Synthetic audio check: a looped disc stream (left), a tick every 60 frames (right), pack loads while it plays,
   then a change to a second sound and back. tools/audio.py measures the recorded output. No game sound is used. */
#include <janus.h>
#include <scsp.h>
#include <codec/stream.h>
#include <fs/cd/cdfs.h>
#include "../common/pack.h"

/* The loop target is inside a 5,120-sample QOA frame and inside a sector, so every loop is a seek to an arbitrary sample. */
enum { SLOT = 256*1024, LOADS = 4, SEEK = 94560 };
struct result {
    uint32_t magic, pal, done, status, underruns, silent, read_again, ahead_min, update_us, load_us, start_frames, switch_frames, retries;
} volatile result __attribute__((aligned(16)));
static uint8_t slot[SLOT] __attribute__((aligned(16), section(".lwram.bss.slot")));
static uint8_t directory[PACK_SECTOR] __attribute__((aligned(16)));
static struct pack pack;
static fad_t start;
static scsp_sound_sample_t tick;
static volatile uint32_t frames;

static void vblank(void *unused) { (void)unused; frames++; }

/* On a console the last step shown is where it stopped. */
static void step(const char *text)
{
    dbgio_printf("\x1b[5;5HKC AUDIO CHECK  %s\x1b[8;5H%-34s", result.pal ? "PAL" : "NTSC", text);
    dbgio_flush();
    vdp2_sync();
    vdp2_sync_wait();
}

static int read_disc(void *context, uint32_t sector, uint32_t count, void *to)
{
    int status = cd_block_sectors_read(*(fad_t *)context + sector, to, count * PACK_SECTOR);
    cpu_cache_purge();
    return status;
}

static void update(void)
{
    cpu_perf_t perf;
    cpu_perf_clear(&perf);
    cpu_perf_start(&perf);
    codec_stream_update();
    cpu_perf_stop(&perf);
    uint32_t us = cpu_perf_us_get(&perf);
    if (us > result.update_us) result.update_us = us;
}

static void run(unsigned count)
{
    for (unsigned i = 0; i < count; i++) {
        if (i % 60 == 0) scsp_sound_play(0, &tick, &(scsp_sound_play_t){.level = 0, .pan = 0x0F});
        update();
        vdp2_sync();
        vdp2_sync_wait();
    }
}

static void collect(void)
{
    codec_stream_stats_t s;
    codec_stream_stats_get(&s);
    result.underruns += s.underruns;
    result.silent += s.silent_blocks;
    result.read_again += s.read_again;
    if (s.samples_ahead_min < result.ahead_min) result.ahead_min = s.samples_ahead_min;
}

/* Frames from the request until the sound is heard */
static uint32_t play(const codec_stream_file_t *file, uint32_t loop_start)
{
    uint32_t from = frames;
    if (codec_stream_play(file, &(codec_stream_play_t){.level = 0, .pan = 0x1F, .loop = true, .loop_start = loop_start}))
        return 0xffffffff;
    while (codec_stream_state_get() == CODEC_STREAM_STARTING) {
        update();
        vdp2_sync();
        vdp2_sync_wait();
    }
    return codec_stream_state_get() == CODEC_STREAM_PLAYING ? frames - from : 0xffffffff;
}

static int check(void)
{
    static codec_stream_file_t a, b;
    static int8_t wave[512];
    cdfs_path_entry_t file;
    for (unsigned i = 0; i < sizeof wave; i++) wave[i] = i & 4 ? 100 : -100;
    codec_stream_config_t config = CODEC_STREAM_CONFIG_DEFAULT;
    config.channels = 1;
    config.workers = CPU_JOB_SLAVE;     /* the original also leaves sound to the slave */
    step("1 STARTING SOUND AND DISC");
    scsp_sound_init();
    if (cd_block_init() || scsp_sound_sample_load(&tick, wave, sizeof wave, true) || codec_stream_init(&config)) return 1;
    step("2 FINDING FILES");
    if (codec_stream_file_open("A.QOA", &a) || codec_stream_file_open("B.QOA", &b)) return 2;
    if (cdfs_path_find("/AUDIO.PAK", &file)) return 3;
    start = file.starting_fad;
    if (pack_open(&pack, read_disc, &start, file.size, directory)) return 4;
    step("3 LOW TONE, TICKS ON THE RIGHT");
    result.start_frames = play(&a, SEEK);
    run(600);
    step("4 LOADING, THE TONE GOES ON");
    for (unsigned i = 0; i < LOADS; i++) {
        cpu_perf_t perf;
        cpu_perf_clear(&perf);
        cpu_perf_start(&perf);
        if (pack_load(&pack, "DATA", slot, sizeof slot, NULL)) return 5;
        cpu_perf_stop(&perf);
        if (cpu_perf_us_get(&perf) > result.load_us) result.load_us = cpu_perf_us_get(&perf);
        run(1);
    }
    step("5 STREAMING AGAIN");
    run(600);
    collect();
    step("6 HIGHER TONE");
    result.switch_frames = play(&b, 0);
    run(300);
    collect();
    step("7 FIRST TONE AGAIN");
    uint32_t back = play(&a, SEEK);
    if (back > result.switch_frames) result.switch_frames = back;
    run(300);
    collect();
    return codec_stream_state_get() == CODEC_STREAM_PLAYING ? 0 : 6;
}

void user_init(void)
{
    vdp_sync_vblank_out_set(vblank, NULL);
    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
    vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1fffe), RGB1555(1, 2, 4, 9));
    vdp2_tvmd_display_set();
}

void main(void)
{
    result.magic = 0x4B434155;
    result.pal = *(volatile uint16_t *)VDP2(TVSTAT) & 1;
    result.ahead_min = 0xffffffff;
    cpu_perf_init();
    dbgio_init();
    dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
    dbgio_dev_font_load();
    result.status = check();
    codec_stream_stats_t s;
    codec_stream_stats_get(&s);
    codec_stream_stop();
    result.retries = pack.retries;
    result.done = 1;
    step(result.status ? "FAILED AT THE CODE BELOW" : result.underruns | result.silent | result.read_again | result.retries ? "DONE, WITH FAULTS" : "DONE, ALL OK");
    dbgio_printf("\x1b[11;5HCODE %u\x1b[13;5HGAPS %u  SILENT %u\x1b[15;5HREAD AGAIN %u  RETRIES %u\x1b[17;5HWORST %u US  LOAD %u US"
        "\x1b[19;5HSTART %u  SWITCH %u FRAMES\x1b[21;5HCD %08X %04X %04X %u", (unsigned)result.status, (unsigned)result.underruns, (unsigned)result.silent,
        (unsigned)result.read_again, (unsigned)result.retries, (unsigned)result.update_us, (unsigned)result.load_us, (unsigned)result.start_frames,
        (unsigned)result.switch_frames, (unsigned)s.xfer_error, (unsigned)s.xfer_hirq, (unsigned)s.xfer_cr[0], (unsigned)s.xfer_waits);
    dbgio_flush();
    /* Mirror for emulators that dump video memory only */
    for (unsigned i = 0; i < sizeof result / 2; i++)
        ((volatile uint16_t *)VDP2_VRAM_ADDR(3, 0x1F000))[i] = ((volatile uint16_t *)&result)[i];
    for (;;) {
        vdp2_sync();
        vdp2_sync_wait();
    }
}
