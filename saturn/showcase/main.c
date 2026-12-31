/* Standalone menu study. No game code, media or save access. */
#include <janus.h>
#define MAP VDP2_VRAM_ADDR(2,0)
#define SKY VDP2_VRAM_ADDR(3,0x1fc00)
static uint16_t cells[28][40][8][2];
static rgb1555_t sky[224];
volatile uint32_t result[5];
static int mode, screen, page, phase=2, flat;
static const uint8_t glyph[][7]={
 {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{15,16,16,16,16,16,15},
 {30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
 {15,16,16,23,17,17,15},{17,17,17,31,17,17,17},{31,4,4,4,4,4,31},
 {7,2,2,2,2,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
 {17,27,21,21,17,17,17},{17,25,25,21,19,19,17},{14,17,17,17,17,17,14},
 {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
 {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
 {17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
 {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
 {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
 {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
 {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
 {14,17,17,15,1,1,14}
};
static void box(int x,int y,int w,int h,int ink)
{
    for(int v=y;v<y+h;v++) for(int u=x;u<x+w;u++){
        uint16_t *p=&cells[v/8][u/8][v%8][u/4%2];
        unsigned shift=12-4*(u%4);
        *p=(*p&~(15<<shift))|(ink<<shift);
    }
}
static void text(int x,int y,const char *s,int z,int ink)
{
    for(;*s;s++,x+=6*z){
        if(*s==' ') continue;
        unsigned k=*s>='A'?*s-'A':26+*s-'0';
        if(k>=36 || x+5*z>320) continue;
        for(int r=0;r<7;r++) for(int c=0;c<5;c++)
            if(glyph[k][r]&(16>>c)) box(x+c*z,y+r*z,z,z,ink);
    }
}
static const char *const exhibits[][3]={
 {"TWO DATES","TITLE SCREEN   APRIL 1994","HEADER   JULY 1994"},
 {"LINKED","EITHER PLAYER CAN CARRY","HOLD B NEARBY THEN RELEASE"},
 {"TEAM 32X","JAPAN   21 APRIL 1995","ONE OR TWO PLAYERS"},
 {"RING TURN","REPEATED SPIKE HITS CAN TRIGGER","A 256 FRAME RECOVERY SPIN"},
 {"THE PORT","SOLO PLAY ON A STOCK SATURN","THE FULL GAME IS IN PROGRESS"},
 {"SKY LAB","224 LINES   448 BYTES","ONE BACKDROP COLOR PER LINE"}
};
static const int stops[][6]={{3,13,26,19,28,30},{6,9,23,25,22,19},{8,5,19,31,17,8},{5,3,13,19,12,12},{1,2,7,7,8,16}};
#ifdef PRIVATE_STILLS
#include "comparison.h"

enum { MANUAL, PLAYING, PAUSED };
static volatile unsigned fields;
static unsigned playback, elapsed, last_field, rate, fraction;

/* Use elapsed display fields, since painting can span more than one blank. */
static void advance(void)
{
    unsigned now = fields;
    elapsed += now - last_field;
    last_field = now;
    if (elapsed >= 14 * rate) {
        playback = MANUAL;
        page = 2;
        fraction = 0;
    } else if (elapsed >= 6 * rate && elapsed < 8 * rate) {
        page = 1;
        fraction = 0;
    } else {
        page = elapsed >= 8 * rate;
        fraction = (elapsed - page * 8 * rate) * 256 / (6 * rate);
    }
}

static uint16_t shade(unsigned i)
{
    unsigned a = palettes[page][i];
    if (!fraction) return a;
    unsigned b = palettes[page + 1][i], word = 0;
    for (unsigned shift = 0; shift < 15; shift += 5) {
        unsigned from = (a >> shift) & 31, to = (b >> shift) & 31;
        unsigned level = (from * (256 - fraction) + to * fraction + 128) >> 8;
        word |= level << shift;
    }
    return word;
}

static void control(unsigned edge, int step)
{
    if (edge & 16) {
        if (playback == PLAYING) {
            playback = PAUSED;
        } else {
            if (playback == MANUAL) {
                page = 0;
                elapsed = fraction = 0;
            }
            last_field = fields;
            playback = PLAYING;
        }
    } else {
        if (edge & 4) step = 1;
        if (step < 0 && fraction) step = 0;
        page = (page + 3 + step) % 3;
        fraction = 0;
        playback = MANUAL;
    }
}


/* Independent 8-bit layer in A1. Menu uses A0. Each map occupies 16 KiB. */
static void still_init(void)
{
    rate = vdp2_tvmd_refresh_rate_get();
    const vdp2_vram_t base = MAP + 0x4000;
    const vdp2_scrn_normal_map_t map = {.base_addr={base,base,base,base}};
    const vdp2_scrn_cell_format_t fmt = {
        .scroll_screen=VDP2_SCRN_NBG1, .ccc=VDP2_SCRN_CCC_PALETTE_256,
        .char_size=VDP2_SCRN_CHAR_SIZE_1X1, .pnd_size=2,
        .plane_size=VDP2_SCRN_PLANE_SIZE_1X1, .cpd_base=VDP2_VRAM_ADDR(1,0),
        .palette_base=VDP2_CRAM_ADDR(256)
    };
    const vdp2_vram_cycp_t reads = {.pt={{.raw=0xFFFF4FFF},{.raw=0xFFFFF55F},
                                        {.raw=0x01FFFFFF},{.raw=0xFFFFFFFF}}};
    vdp2_scrn_cell_format_set(&fmt,&map);
    vdp2_vram_cycp_set(&reads);
    vdp2_scrn_priority_set(VDP2_SCRN_NBG1,3);
    volatile uint16_t *dst=(volatile uint16_t *)VDP2_VRAM_ADDR(1,0);
    for(unsigned i=0;i<sizeof tiles/sizeof tiles[0];i++) dst[i]=tiles[i];
    volatile uint32_t *names=(volatile uint32_t *)base;
    for(int y=0;y<28;y++) for(int x=0;x<40;x++)
        names[y*64+x]=(16u<<16) | (4096+2*(40*y+x));
}
#endif

static void paint(void)
{
#ifdef PRIVATE_STILLS
    if(screen==4){
        volatile uint16_t *colors=(volatile uint16_t *)VDP2_CRAM_ADDR(256);
        enum { COUNT = sizeof palettes[0] / sizeof palettes[0][0] };
        uint16_t next[COUNT];
        for (unsigned i = 0; i < COUNT; i++) next[i] = shade(i);
        vdp2_tvmd_vblank_in_next_wait(1);
        for (unsigned i = 0; i < COUNT; i++) colors[1+i] = next[i];
        vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG1);
        return;
    }
    vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0);
#endif
    int t=screen==2?phase:mode*2;
    const int *v=stops[t];
    for(int y=0;y<224;y++){
        int a=screen==2 && flat?64:y>128?128:y;
        int r=(v[0]*(128-a)+v[3]*a)>>7;
        int g=(v[1]*(128-a)+v[4]*a)>>7;
        int b=(v[2]*(128-a)+v[5]*a)>>7;
        sky[y]=RGB1555(0,r,g,b);
    }
    box(0,0,320,224,0);
    for(int j=-27;j<=27;j++) for(int i=-27;i<=27;i++)
        if(i*i+j*j<=729 && (j<8||j%4)) box(235+i,48+23*t+j,1,1,3);
    for(int x=0;x<320;x+=2){
        int a=x%98-49, b=x%54-27;
        int y=139-(a<0?-a:a)/2-(b<0?-b:b)/2;
        box(x,y,2,160-y,5);
    }
    box(0,153,320,71,1);
    for(int j=0;j<12;j++) box(208+(j*37)%41,154+3*j,24-j,1,5);
    box(16,13,119,17,1);
    text(22,18,screen==3?"EXTRAS   MUSEUM":screen==2?"SATURN   SKY TEST":"MODE STUDY",1,4);
    if(!screen){
        const char *names[]={"ORIGINAL","SATURN","EXTRAS"};
        for(int i=0;i<3;i++){
            int x=mode==i?28:18,y=45+i*40;
            box(x+3,y+3,144,32,1); box(x,y,144,32,i==mode?3:5);
            box(x,y,4,32,i==mode?6:4);
            text(x+15,y+9,names[i],2,i==mode?1:2);
        }
#ifdef PRIVATE_STILLS
        text(20,175,"C   BOTANIC BASE    C AGAIN   PLAY PAUSE",1,4);
        text(20,186,"LEFT RIGHT   CHANGE             B   BACK",1,3);
#endif
        text(20,196,"D PAD   MOVE       A OR START   OPEN",1,2);
    }else if(screen==2){
        text(18,164,flat?"FLAT SKY":"LINE COLOR",1,4);
        for(int i=0;i<5;i++) box(18+i*24,178,20,4,i==phase?3:5);
        text(18,196,"LEFT RIGHT   TIME    A   FLAT    B   BACK",1,2);
    }else{
        const char *original[]={"ORIGINAL","STANDARD GAME ENTRY PREVIEW","NO GAME DATA ON THIS DISC"};
        const char *const *card=screen==1?original:exhibits[page];
        box(16,52,288,111,1);box(16,52,288,3,4);
        text(29,72,card[0],2,3);text(29,106,card[1],1,2);text(29,124,card[2],1,2);
        if(screen==3) for(int i=0;i<6;i++) box(29+i*17,145,13,3,i==page?3:5);
        text(20,196,screen==3?"LEFT RIGHT   EXHIBIT       B   BACK":"B   BACK",1,2);
    }
    vdp2_scrn_back_buffer_set(SKY,sky,224);
    vdp2_scrn_back_sync();
    volatile uint16_t *out=(volatile uint16_t *)VDP2_VRAM_ADDR(0,0);
    const uint16_t *src=(const uint16_t *)cells;
    for(unsigned i=0;i<sizeof cells/2;i++) out[i]=src[i];
}
static void sample(void *unused)
{
    (void)unused;
#ifdef PRIVATE_STILLS
    ++fields;
#endif
    smpc_peripheral_intback_issue();
}
void user_init(void)
{
    smpc_peripheral_init(); vdp_sync_vblank_out_set(sample,NULL);
    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE,VDP2_TVMD_HORZ_NORMAL_A,VDP2_TVMD_VERT_224);
}
void main(void)
{
    const vdp2_scrn_cell_format_t fmt={.scroll_screen=VDP2_SCRN_NBG0,.ccc=VDP2_SCRN_CCC_PALETTE_16,
        .char_size=VDP2_SCRN_CHAR_SIZE_1X1,.pnd_size=2,.plane_size=VDP2_SCRN_PLANE_SIZE_1X1,
        .cpd_base=VDP2_VRAM_ADDR(0,0),.palette_base=VDP2_CRAM_ADDR(0)};
    const vdp2_scrn_normal_map_t map={.base_addr={MAP,MAP,MAP,MAP}};
    const vdp2_vram_cycp_t reads={.pt={{.raw=0xFFFF4FFF},{.raw=0xFFFFFFFF},{.raw=0x0FFFFFFF},{.raw=0xFFFFFFFF}}};
    vdp2_scrn_cell_format_set(&fmt,&map);vdp2_vram_cycp_set(&reads);
    vdp2_scrn_priority_set(VDP2_SCRN_NBG0,2);
    vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0);
    volatile uint32_t *m=(volatile uint32_t *)MAP;
    for(int y=0;y<28;y++) for(int x=0;x<40;x++) m[64*y+x]=40*y+x;
    volatile uint16_t *pal=(volatile uint16_t *)VDP2_CRAM_ADDR(0);
    const uint16_t colors[]={0,0x1821,0x7fff,0x2f9f,0x73ce,0x34c4,0x21df};
    for(int i=0;i<7;i++)pal[i]=colors[i];
#ifdef PRIVATE_STILLS
    still_init();
#endif
    paint(); vdp2_tvmd_display_set();
    unsigned old=0;
    for(;;){
        vdp2_sync(); vdp2_sync_wait(); smpc_peripheral_process();
        unsigned held=0;
        for(int i=1;i<=2;i++){
            smpc_peripheral_digital_t d={0};
            smpc_peripheral_digital_port(i,&d);
            if(d.connected) held|=(d.pressed.button.up||d.pressed.button.left)
              |(d.pressed.button.down||d.pressed.button.right)<<1
              |(d.pressed.button.a||d.pressed.button.start)<<2|d.pressed.button.b<<3|d.pressed.button.c<<4;
        }
        unsigned edge=held&~old; old=held;
#ifdef PRIVATE_STILLS
        if (screen == 4 && playback == PLAYING && !edge) {
            unsigned old_fraction = fraction;
            int old_page = page;
            advance();
            if (old_page != page || old_fraction != fraction) paint();
        }
#endif
        if(edge){
            int step=(edge&2)?1:(edge&1)?-1:0;
            if(edge&8){screen=0;flat=0;}
#ifdef PRIVATE_STILLS
            else if(!screen && (edge&16)){screen=4;page=0;playback=MANUAL;fraction=0;}
            else if(screen==4)control(edge,step);
#endif
            else if(!screen){mode=(mode+step+3)%3;if(edge&4){screen=mode+1;page=0;}}
            else if(screen==2){phase=(phase+step+5)%5;if(edge&4)flat^=1;}
            else if(screen==3)page=(page+step+6)%6;
            paint();
        }
        result[0]=0x534b5931; result[1]++; result[2]=mode; result[3]=screen; result[4]=page;
    }
}
