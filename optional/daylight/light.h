/* Included only by the staged picture.c. Bank 4..7 mirrors bank 0..3
   for plane B. Sprite colours start at entry 256. */
static u16 daylight_base[64], dusk[30], night[30];
static unsigned daylight_phase, pending;
static u16 next_bank[64];

#ifdef LIGHT_COMPARE
static unsigned lighting_layers = 3;

void lighting_select(unsigned layers)
{
    if (layers == lighting_layers) return;
    lighting_layers = layers;
    /* Apply the foreground switch even at a fixed time or on a hold. */
    pending = 1;
}
#else
enum { lighting_layers = 3 };
#endif

static inline u16 daylight_mix(int a, int b, int t)
{
    int r = (a&31)*(256-t) + (b&31)*t + 128;
    int g = (a&992)*(256-t) + (b&992)*t + (128<<5);
    int blue = (a&31744)*(256-t) + (b&31744)*t + (128<<10);
    return (r>>8) | (g>>8&992) | (blue>>8&31744);
}

static u16 daylight_colour(u16 c)
{
    if (!daylight_phase || !c) return c;
    /* Exact floor(x/10) for x in 0..290, without SH-2 software division. */
    int l = (3*(c&31) + 6*(c>>5&31) + (c>>10))*205 >> 11;
    if (daylight_phase <= 256) return daylight_mix(c, dusk[l], daylight_phase);
    return daylight_mix(dusk[l], night[l], daylight_phase-256);
}

void daylight_set(unsigned phase)
{
    if (phase == daylight_phase) return;
    if (!dusk[0]) {
        for (int i=0; i<30; ++i) {
            int t = i >= 27 ? 256 : (i*256+13)/27;
            dusk[i] = daylight_mix(5+2*32+10*1024, 31+19*32+8*1024, t);
            night[i] = daylight_mix(1+2*32+6*1024, 14+14*32+30*1024, t);
        }
    }
    daylight_phase = phase;
    for (int i=0; i<64; ++i)
        next_bank[i] = daylight_colour(daylight_base[i]);
    pending = 1;
}

void daylight_flush(void)
{
    if (!pending) return;
    for (int i=0; i<64; ++i) COLOURS[64+i] = next_bank[i];
#ifdef LIGHT_FOREGROUND
    /* VDP2 offset A applies only to NBG0. Leave shared sprite colours alone.
       Interpolate the light removed from each channel in 8-bit units. */
    int warm = daylight_phase <= 256 ? daylight_phase : 512 - daylight_phase;
    int cool = daylight_phase <= 256 ? 0 : daylight_phase - 256;
    VDP2REG(CLOFSL) = 0;
    VDP2REG(COAR) = (-(( 8*warm + 76*cool + 128) >> 8)) & 511;
    VDP2REG(COAG) = (-((36*warm + 68*cool + 128) >> 8)) & 511;
    VDP2REG(COAB) = (-((54*warm + 32*cool + 128) >> 8)) & 511;
    VDP2REG(CLOFEN) = daylight_phase && lighting_layers >= 2 ? 1 : 0;
#endif
    pending = 0;
}
