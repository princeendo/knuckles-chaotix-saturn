/* Plays songs and sound effects made by tools/bank.py on the SCSP. A song uses slots 0 to 13 and sound RAM below EFFECT_RAM.
   Effects use slots 14 to 31 and the rest. The sound CPU must stay off: its program would overlap the samples. */
#ifndef MUSIC_H
#define MUSIC_H
#include <stdint.h>

enum { MUSIC_SLOTS = 14, EFFECT_SLOTS = 6, EFFECT_VOICES = 3, EFFECT_FIRST = 0x2A, EFFECT_COUNT = 0x45, EFFECT_RAM = 336*1024 };
struct music { const uint8_t *data, *end, *at, *back; uint32_t slot, slots, left, wait, time, step, loops; int playing; };
struct effects { const uint8_t *data; uint32_t clock, started[EFFECT_VOICES]; int number[EFFECT_VOICES], pal; struct music voice[EFFECT_VOICES]; };

/* Everything passed as samples or data must have passed the pack's checksum, and data must stay in place while it plays. */

/* Stops the sound CPU and silences every slot. */
void music_init(void);
/* Copies the song's samples and starts it. */
void music_start(struct music *, const void *samples, uint32_t sample_bytes, const void *song, uint32_t song_bytes, int pal);
/* For a song that comes in parts: stop, copy each part, then start with no samples. */
void music_copy(uint32_t to, const void *samples, uint32_t sample_bytes);
/* Call once per vertical blank. */
void music_update(struct music *);
void music_stop(struct music *);
/* Silences everything without stopping it. For a pause, also leave out the updates. */
void music_mute(int mute);

/* Copies all the effects' samples. Do it again after a song whose samples reach past EFFECT_RAM. */
void effects_start(struct effects *, const void *samples, uint32_t sample_bytes, const void *data, int pal);
/* Plays a request number of the original game. The same number starts again, else the oldest voice gives way.
   Needs a song's samples in place, since some effects share its square waves. */
void effects_play(struct effects *, int number);
/* Stops a number, which the sustained ones need. */
void effects_stop(struct effects *, int number);
void effects_update(struct effects *);
#endif
