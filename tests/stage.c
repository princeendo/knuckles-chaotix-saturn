/* Rings, clock, score display and dust of the stage on made-up data. Movement has its own test. */
#include "../saturn/stage/stage.c"
#include <assert.h>
#include <string.h>
int main(void) {
    static struct script script;
    static struct stage s;
    struct piece p[COINS], h[SCORE];
    memset(script.ring,0xff,sizeof script.ring);
    memcpy(script.ring[0],(uint8_t[]){0,100,0,50},4);
    memcpy(script.ring[1],(uint8_t[]){0,117,0,50},4);
    script.hundredths[59] = 99;
    s.script = &script;
    for (int i=0; i<RINGS; i++) s.taken[i] = i > 1;
    s.world.body[0] = (struct body){.x = 109*65536, .y = 50*65536, .w = 9, .h = 15};
    /* Reach is the box plus 8, and the edge itself does not count. */
    collect(&s);
    assert(s.rings == 2 && s.world.asks == 2 && s.world.asked[0] == 0x69 && s.world.asked[1] == 0x2d);
    s.taken[1] = 0; s.world.body[0].x = 100*65536;
    collect(&s);
    assert(s.rings == 2);
    s.world.body[0].x = 101*65536;
    collect(&s);
    assert(s.rings == 3 && s.world.asks == ASKS);
    stage_rings(&s,p);
    int sparks = 0;
    for (int i=RINGS; i<COINS; i++) sparks += p[i].shown;
    assert(!p[0].shown && !p[1].shown && sparks == 3);
    for (int i=0; i<16; i++) collect(&s);
    stage_rings(&s,p);
    for (int i=0; i<COINS; i++) assert(!p[i].shown);
    collect(&s);
    assert(s.rings == 3 && s.world.asks == ASKS);         /* a fourth request in one pass is dropped */
    s.age = FLIGHT+1; s.rings = 105; s.clock = 9*3600+58*60+59;
    score(&s,h);
    assert(h[8].art == ART_DIGIT+9 && h[6].art == ART_DIGIT+5 && h[5].art == ART_DIGIT+8 && h[3].art == ART_DIGIT+9 && h[2].art == ART_DIGIT+9);
    assert(h[10].art == ART_DIGIT+5 && h[12].shown && h[12].art == ART_DIGIT && h[13].shown && h[13].art == ART_DIGIT+1);
    s.rings = 0; s.clock = 0;
    score(&s,h);
    assert(h[11].art == ART_RINGS && h[10].art == ART_NONE && !h[12].shown);
    s.clock = 32;
    score(&s,h);
    assert(h[11].art == ART_RINGS+1 && h[10].art == ART_DIGIT);
    return 0;
}
