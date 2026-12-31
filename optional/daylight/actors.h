/* Sprite type 0 has eleven colour bits. Bank 512 mirrors the 256
   sprite colours, with no changes to priority or texture indices. */
static unsigned actor_loss, actor_pending;
static u16 actor_bank[256];

static inline unsigned sprite_bank(unsigned group)
{
    /* Player pairs and parts, common enemies, Botanic enemies and boss.
       In particular, groups 18 (icons) and 19 (score) stay on bank 256. */
    return lighting_layers == 3 && daylight_phase && (group < 16 || group == 20 || group == 24 || group == 27 || group == 36)
        ? 512 : 256;
}

static inline u16 actor_colour(unsigned c)
{
    int r = (c & 31) - (actor_loss & 31);
    int g = (c & 992) - (actor_loss & 992);
    int b = (c & 31744) - (actor_loss & 31744);
    return (r > 0 ? r : 0) | (g > 0 ? g : 0) | (b > 0 ? b : 0);
}

static void actors_prepare(unsigned phase)
{
    /* Half the foreground offset, rounded to five-bit channels. */
    int w = phase <= 256 ? phase : 512 - phase;
    int n = phase <= 256 ? 0 : phase - 256;
    unsigned r = (8*w + 76*n + 2048) >> 12;
    unsigned g = (36*w + 68*n + 2048) >> 12;
    unsigned b = (54*w + 32*n + 2048) >> 12;
    unsigned loss = r | g << 5 | b << 10;
    if (loss == actor_loss) return;
    actor_loss = loss;
    for (int i=0; i<256; ++i) actor_bank[i] = actor_colour(shown[i]);
    actor_pending = 1;
}

static void actors_flush(void)
{
    if (!actor_pending) return;
    for (int i=0; i<256; ++i) COLOURS[512+i] = actor_bank[i];
    actor_pending = 0;
}
