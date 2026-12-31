#include "music.h"
#include <janus.h>
#include <scsp.h>

/* Command bytes, as in tools/song.py. Lower bytes are slot * 12 + word, then a value. */
enum { WRITES = MUSIC_SLOTS * 12, CALL = 0xFA, LOOP, END, WAIT, STEP, KEYS };
#define REGISTER(slot, word) (*(volatile uint16_t *)SCSP((slot) * 32 + (word) * 2))

static void keys(void)
{
    cpu_perf_t gap;
    scsp_slot_kyonex_execute();
    /* Two samples, so every slot sees key off before the next key on */
    cpu_perf_clear(&gap);
    cpu_perf_start(&gap);
    do cpu_perf_stop(&gap); while (cpu_perf_us_get(&gap) < 46);
}

void music_init(void)
{
    smpc_smc_sndoff_call();
    for (int slot = 0; slot < SCSP_SLOT_COUNT; slot++)
        for (int word = 0; word < SCSP_SLOT_WORD_COUNT; word++) scsp_slot_word_set(slot, word, 0);
    keys();
    /* The boot sound leaves an echo program in the SCSP's DSP, which would go on writing over 64 KB of samples. */
    for (uint32_t at = 0x700; at < 0xC00; at += 2) *(volatile uint16_t *)SCSP(at) = 0;
    *(volatile uint16_t *)SCSP(0x400) = 0x020F;      /* 4 Mbit of sound RAM, full master volume */
}

void music_mute(int mute) { *(volatile uint16_t *)SCSP(0x400) = mute ? 0x0200 : 0x020F; }

static void silence(uint32_t slot, uint32_t slots)
{
    for (; slots--; slot++) {
        REGISTER(slot, 0) = 0;
        REGISTER(slot, 11) = 0;
    }
    keys();
}

static void copy(uint32_t to, const void *samples, uint32_t bytes)
{
    volatile uint16_t *ram = (volatile uint16_t *)(0x25A00000 + to);
    for (uint32_t i = 0; i < bytes / 2; i++) ram[i] = ((const uint16_t *)samples)[i];
}

void music_copy(uint32_t to, const void *samples, uint32_t bytes) { copy(to, samples, bytes); }

static void begin(struct music *m, uint32_t slot, uint32_t slots, const uint8_t *data, uint32_t bytes, int pal)
{
    *m = (struct music){.data = data, .end = data + bytes, .at = data, .slot = slot, .slots = slots, .playing = 1,
        /* Frames of the song per vertical blank: 59.923 a second against 59.826 or 49.920 */
        .step = pal ? 78667 : 65642};
}

void music_stop(struct music *m)
{
    m->playing = 0;
    silence(0, MUSIC_SLOTS);
}

void music_start(struct music *m, const void *samples, uint32_t sample_bytes, const void *song, uint32_t song_bytes, int pal)
{
    music_stop(m);
    copy(0, samples, sample_bytes);
    begin(m, 0, MUSIC_SLOTS, song, song_bytes, pal);
}

static void frame(struct music *m)
{
    if (m->wait) { m->wait--; return; }
    while (m->at < m->end) {
        const uint8_t *p = m->at;
        uint32_t c = *p;
        if (c < WRITES) {
            REGISTER(m->slot + c / 12, c % 12) = p[1] << 8 | p[2];
            m->at += 3;
        } else if (c == KEYS) {
            keys();
            m->at++;
        } else if (c == STEP) {
            m->at++;
            if (m->back && !--m->left) { m->at = m->back; m->back = 0; }
            return;
        } else if (c == WAIT) {
            m->wait = p[1] - 1;
            m->at += 2;
            return;
        } else if (c == CALL || c == LOOP) {
            const uint8_t *to = m->data + (p[1] << 16 | p[2] << 8 | p[3]);
            if (c == CALL) { m->back = p + 5; m->left = p[4]; }
            else m->loops++;
            m->at = to;
        } else break;
    }
    m->playing = 0;
}

void music_update(struct music *m)
{
    m->time += m->step;
    for (; m->playing && m->time >= 65536; m->time -= 65536) frame(m);
}

void effects_start(struct effects *e, const void *samples, uint32_t sample_bytes, const void *data, int pal)
{
    silence(MUSIC_SLOTS, EFFECT_SLOTS * EFFECT_VOICES);
    copy(EFFECT_RAM, samples, sample_bytes);
    *e = (struct effects){.data = data, .pal = pal};
}

static uint32_t word(const uint8_t *p) { return p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

void effects_play(struct effects *e, int number)
{
    if (number < EFFECT_FIRST || number >= EFFECT_FIRST + EFFECT_COUNT) return;
    const uint8_t *entry = e->data + 8 * (number - EFFECT_FIRST);
    if (!word(entry + 4)) return;
    int v = 0;
    for (int i = 0; i < EFFECT_VOICES; i++) if (e->voice[i].playing && e->number[i] == number) { v = i; goto found; }
    for (int i = 0; i < EFFECT_VOICES; i++) if (!e->voice[i].playing) { v = i; goto found; }
    for (int i = 1; i < EFFECT_VOICES; i++) if ((int32_t)(e->started[i] - e->started[v]) < 0) v = i;
found:
    if (e->voice[v].playing) silence(MUSIC_SLOTS + EFFECT_SLOTS * v, EFFECT_SLOTS);
    begin(&e->voice[v], MUSIC_SLOTS + EFFECT_SLOTS * v, EFFECT_SLOTS, e->data + word(entry), word(entry + 4), e->pal);
    e->number[v] = number;
    e->started[v] = e->clock++;
}

void effects_stop(struct effects *e, int number)
{
    for (int i = 0; i < EFFECT_VOICES; i++)
        if (e->voice[i].playing && e->number[i] == number) {
            e->voice[i].playing = 0;
            silence(MUSIC_SLOTS + EFFECT_SLOTS * i, EFFECT_SLOTS);
        }
}

void effects_update(struct effects *e)
{
    for (int i = 0; i < EFFECT_VOICES; i++) if (e->voice[i].playing) music_update(&e->voice[i]);
}
